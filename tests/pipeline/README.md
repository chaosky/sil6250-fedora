# Offline SIL6250 integration test

**English** | [简体中文](README.zh.md)

This test runs the native libfprint driver and the Rust fingerprint matcher together using synthetic input. You can run it without a fingerprint reader, a kernel module, or administrator privileges.

## Run the test

Follow the [project build instructions](../../README.md) for prerequisites. Run these commands from the project root as a regular user. The first two commands need network access to download any missing Fedora packages and Cargo dependencies.

```bash
./scripts/prepare.sh
cargo fetch --locked --manifest-path ffi/Cargo.toml
./tests/pipeline/run.sh
```

Once the dependencies are cached, you can rerun just `./tests/pipeline/run.sh` offline. The script copies the pinned sources from `vendor/sil6250/` and checks their SHA-256 digests. An unpacked source archive works without a Git checkout.

A successful run prints seven `PASS` lines and ends with `PASS close`. The full `./scripts/verify.sh` run also includes this test and saves its output in `build/logs/pipeline.log`.

## What the test checks

The script replaces the capture engine and device lock in a temporary copy of the Rust interface. The simulated sensor generates a fixed sequence of 64 × 80 pixel interference patterns in memory. It accepts no external images or device paths. The driver uses the same Rust code as the hardware build for quality checks, feature extraction, template encoding and decoding, and matching.

The test uses the public libfprint API for the following steps.

1. Discover and open the SIL6250 device.
2. Enroll two templates with 15 accepted samples each. A blank frame and a duplicate frame trigger two retries during the first enrollment. The second enrollment requires no retries.
3. Serialize and deserialize each `FpPrint` in memory, then check that the result matches the original.
4. Verify one matching sample and reject a different sample against the first template.
5. Identify the second template from the pair and close the device.

## Isolation and limits

The script refuses to run as root, directs both D-Bus addresses to `/dev/null`, and removes the temporary build directory on exit. Keep this test library isolated. Never install it or use it for system authentication.

Synthetic samples cannot measure fingerprint recognition accuracy. The test does not cover the kernel interface, sensor communication, suspend and resume, login, or PAM.
