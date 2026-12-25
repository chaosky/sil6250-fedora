// SPDX-License-Identifier: GPL-2.0-only
//! Synchronous C interface for the libfprint worker. No logging, filesystem
//! templates, environment overrides or virtual transport in the production ABI.
#![deny(unsafe_op_in_unsafe_fn)]

use sil6250::{Engine, Features, Frame, PskMode};
use std::ffi::c_int;
use std::fs::{File, OpenOptions};
use std::io;
use std::os::unix::fs::{FileTypeExt, OpenOptionsExt};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::{ptr, slice};

const OK: c_int = 0;
const WAIT: c_int = 1;
const RETRY: c_int = 2;
const INVALID: c_int = -1;
const IO: c_int = -2;
const INTERNAL: c_int = -3;
const DEVICE: &str = "/dev/sil6250";
const STAGES: usize = 15;
const MAX_TEMPLATE: usize = 2 * 1024 * 1024;
const MIN_POINTS: usize = 5;
const QUALITY_MIN: f32 = 0.52;
const MAX_NCC: f32 = 0.85;
const POLL_MS: u32 = 500;
const MAGIC: &[u8; 8] = b"SLFP\x01\x00\x00\x00";

// Wipe the copies we own before releasing them. Upstream and the libfprint
// caller manage their own allocations. This does not guarantee locked memory.
fn wipe<T>(data: &mut [T]) {
    // SAFETY: explicit_bzero writes only within this allocation, and is called
    // exclusively on byte, float and plain numeric Keypoint buffers.
    unsafe {
        libc::explicit_bzero(data.as_mut_ptr().cast(), std::mem::size_of_val(data));
    }
}

struct Scan(Frame);
impl Drop for Scan {
    fn drop(&mut self) {
        wipe(&mut self.0.px);
    }
}

struct Gallery(Vec<Features>);
impl Drop for Gallery {
    fn drop(&mut self) {
        for features in &mut self.0 {
            wipe(&mut features.kp);
        }
    }
}

impl Gallery {
    // SLFP v1, count (LE u32), then exactly 15 length-prefixed SILF records.
    fn encode(&self) -> Option<Vec<u8>> {
        if self.0.len() != STAGES {
            return None;
        }
        let mut out = Vec::with_capacity(MAX_TEMPLATE);
        out.extend_from_slice(MAGIC);
        out.extend_from_slice(&(STAGES as u32).to_le_bytes());
        for feature in &self.0 {
            let mut record = feature.serialize();
            out.extend_from_slice(&(record.len() as u32).to_le_bytes());
            out.extend_from_slice(&record);
            wipe(&mut record);
        }
        if out.len() > MAX_TEMPLATE {
            wipe(&mut out);
            return None;
        }
        Some(out)
    }

    fn decode(buf: &[u8]) -> Option<Self> {
        if buf.len() > MAX_TEMPLATE {
            return None;
        }
        let mut rest = buf.strip_prefix(MAGIC)?;
        if read_u32(&mut rest)? != STAGES {
            return None;
        }
        let mut gallery = Self(Vec::with_capacity(STAGES));
        for _ in 0..STAGES {
            let len = read_u32(&mut rest)?;
            let (record, tail) = rest.split_at_checked(len)?;
            if record.get(5..8)? != [0; 3] {
                return None;
            }
            let features = Features::deserialize(record)?;
            if features.kp.len() < MIN_POINTS {
                return None;
            }
            gallery.0.push(features);
            rest = tail;
        }
        rest.is_empty().then_some(gallery)
    }
}

fn read_u32(rest: &mut &[u8]) -> Option<usize> {
    let (bytes, tail) = rest.split_at_checked(4)?;
    *rest = tail;
    Some(u32::from_le_bytes(bytes.try_into().ok()?) as usize)
}

enum Operation {
    Idle,
    Enroll { frames: Vec<Scan>, gallery: Gallery },
    Verify { probe: Option<Gallery> },
}

impl Operation {
    fn start(&mut self, enrolling: bool) -> bool {
        match (&mut *self, enrolling) {
            (Self::Idle, true) => {
                *self = Self::Enroll {
                    frames: Vec::with_capacity(STAGES),
                    gallery: Gallery(Vec::with_capacity(STAGES)),
                };
                true
            }
            (Self::Idle, false) => {
                *self = Self::Verify { probe: None };
                true
            }
            (Self::Enroll { gallery, .. }, true) => gallery.0.len() < STAGES,
            (Self::Verify { probe }, false) => {
                *probe = None;
                true
            }
            _ => false,
        }
    }

    fn accept(&mut self, scan: Scan) -> c_int {
        let quality = scan.0.quality();
        if !quality.is_finite() || quality < QUALITY_MIN {
            return RETRY;
        }
        if let Self::Enroll { frames, .. } = self {
            if frames.iter().any(|prior| scan.0.ncc_vs(&prior.0, 14, 1200) > MAX_NCC) {
                return RETRY;
            }
        }
        let features = Features::extract(&scan.0);
        if features.kp.len() < MIN_POINTS {
            return RETRY;
        }
        match self {
            Self::Enroll { frames, gallery } => {
                frames.push(scan);
                gallery.0.push(features);
                if gallery.0.len() == STAGES {
                    // No images are needed to export the completed gallery.
                    frames.clear();
                }
            }
            Self::Verify { probe } => *probe = Some(Gallery(vec![features])),
            Self::Idle => return INVALID,
        }
        OK
    }

    fn export(&self) -> Option<Vec<u8>> {
        match self {
            Self::Enroll { gallery, .. } => gallery.encode(),
            _ => None,
        }
    }

    fn compare(&self, bytes: &[u8]) -> Option<c_int> {
        let Self::Verify { probe: Some(probe) } = self else {
            return None;
        };
        let gallery = Gallery::decode(bytes)?;
        Some(probe.0.first()?.verify_against(&gallery.0))
    }
}

pub struct SilHandle {
    // Drop the engine before releasing the advisory lock.
    engine: Engine,
    _lock: File,
    operation: Operation,
    lift_pending: bool,
    poisoned: bool,
}

impl SilHandle {
    fn new_engine() -> io::Result<Engine> {
        let mut engine = Engine::open(DEVICE)?;
        engine.set_psk_mode(PskMode::Provision);
        engine.set_verbose(false);
        engine.set_full_dump(false);
        Ok(engine)
    }

    fn open() -> io::Result<Self> {
        // The kernel permits multiple opens; cooperating processes must not
        // drive the shared EC mailbox concurrently. Never take a blocking lock.
        let lock = OpenOptions::new()
            .read(true)
            .write(true)
            .custom_flags(libc::O_NOFOLLOW | libc::O_CLOEXEC)
            .open(DEVICE)?;
        if !lock.metadata()?.file_type().is_char_device() {
            return Err(io::ErrorKind::InvalidInput.into());
        }
        lock.try_lock().map_err(io::Error::from)?;
        Ok(Self {
            engine: Self::new_engine()?,
            _lock: lock,
            operation: Operation::Idle,
            lift_pending: false,
            poisoned: false,
        })
    }

    fn capture(&mut self, enrolling: bool) -> c_int {
        if self.engine.slept() {
            if !matches!(self.operation, Operation::Idle) {
                self.operation = Operation::Idle;
                return IO;
            }
            self.engine = match Self::new_engine() {
                Ok(engine) => engine,
                Err(_) => return IO,
            };
            self.lift_pending = false;
        }
        if !self.operation.start(enrolling) {
            return INVALID;
        }
        if self.lift_pending {
            if !self.engine.wait_finger_up(POLL_MS) {
                return WAIT;
            }
            self.lift_pending = false;
            return WAIT;
        }
        match self.engine.capture_frame(POLL_MS) {
            Ok(mut raw) => {
                self.lift_pending = true;
                let frame = Scan(Frame::from_raw(&raw));
                wipe(&mut raw);
                self.operation.accept(frame)
            }
            Err(e) if e.kind() == io::ErrorKind::TimedOut => WAIT,
            Err(_) => {
                self.operation = Operation::Idle;
                IO
            }
        }
    }
}

// All C callers must hold exclusive access to a live handle. Only the worker
// thread calls the ABI. Other threads cancel by setting their own flag.
unsafe fn invoke(dev: *mut SilHandle, f: impl FnOnce(&mut SilHandle) -> c_int) -> c_int {
    let Some(handle) = (unsafe { dev.as_mut() }) else {
        return INVALID;
    };
    if handle.poisoned {
        return INTERNAL;
    }
    catch_unwind(AssertUnwindSafe(|| f(handle))).unwrap_or_else(|_| {
        handle.poisoned = true;
        INTERNAL
    })
}

/// # Safety
/// `out` must point to a writable pointer slot. Close the result exactly once.
#[no_mangle]
pub unsafe extern "C" fn sil_open(out: *mut *mut SilHandle) -> c_int {
    if out.is_null() {
        return INVALID;
    }
    unsafe { out.write(ptr::null_mut()) };
    catch_unwind(|| match SilHandle::open() {
        Ok(handle) => {
            unsafe { out.write(Box::into_raw(Box::new(handle))) };
            OK
        }
        Err(_) => IO,
    })
    .unwrap_or(INTERNAL)
}

/// # Safety
/// `dev` must be null or an exclusively owned handle returned by sil_open.
#[no_mangle]
pub unsafe extern "C" fn sil_close(dev: *mut SilHandle) {
    if !dev.is_null() {
        let _ = catch_unwind(AssertUnwindSafe(|| unsafe { drop(Box::from_raw(dev)) }));
    }
}

/// # Safety
/// `dev` must be null or a live, exclusively borrowed handle.
#[no_mangle]
pub unsafe extern "C" fn sil_reset(dev: *mut SilHandle) -> c_int {
    unsafe {
        invoke(dev, |h| {
            h.operation = Operation::Idle;
            OK
        })
    }
}

/// # Safety
/// `dev` must be null or a live, exclusively borrowed handle.
#[no_mangle]
pub unsafe extern "C" fn sil_capture(dev: *mut SilHandle, enrolling: c_int) -> c_int {
    unsafe {
        invoke(dev, |h| match enrolling {
            0 => h.capture(false),
            1 => h.capture(true),
            _ => INVALID,
        })
    }
}

/// # Safety
/// Requires an exclusive handle, writable `used`, and disjoint output storage
/// valid for at least `capacity` bytes.
#[no_mangle]
pub unsafe extern "C" fn sil_export(
    dev: *mut SilHandle,
    out: *mut u8,
    capacity: usize,
    used: *mut usize,
) -> c_int {
    if used.is_null() {
        return INVALID;
    }
    unsafe { used.write(0) };
    if out.is_null() || capacity == 0 {
        return INVALID;
    }
    unsafe {
        invoke(dev, |h| {
            let Some(mut data) = h.operation.export() else { return INVALID };
            if capacity < data.len() {
                wipe(&mut data);
                return INVALID;
            }
            ptr::copy_nonoverlapping(data.as_ptr(), out, data.len());
            used.write(data.len());
            wipe(&mut data);
            OK
        })
    }
}

/// # Safety
/// Requires an exclusive handle, readable `data` of `len` bytes, and a disjoint
/// writable score pointer. A score is meaningful only when SIL_OK was returned.
#[no_mangle]
pub unsafe extern "C" fn sil_compare(
    dev: *mut SilHandle,
    data: *const u8,
    len: usize,
    score: *mut c_int,
) -> c_int {
    if score.is_null() {
        return INVALID;
    }
    unsafe { score.write(0) };
    if data.is_null() || len == 0 || len > MAX_TEMPLATE {
        return INVALID;
    }
    unsafe {
        invoke(dev, |h| {
            let Some(value) = h.operation.compare(slice::from_raw_parts(data, len)) else {
                return INVALID;
            };
            score.write(value);
            OK
        })
    }
}

#[cfg(test)]
mod tests;
