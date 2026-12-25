#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build and verify two isolated test RPMs. No installation or hardware access.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $EUID != 0 ]] || { echo 'Build as an unprivileged user.' >&2; exit 1; }
umask 022
ulimit -c 0
mkdir -p build/logs dist
exec 9>build/verify.lock
flock -n 9 || { echo 'Verification already running.' >&2; exit 1; }
unset LD_LIBRARY_PATH LD_PRELOAD FP_SIL6250 FP_DEVICE_EMULATION FP_DRIVERS_ALLOWLIST
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/dev/null DBUS_SESSION_BUS_ADDRESS=unix:path=/dev/null
run() {
    local label=$1 log="build/logs/$1.log"
    shift
    printf '%-19s ' "$label"
    if "$@" >"$log" 2>&1; then echo OK
    else echo "FAILED ($log)" >&2; tail -35 "$log" >&2; exit 1; fi
}
run inputs scripts/prepare.sh
run production scripts/build-real.sh
run libfprint-unit meson test -C build/real/obj --no-rebuild --suite unit-tests --print-errorlogs
run fixture scripts/build-fixture.sh
run test-library scripts/build-lib.sh test
run driver tests/run-native.sh
run pipeline tests/pipeline/run.sh
run repeat bash -ec 'for i in {1..10}; do tests/run-native.sh >build/logs/repeat-$i.log; cmp build/logs/{driver,repeat-$i}.log; done'
run cli scripts/stage.sh
run reports bash -ec 'cd physical && python3 -B -m unittest -v test_report'
run kernel-rpm packaging/build-kernel.sh
run test-rpm packaging/build-user.sh
run rpm-preflight tests/check-packages.sh
echo 'No RPMs installed. Hardware, suspend/resume and real-finger tests are pending.'
