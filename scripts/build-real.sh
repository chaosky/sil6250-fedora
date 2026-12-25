#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $EUID != 0 ]] || exit 1
(cd vendor/sil6250 && sha256sum -c SHA256SUMS)
export CARGO_TARGET_DIR="$PWD/ffi/target"
cargo test --manifest-path ffi/Cargo.toml --locked --release
cargo build --manifest-path ffi/Cargo.toml --locked --release
cp ffi/target/release/libsil6250_ffi.a build/real/
scripts/build-lib.sh real
