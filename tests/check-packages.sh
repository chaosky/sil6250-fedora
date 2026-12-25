#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Validate the actual built payload, without installing it or opening the reader.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $EUID != 0 ]] || exit 1
packages=()
for spec in packaging/{kernel,user}.spec; do
    filename=$(rpmspec -q --rpms --qf '%{NAME}-%{VERSION}-%{RELEASE}.%{ARCH}.rpm' "$spec")
    [[ -f "dist/$filename" ]]
    packages+=("dist/$filename")
done
rpm -K "${packages[@]}"
[[ -z "$(rpm -qp --scripts --triggers "${packages[@]}")" ]]
python3 - "${packages[@]}" <<'PY'
from pathlib import Path
import rpm, sys
ts = rpm.TransactionSet()
for name in sys.argv[1:]:
    with open(name, 'rb') as f:
        pkg = ts.hdrFromFdno(f)
    ts.addInstall(pkg, name, 'i')
deps = ts.check()
if deps:
    raise SystemExit(f'RPM dependency mismatch: {deps}')
print('PASS RPM dependency check (read-only)')
PY
work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT
for package in "${packages[@]}"; do
    rpm2cpio "$package" | (cd "$work" && cpio -idm --quiet --no-absolute-filenames)
    notices="$work/usr/share/licenses/$(rpm -qp --qf '%{NAME}' "$package")"
    cmp vendor/sil6250/LICENSE "$notices/LICENSE"
    cmp THIRD_PARTY_NOTICES.md "$notices/THIRD_PARTY_NOTICES.md"
    cmp THIRD_PARTY_NOTICES.zh.md "$notices/THIRD_PARTY_NOTICES.zh.md"
    cmp LICENSES/GPL-2.0-only.txt "$notices/GPL-2.0-only.txt"
done
cmp LICENSES/MIT.txt "$work/usr/share/licenses/sil6250-test/MIT.txt"
cmp build/real/src/COPYING "$work/usr/share/licenses/sil6250-test/libfprint-COPYING"
echo 'PASS packaged notices and license texts'
lab="$work/usr/libexec/sil6250-test"
export LD_LIBRARY_PATH="$lab"
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/dev/null DBUS_SESSION_BUS_ADDRESS=unix:path=/dev/null
if grep -aEq 'SIL_FIXTURE_CASE|DBUS_SESSION_BUS_ADDRESS' "$lab/libfprint-2.so.2"; then
    echo 'Unexpected fixture in RPM' >&2; exit 1
fi
ldd -r "$lab/sil6250-check" >"$work/ldd"
grep -F "libfprint-2.so.2 => $lab/libfprint-2.so.2" "$work/ldd"
if grep -Eq 'undefined symbol|not found' "$work/ldd"; then exit 1; fi
# Confirm the packaged driver loads via native FpContext. No open/claim.
export FP_SIL6250=/dev/sil6250 FP_DRIVERS_ALLOWLIST=sil6250
timeout 15s python3 - <<'PY'
import gi
gi.require_version("FPrint", "2.0")
from gi.repository import FPrint
ctx = FPrint.Context()
devices = ctx.get_devices()
assert len(devices) == 1
d = devices[0]
assert d.get_driver() == 'sil6250'
assert d.get_nr_enroll_stages() == 15 and not d.is_open()
assert d.has_feature(FPrint.DeviceFeature.VERIFY)
assert not d.has_feature(FPrint.DeviceFeature.STORAGE)
print("PASS packaged libfprint driver registered (no physical device opened)")
PY
code=0
timeout 10s "$lab/sil6250-check" --probe >"$work/probe.csv" || code=$?
if [[ ! -e /dev/sil6250 ]]; then
    [[ $code = 2 ]]
    grep -q '^node,1,1,missing,' "$work/probe.csv"
else
    [[ $code = 0 || $code = 2 ]]
fi
python3 -B "$lab/report.py" "$work/probe.csv"
echo 'PASS package preflight'
# Older local releases can remain in dist/. Publish checksums only for the
# packages that were just inspected, and preserve the prior manifest on failure.
(cd dist && sha256sum "${packages[@]#dist/}" > "$work/SHA256SUMS" && sha256sum -c "$work/SHA256SUMS")
install -m644 "$work/SHA256SUMS" dist/SHA256SUMS
