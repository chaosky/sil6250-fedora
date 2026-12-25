#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Fedora 44 x86_64, no system install. Build inputs are pinned by SHA-256.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
[[ $EUID != 0 ]] || { echo 'Use a normal user to build.' >&2; exit 1; }
mkdir -p build/{input,real/pkgconfig,test/pkgconfig,deps} dist
cd build/input
base=https://kojipkgs.fedoraproject.org/packages
fetch() {
    local pkg=$1 version=$2 release=$3
    [[ -f "$pkg.rpm" ]] || curl --retry 2 -fsSL "$base/$pkg/$version/$release/x86_64/$pkg-devel-$version-$release.x86_64.rpm" -o "$pkg.rpm"
}
fetch json-glib 1.10.8 5.fc44
fetch libgusb 0.4.9 5.fc44
fetch libusb1 1.0.30 1.fc44
fetch libfprint 1.94.100 1.fc44
if [[ ! -f libfprint-v1.94.100.tar.gz ]]; then
    curl -fsSL "$base/libfprint/1.94.100/1.fc44/src/libfprint-1.94.100-1.fc44.src.rpm" -o src.rpm
    echo 'bf003e0535ca03626110077f747e3dedb6eb9130d83309d75f3d21743edc9089  src.rpm' | sha256sum -c -
    rpm2cpio src.rpm | cpio -idm --quiet --no-absolute-filenames 'libfprint-v1.94.100.tar.gz' './libfprint-v1.94.100.tar.gz'
fi
sha256sum -c "$root/scripts/SHA256SUMS"
cd ../deps
for pkg in json-glib libgusb libusb1 libfprint; do
    rpm2cpio "../input/$pkg.rpm" | cpio -idmu --quiet --no-absolute-filenames
done
for lib in usr/lib64/*.so; do
    soname=$(readlink "$lib")
    [[ -f /usr/lib64/$soname ]]
    ln -sfn "/usr/lib64/$soname" usr/lib64/
done
sed -i "s|=/usr|=$PWD/usr|g" usr/lib64/pkgconfig/*.pc
printf 'export PKG_CONFIG_PATH=%q${PKG_CONFIG_PATH:+:"$PKG_CONFIG_PATH"}\n' "$PWD/usr/lib64/pkgconfig" >../local.env
cd "$root"
for mode in real test; do
    cat > "build/$mode/pkgconfig/sil6250-ffi.pc" <<PC
Name: sil6250-ffi
Version: 0.1.0
Description: Local SIL6250 $mode adapter
Cflags: -I$root/include
Libs: -L$root/build/$mode -lsil6250_ffi -lssl -lcrypto -lm -lpthread -ldl
PC
done
