#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# The test-only library is linked against an ABI fixture. No access to fprintd.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $EUID != 0 ]] || { echo 'Do not run this test as root.' >&2; exit 1; }
ulimit -c 0
lib="$PWD/build/test/prefix/lib64"
export PKG_CONFIG_PATH="$lib/pkgconfig"
[[ "$(pkg-config --variable=libdir libfprint-2)" == "$lib" ]]
grep -aq SIL_FIXTURE_CASE "$lib/libfprint-2.so.2" ||
    { echo 'Isolated fixture library required.' >&2; exit 1; }
cc -std=gnu11 -Wall -Werror tests/native.c -o build/test/native \
    $(pkg-config --cflags --libs libfprint-2)
export LD_LIBRARY_PATH="$lib"
export FP_DRIVERS_ALLOWLIST=sil6250 FP_SIL6250=/dev/sil6250
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/dev/null DBUS_SESSION_BUS_ADDRESS=unix:path=/dev/null
G_DEBUG=fatal-warnings timeout 20s build/test/native
