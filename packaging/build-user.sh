#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Local Fedora 44 RPM. No installation and no privileged actions.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $EUID != 0 ]] || { echo "Build as the regular user." >&2; exit 1; }
stage="$PWD/build/stage"
private=usr/libexec/sil6250-test
licenses=usr/share/licenses/sil6250-test
files=("$private"/{sil6250-check,report.py,libfprint-2.so.2})
license_files=("$licenses"/{LICENSE,GPL-2.0-only.txt,MIT.txt,THIRD_PARTY_NOTICES.md,THIRD_PARTY_NOTICES.zh.md,libfprint-COPYING})
for item in "${files[@]}" "${license_files[@]}"; do
    [[ -f "$stage/$item" && ! -L "$stage/$item" ]] || {
        echo "Expected a regular file: $stage/$item" >&2; exit 1;
    }
done
[[ -d "$stage/$licenses" && ! -L "$stage/$licenses" ]]
[[ -z $(find "$stage/$licenses" ! -type d ! -type f -print -quit) ]]
# Avoid publishing accidental references to user-writable build directories.
mapfile -t paths < <(LC_ALL=C readelf -d "$stage/$private/sil6250-check" |
    awk '/[(](RUNPATH|RPATH)[)]/ {print $NF}')
[[ ${#paths[@]} == 1 && ${paths[0]} == "[/$private]" ]] ||
    { echo "Missing or unsafe private library search path" >&2; exit 1; }
if LC_ALL=C readelf -d "$stage/$private/libfprint-2.so.2" | grep -E '[(](RUNPATH|RPATH)[)]'; then
    echo "Unexpected search path on private libfprint" >&2; exit 1
fi
mkdir -p build dist
top=$(mktemp -d "$PWD/build/rpmbuild-user.XXXXXXXX")
trap 'rm -r -- "$top"' EXIT
mkdir -p "$top"/{BUILD,BUILDROOT,SOURCES,RPMS,SRPMS}
tar -C "$stage" -cf "$top/SOURCES/stage.tar" "${files[@]}" "${license_files[@]}"
rpmbuild --define "_topdir $top" -bb packaging/user.spec
packages=("$top"/RPMS/x86_64/sil6250-test-*.rpm)
[[ ${#packages[@]} == 1 && -f ${packages[0]} ]]
pkg=${packages[0]}
rpm -K "$pkg"
deps=$(rpm -qp --provides "$pkg"; rpm -qp --requires "$pkg")
if grep -q '^libfprint-2\.so' <<<"$deps"; then
    echo "Private libfprint leaked into package dependencies" >&2; exit 1
fi
[[ -z $(rpm -qp --scripts "$pkg") ]]
if rpm -qpl "$pkg" | grep -Ev "^/($private|$licenses)(/|$)"; then
    echo "Package contains files outside its private directories" >&2; exit 1
fi
mkdir "$top/unpack"
rpm2cpio "$pkg" | (cd "$top/unpack" && cpio -idm --quiet --no-absolute-filenames)
for item in "${license_files[@]}"; do
    cmp "$stage/$item" "$top/unpack/$item"
done
install -m 0644 "$pkg" dist/
echo "Built dist/$(basename "$pkg")"
