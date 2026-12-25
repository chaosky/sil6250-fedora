# SIL6250 fingerprint reader tests for Fedora 44

**English** | [简体中文](README.zh.md)

This project tests the Silead SIL6250 fingerprint reader on the WIKO Hi MateBook 14. It pairs a private build of libfprint 1.94.100 with a Rust fingerprint matcher. You can run the software tests and build both RPMs without a reader or administrator privileges.

**For testing only.** Hardware compatibility and recognition accuracy still need verification. Keep the private library separate from the system copy of libfprint, `fprintd`, GDM, and PAM. Do not use it to unlock a computer or approve privileged operations. Enrollment templates stay in the test process's memory and disappear when it exits.

## Where to start

| Goal | Instructions | What to check |
|---|---|---|
| Build and test without hardware | [Build and verify](#build-and-verify) | All checks pass and both RPMs match their checksums. |
| Prepare the reader | [Kernel module guide](packaging/KERNEL.md) | The module loads and `/dev/sil6250` has owner `root:root` and mode `0600`. |
| Check the hardware | [Hardware test guide](physical/README.md) | The installed client finds the private library and can open and close the device. |
| Test two fingers | [Collect and review results](#collect-and-review-results) | Start with three trials per finger. Review any unexpected matches before running a longer session. |

For software testing, stop after the first step. The remaining steps involve local decisions about package installation and trust in a module signing key.

## Build and verify

Use Fedora 44 on x86_64 with these prerequisites.

- GCC, Make, Meson, Ninja, pkg-config, GLib and OpenSSL development files, and GObject Introspection
- Rust, Cargo, Python 3, `python3-rpm`, and `python3-gobject`
- Git, curl, cpio, `flock` from util-linux, `rpm-build`, DKMS, and `kernel-devel` matching the running kernel

The kernel module and Rust library are included in this repository. No additional checkout or submodule setup is required. The first build needs network access for any missing Fedora and Cargo dependencies.

Run these commands as a regular user. If you already have a checkout, start with `./scripts/verify.sh` in the project root.

```bash
git clone https://github.com/chaosky/sil6250-fedora.git
cd sil6250-fedora
./scripts/verify.sh
(cd dist && sha256sum -c SHA256SUMS)
```

The script checks source digests, builds two isolated copies of libfprint, runs the software tests, and builds and inspects two local RPMs. It leaves system authentication, SELinux, and Secure Boot settings unchanged. It does not install packages, load a module, open the reader, or contact the system fingerprint service.

Build files go in `build/`, logs in `build/logs/`, and unsigned RPMs in `dist/`. Checksums help detect changes to the files. They do not authenticate the builder. Rebuilding either library replaces its temporary sources and compiled files, so make edits in the project source tree.

| Path | Purpose |
|---|---|
| `vendor/sil6250/` | Pinned kernel module, Rust library, original license, and file checksums |
| `native/sil6250.c` | An asynchronous `FpDevice` driver for enrollment and identification. libfprint handles verification as identification against one template. |
| `native/overlay.py` | Registers the driver in a private copy of the libfprint source tree |
| `ffi/`, `include/sil6250_ffi.h` | C interface to the Rust capture, feature extraction, and matching code |
| `build/test/prefix/` | Test library with fixed input, for software tests only |
| `build/real/prefix/` | Hardware build with the SIL6250 driver and Rust implementation |
| `dist/sil6250-dkms-*.rpm` | Kernel sources and a root-only udev rule. Module registration, signing, and loading are manual. |
| `dist/sil6250-test-*.rpm` | Hardware test client, private library, and reporting tool |

## Rerun individual tests

After a full build, run any of these checks from the project root.

```bash
cargo test --manifest-path ffi/Cargo.toml --locked --release
./tests/run-native.sh
./tests/pipeline/run.sh
```

- **Rust unit tests** check fingerprint templates and operation state without personal fingerprint data.
- **Native driver tests** use a C test implementation and the public libfprint API. They exercise 15-stage enrollment, retries, template readback, matches, rejections, identification across multiple templates, errors, cancellation, and recovery.
- **[Offline integration tests](tests/pipeline/README.md)** pass synthetic samples through the native driver and Rust matcher. They cannot establish firmware compatibility or estimate real-world error rates.

The private driver uses libfprint's virtual device discovery interface. It accepts only `FP_SIL6250=/dev/sil6250`. Seeing the device in the list confirms driver registration only. To verify the hardware, check the device node, open the reader, and test communication, enrollment, and verification. The hardware build cannot switch to simulated input at runtime.

## Collect and review results

Read the [kernel module guide](packaging/KERNEL.md) for preflight checks, signing, and rollback. Keep Secure Boot and SELinux enabled and check the origin of any local signing certificate before trusting it. Follow the [hardware test guide](physical/README.md) to inspect and install both packages. The interactive prompts and reports are in Chinese. The guide explains the prompts in English.

Run one command at a time as a regular user from the project root. Check each result before continuing. Only `--open` and `--run` use `sudo` to launch the installed device client. Touch the sensor lightly without pressing the power button.

```bash
./scripts/collect.sh --probe
./scripts/collect.sh --open
./scripts/collect.sh --run --trials 3
./scripts/collect.sh --run
```

Each `--run` starts a fresh enrollment and tests the enrolled finger and a different finger. The short run uses three trials per finger. The default is 30. If the reader accepts the other finger, stop and review the session before considering any authentication use.

Each invocation creates a directory under `results/` with a UTC timestamp and a random suffix. Start with `report.txt`, then check `events.csv` and `environment.txt`. A failed preflight may leave no CSV. The report counts only matches and rejections in its rates and lists retries, timeouts, and device errors separately.

Software tests do not exercise the physical kernel interface, embedded controller communication, suspend and resume, or liveness detection. They cannot establish biometric security. This project provides no system-wide template encryption or login integration.

## Licensing and source

The driver and Rust FFI use GPL-2.0-only. Independent build, packaging, and reporting tools use MIT. See [LICENSE](LICENSE) for the scope of each license and [LICENSES/](LICENSES/) for the full texts.

The bundled kernel module and Rust library retain the notices from [AlexDaichendt/sil6250-linux](https://github.com/AlexDaichendt/sil6250-linux/tree/c09cb5ae18070090f7d8fa6692164fe8dab5021d). The upstream repository includes an LGPL 2.1 license file and GPL-2.0 identifiers in source files. See the [third-party notices](THIRD_PARTY_NOTICES.md) for details.
