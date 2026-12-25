// SPDX-License-Identifier: GPL-2.0-only
// Fixed in-memory test sensor, built only into an isolated disposable tree.
// No paths, IPC or external samples can be selected from this fixture.
use sil6250::{IMG_H, IMG_SIZE, IMG_W};

struct Engine(usize);

impl Engine {
    fn new() -> io::Result<Self> {
        if unsafe { libc::getuid() == 0 || libc::geteuid() == 0 }
            || std::env::var("DBUS_SYSTEM_BUS_ADDRESS").as_deref() != Ok("unix:path=/dev/null")
            || std::env::var("DBUS_SESSION_BUS_ADDRESS").as_deref() != Ok("unix:path=/dev/null")
        {
            return Err(io::ErrorKind::PermissionDenied.into());
        }
        Ok(Self(0))
    }

    fn slept(&self) -> bool { false }
    fn wait_finger_up(&mut self, _:u32) -> bool { true }

    fn capture_frame(&mut self, _:u32) -> io::Result<[u8; IMG_SIZE]> {
        self.0 += 1;
        let (k, mirror) = match self.0 {
            1 => return Ok([127; IMG_SIZE]), // insufficient quality
            2 => (1.,false),
            3..=17 => ((self.0 - 2) as f64, false), // begins with duplicate
            18..=32 => ((self.0 - 17) as f64, true),
            33 => (1.,false),          // verify A
            34 | 35 => (1.,true),      // verify B against A, identify B
            _ => return Err(io::ErrorKind::UnexpectedEof.into()),
        };
        let mut raw = [0u8; IMG_SIZE];
        for row in 0..IMG_H {
            for col in 0..IMG_W {
                let x = if mirror { IMG_W - 1 - col } else { col } as f64;
                let y = row as f64;
                let phase = x * (0.54 + k * 0.045) + y * (0.61 - k * 0.10)
                    + 2.4 * (0.16 * y + 0.03 * k * x).sin()
                    + 1.7 * (0.14 * x - 0.05 * k * y).cos();
                let v = 120.0 + 80.0 * phase.cos() + 24.0 * (0.37 * x - 0.15 * y * k).cos();
                raw[row * IMG_W + col] = v as u8;
            }
        }
        Ok(raw)
    }
}
