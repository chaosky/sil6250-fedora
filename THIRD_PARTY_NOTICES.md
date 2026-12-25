# Third-party notices

**English** | [简体中文](THIRD_PARTY_NOTICES.zh.md)

Third-party components retain their original copyright notices, licenses, and disclaimers. The component licensing rules in the repository root apply only to original work in this project.

## SIL6250 kernel module and Rust library

This project uses [AlexDaichendt/sil6250-linux](https://github.com/AlexDaichendt/sil6250-linux/tree/c09cb5ae18070090f7d8fa6692164fe8dab5021d) at commit `c09cb5ae18070090f7d8fa6692164fe8dab5021d`. The kernel module credits Alexander Daichendt as its author.

The following files in `vendor/sil6250/` are unmodified copies from that commit. This project generates `vendor/sil6250/SHA256SUMS` to list the files and their checksums.

- The module source, interface header, Makefile, DKMS configuration, and udev rule in `kernel/`.
- The Rust library in `sil6250/src/` and its `sil6250/Cargo.toml` manifest.
- The upstream repository's top-level `LICENSE` file.

The upstream kernel source, header, and Rust source files carry `SPDX-License-Identifier: GPL-2.0`, while the upstream `LICENSE` contains the GNU LGPL 2.1 text. This project preserves both declarations as published. It does not resolve the discrepancy or change the upstream license. Confirm the applicable terms with upstream before redistributing these files.

## libfprint and Fedora build inputs

The build uses [libfprint v1.94.100](https://gitlab.freedesktop.org/libfprint/libfprint/-/tree/v1.94.100) from the tarball in the [Fedora 44 source RPM](https://kojipkgs.fedoraproject.org/packages/libfprint/1.94.100/1.fc44/src/libfprint-1.94.100-1.fc44.src.rpm). The build scripts add this project's SIL6250 driver to the Meson configuration of a separate source tree. The user-space test RPM includes the resulting private library.

Fedora's libfprint spec lists `LGPL-2.1-or-later AND NIST-PD`. Most of the library is licensed under LGPL 2.1 or later. The NIST code in `libfprint/nbis/` carries public domain notices and disclaimers. See libfprint's `COPYING` file and the notices in individual source files for the applicable terms.

## Other dependencies

`ffi/Cargo.lock` records Rust dependency versions and sources. The Fedora development packages include libfprint, libgusb, libusb1, and json-glib. See `scripts/prepare.sh` for versions and `scripts/SHA256SUMS` for checksums. Each dependency retains its upstream license. Before distributing a build, check which dependencies it includes and review their notices.
