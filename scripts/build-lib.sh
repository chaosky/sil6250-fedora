#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build only a private libfprint. Never drop a replacement in /usr or /usr/local.
set -euo pipefail
cd "$(dirname "$0")/.."
mode=${1:-real}
[[ $mode == real || $mode == test ]] || { echo 'Usage: build-lib.sh [real|test]' >&2; exit 2; }
[[ $EUID != 0 ]] || { echo 'Use a normal user to build.' >&2; exit 1; }
root=$PWD
out=$PWD/build/$mode
source build/local.env
export XDG_DATA_DIRS="$root/build/deps/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export PKG_CONFIG_PATH="$out/pkgconfig:$PKG_CONFIG_PATH"
[[ "$(pkg-config --variable=pcfiledir sil6250-ffi)" == "$out/pkgconfig" && -f "$out/libsil6250_ffi.a" ]] ||
    { echo "Build the $mode FFI first" >&2; exit 1; }
(cd build/input && sha256sum -c "$root/scripts/SHA256SUMS")
# These directories contain only unpacked sources and local build products.
python3 - "$out" <<'PY'
from pathlib import Path
import sys, shutil
base = Path(sys.argv[1])
if base.resolve() != base:
    raise SystemExit("Refusing symlinked build path")
for name in ("src", "obj", "prefix"):
    tree = base / name
    if tree.exists():
        if not (base/".libfprint-private").is_file():
            raise SystemExit(f"Unexpected existing build tree: {tree}")
        shutil.rmtree(tree)
(base/".libfprint-private").touch()
PY
mkdir "$out/src"
tar xzf build/input/libfprint-v1.94.100.tar.gz -C "$out/src" --strip-components=1
python3 native/overlay.py "$out/src"
meson setup "$out/obj" "$out/src" --prefix="$out/prefix" --libdir=lib64 \
    -Ddrivers=sil6250 -Ddoc=false -Dinstalled-tests=false -Dintrospection=true \
    -Dudev_rules=disabled -Dudev_hwdb=disabled -Dbuildtype=debugoptimized
meson compile -C "$out/obj" -j "${JOBS:-6}"
env -u DESTDIR meson install -C "$out/obj" --no-rebuild
export PKG_CONFIG_PATH="$out/prefix/lib64/pkgconfig:$PKG_CONFIG_PATH"
[[ "$(pkg-config --variable=libdir libfprint-2)" == "$out/prefix/lib64" ]]
