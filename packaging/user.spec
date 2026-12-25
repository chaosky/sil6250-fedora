# SPDX-License-Identifier: MIT
# This local binary package is built from a private, already compiled staging tree.
%global debug_package %{nil}
%global _build_id_links none
%global __provides_exclude_from ^%{_libexecdir}/sil6250-test/.*$
%global __requires_exclude ^libfprint-2[.]so[.]2.*$

Name:           sil6250-test
Version:        0.1.0
Release:        2%{?dist}
Summary:        Isolated SIL6250 reader test using a private copy of libfprint
License:        GPL-2.0-only AND LGPL-2.1-or-later AND NIST-PD AND MIT
ExclusiveArch:  x86_64
Source0:        stage.tar
Requires:       /usr/bin/python3

%description
Standalone host-side reader checks with in-memory enrollment and CSV reporting.
No fprintd, PAM, system library or device policy modifications.

%prep
%build
%install
mkdir -p "%{buildroot}"
tar -xf "%{SOURCE0}" -C "%{buildroot}"

%files
%dir %{_libexecdir}/%{name}
%{_libexecdir}/%{name}/sil6250-check
%{_libexecdir}/%{name}/libfprint-2.so.2
%{_libexecdir}/%{name}/report.py
%license %{_datadir}/licenses/%{name}

%changelog
* Fri Dec 25 2026 Local SIL6250 build <localhost@localhost> - 0.1.0-2
- Include third-party notices, vendored source license and test utility license
* Fri Dec 25 2026 Local SIL6250 build <localhost@localhost> - 0.1.0-1
- Package isolated test client and private driver
