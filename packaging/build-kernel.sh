#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build only a source RPM payload, never install or sign the test module.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
[[ $EUID != 0 ]] || { echo 'Build as a normal user.' >&2; exit 1; }
(cd vendor/sil6250 && sha256sum -c SHA256SUMS)
version=0.1.0
name=sil6250-dkms
build=$(mktemp -d /tmp/sil6250-kernel.XXXXXXXX)
trap 'rm -r -- "$build"' EXIT
kdir=/lib/modules/$(uname -r)/build
[[ -f "$kdir/Makefile" ]] || { echo "Missing matching kernel-devel at $kdir" >&2; exit 1; }
mkdir -p "$build"/{SOURCES,check,unpack} "$root/dist"
archive=$build/SOURCES/$name-$version.tar.gz
# Stage an explicit file list. Build artifacts stay outside the vendor tree.
sources=$build/$name-$version
mkdir -p "$sources/kernel"
install -m 0644 vendor/sil6250/kernel/{dkms.conf,Makefile,sil6250.c,sil6250_uapi.h,69-sil6250.rules} "$sources/kernel/"
install -m 0644 vendor/sil6250/LICENSE LICENSES/GPL-2.0-only.txt THIRD_PARTY_NOTICES.md THIRD_PARTY_NOTICES.zh.md "$sources/"
tar -C "$build" -cf - "$name-$version" | gzip -n > "$archive"
tar -xzf "$archive" -C "$build/check" --strip-components=1
src=$build/check/kernel
grep -Fxq "PACKAGE_VERSION=\"$version\"" "$src/dkms.conf"
udevadm verify "$src/69-sil6250.rules"
make -C "$src" KDIR="$kdir" W=1 -j"${JOBS:-4}"
[[ $(modinfo -F vermagic "$src/sil6250.ko" | cut -d' ' -f1) == "$(uname -r)" ]]
modinfo -F alias "$src/sil6250.ko" | grep -Fx 'acpi*:SIL6250:*'
rpmbuild -bb --define "_topdir $build" "$root/packaging/kernel.spec"
rpm_files=("$build/RPMS/noarch/$name-$version-"*.noarch.rpm)
[[ ${#rpm_files[@]} == 1 ]]
rpm_file=${rpm_files[0]}
rpm -K "$rpm_file"
[[ -z $(rpm -qp --scripts --triggers "$rpm_file") ]]
# Compare installed paths and contents with the exact files used for this build.
rpm2cpio "$rpm_file" | (cd "$build/unpack" && cpio -idm --quiet --no-absolute-filenames)
(
    cd "$build/unpack"
    [[ $(find . ! -type d | wc -l) == 9 ]]
    for file in dkms.conf Makefile sil6250.c sil6250_uapi.h; do
        cmp "$src/$file" "usr/src/sil6250-$version/$file"
    done
    cmp "$src/69-sil6250.rules" usr/lib/udev/rules.d/69-sil6250.rules
    for file in LICENSE GPL-2.0-only.txt THIRD_PARTY_NOTICES.md THIRD_PARTY_NOTICES.zh.md; do
        cmp "$sources/$file" "usr/share/licenses/$name/$file"
    done
)
rpm -qpl "$rpm_file"
install -m 0644 "$rpm_file" "$root/dist/"
echo "Verified $root/dist/$(basename "$rpm_file")"
