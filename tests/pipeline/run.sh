#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build a separate library solely for this unprivileged, in-process test.
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ $EUID != 0 ]] || { echo 'Use a normal user.' >&2; exit 1; }
tmp=$(mktemp -d /tmp/sil6250-pipeline.XXXXXXXX)
trap 'rm -r -- "$tmp"' EXIT
umask 077
ulimit -c 0
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/dev/null DBUS_SESSION_BUS_ADDRESS=unix:path=/dev/null
export CARGO_TARGET_DIR="$tmp/cargo"
mkdir -p "$tmp/local/"{build/input,ffi,vendor}
cp -r vendor/sil6250 "$tmp/local/vendor/"
(cd "$tmp/local/vendor/sil6250" && sha256sum -c SHA256SUMS)
cp -r ffi/{Cargo.toml,Cargo.lock,src} "$tmp/local/ffi"
cp -r scripts include native "$tmp/local/"
cp build/input/{*.rpm,*.tar.gz} "$tmp/local/build/input/"
cp tests/pipeline/{sensor.rs,pipeline.c} "$tmp/local/"
cd "$tmp/local"
(cd build/input && sha256sum -c ../../scripts/SHA256SUMS)
scripts/prepare.sh
# Change only the engine and lock in the disposable FFI copy. Gallery, state
# machine, thresholds, C exports and native callbacks are the production code.
python3 - <<'PY'
from pathlib import Path
src = Path("ffi/src/lib.rs")
s = src.read_text()
s = s.replace("use sil6250::{Engine, Features, Frame, PskMode};", "use sil6250::{Features, Frame};")
s = s.replace("use std::fs::{File, OpenOptions};", "use std::fs::File;")
s = s.replace("use std::os::unix::fs::{FileTypeExt, OpenOptionsExt};", "")
s = s.replace('const DEVICE: &str = "/dev/sil6250";', Path("sensor.rs").read_text())
a = s.index("    fn new_engine()")
b = s.index("        Ok(Self {", a)
s = s[:a]+'''    fn new_engine() -> io::Result<Engine> { Engine::new() }
    fn open() -> io::Result<Self> {
        let lock = File::open("/dev/null")?;
'''+s[b:]
if "/dev/sil6250" in s or "struct Engine(usize)" not in s:
    raise SystemExit("Unexpected transport boundaries")
src.write_text(s)
PY
cargo build --manifest-path ffi/Cargo.toml --release --frozen
cp "$CARGO_TARGET_DIR/release/libsil6250_ffi.a" build/test/
scripts/build-lib.sh test >"$tmp/build.log" 2>&1 || { tail -40 "$tmp/build.log"; exit 1; }
lib=$PWD/build/test/prefix/lib64
export PKG_CONFIG_PATH="$lib/pkgconfig"
[[ "$(pkg-config --variable=libdir libfprint-2)" == "$lib" ]]
cc -std=gnu11 -Wall -Werror pipeline.c -o pipeline $(pkg-config --cflags --libs libfprint-2)
export LD_LIBRARY_PATH="$lib"
ldd ./pipeline | grep -F "=> $lib/libfprint-2.so.2 "
export FP_DRIVERS_ALLOWLIST=sil6250 FP_SIL6250=/dev/sil6250
G_DEBUG=fatal-warnings timeout 30s ./pipeline
