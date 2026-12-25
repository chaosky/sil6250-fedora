#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $EUID != 0 ]] || exit 1
source build/local.env
export PKG_CONFIG_PATH="$PWD/build/real/prefix/lib64/pkgconfig:$PKG_CONFIG_PATH"
dest=/usr/libexec/sil6250-test
stage=$PWD/build/stage$dest
licenses=$PWD/build/stage/usr/share/licenses/sil6250-test
lib="$PWD/build/real/prefix/lib64/libfprint-2.so.2"
[[ "$(pkg-config --variable=libdir libfprint-2)" == "$PWD/build/real/prefix/lib64" ]]
if grep -aEq 'SIL_FIXTURE_CASE|DBUS_SESSION_BUS_ADDRESS' "$lib" || ! grep -aq /dev/sil6250 "$lib"; then
    echo 'Refusing to stage test fixtures or unexpected library' >&2; exit 1
fi
mkdir -p "$stage" "$licenses"
make -B -C physical OUT="$stage/sil6250-check" CFLAGS='-O2 -g -Wall -Wextra -fstack-protector-strong -D_FORTIFY_SOURCE=3' LDFLAGS="-Wl,-rpath,$dest"
install -m755 physical/report.py "$stage/"
install -m755 "$lib" "$stage/"
install -m644 vendor/sil6250/LICENSE LICENSES/{GPL-2.0-only,MIT}.txt THIRD_PARTY_NOTICES.md THIRD_PARTY_NOTICES.zh.md "$licenses/"
install -m644 build/real/src/COPYING "$licenses/libfprint-COPYING"
readelf -d "$stage/sil6250-check" | grep -F "[$dest]"
LD_LIBRARY_PATH="$stage" ldd -r "$stage/sil6250-check" >build/linkage.log
grep -F "libfprint-2.so.2 => $stage/libfprint-2.so.2" build/linkage.log
if grep -Eq 'not found|undefined symbol' build/linkage.log; then exit 1; fi
