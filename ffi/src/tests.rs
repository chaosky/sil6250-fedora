// SPDX-License-Identifier: GPL-2.0-only
//! Generated interference patterns exercise serialization and matching, not
//! biometric accuracy. No device is opened and no templates are written.
use super::*;
use sil6250::{IMG_H, IMG_SIZE, IMG_W};

fn pattern(id: u32) -> Scan {
    let mut raw = [127u8; IMG_SIZE];
    let k = id as f64;
    for row in 0..IMG_H {
        for col in 0..IMG_W {
            let (x, y) = (col as f64, row as f64);
            let phase = x * (0.54 + k * 0.045) + y * (0.61 - k * 0.10)
                + 2.4 * (0.16 * y + 0.03 * k * x).sin()
                + 1.7 * (0.14 * x - 0.05 * k * y).cos();
            let v = 120.0 + 80.0 * phase.cos() + 24.0 * (0.37 * x - 0.15 * y * k).cos();
            raw[row * IMG_W + col] = v as u8;
        }
    }
    Scan(Frame::from_raw(&raw))
}

#[test]
fn reject_blank_and_duplicate() {
    let mut op = Operation::Idle;
    assert!(op.start(true));
    assert_eq!(op.accept(Scan(Frame::from_raw(&[0; IMG_SIZE]))), RETRY);
    assert_eq!(op.accept(pattern(1)), OK);
    assert_eq!(op.accept(pattern(1)), RETRY);
    assert!(op.export().is_none());
    assert!(!op.start(false));
}

#[test]
fn enrollment_roundtrip_and_probe_lifetime() {
    let mut op = Operation::Idle;
    for i in 1..=STAGES {
        assert!(op.start(true));
        assert!(op.export().is_none());
        assert_eq!(op.accept(pattern(i as u32)), OK, "stage {i}");
    }
    assert!(!op.start(true));
    let bytes = op.export().unwrap();
    assert!(bytes.len() < MAX_TEMPLATE);
    assert!(op.compare(&bytes).is_none());
    assert!(matches!(&op, Operation::Enroll { frames, .. } if frames.is_empty()));
    let mut verification = Operation::Idle;
    assert!(verification.start(false));
    assert_eq!(verification.accept(pattern(1)), OK);
    assert!(verification.compare(&bytes).unwrap() >= 5);
    assert!(verification.export().is_none());
    assert!(verification.start(false));
    assert!(verification.compare(&bytes).is_none());
}

#[test]
fn malformed_records_are_rejected() {
    let gallery = Gallery((0..STAGES).map(|_| Features::extract(&pattern(1).0)).collect());
    let bytes = gallery.encode().unwrap();
    assert!(Gallery::decode(&bytes).is_some());
    for n in [0, 3, 8, 12, 16, 21, bytes.len() - 1] {
        assert!(Gallery::decode(&bytes[..n]).is_none());
    }
    for offset in [0, 4, 8, 12, 16, 20, 21, 24] {
        let mut changed = bytes.clone();
        changed[offset] ^= 1;
        assert!(Gallery::decode(&changed).is_none(), "offset={offset}");
    }
    let mut trailing = bytes;
    trailing.push(0);
    assert!(Gallery::decode(&trailing).is_none());
    assert!(Gallery::decode(&vec![0; MAX_TEMPLATE + 1]).is_none());
}

#[test]
fn abi_null_pointers_and_length_checks() {
    let no_device = ptr::null_mut();
    let mut used = 1;
    let mut score = 99;
    let mut buf = [1u8; 4];
    unsafe {
        assert_eq!(sil_open(ptr::null_mut()), INVALID);
        assert_eq!(sil_reset(no_device), INVALID);
        assert_eq!(sil_capture(no_device, 1), INVALID);
        assert_eq!(sil_export(no_device, buf.as_mut_ptr(), 4, &mut used), INVALID);
        assert_eq!(used, 0);
        assert_eq!(sil_compare(no_device, buf.as_ptr(), 4, &mut score), INVALID);
        assert_eq!(score, 0);
        assert_eq!(sil_compare(no_device, ptr::null(), 0, &mut score), INVALID);
        sil_close(no_device);
    }
}
