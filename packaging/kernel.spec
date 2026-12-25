# SPDX-License-Identifier: MIT
Name:           sil6250-dkms
Version:        0.1.0
Release:        2%{?dist}
Summary:        Silead SIL6250 kernel module sources for manual DKMS registration
License:        GPL-2.0-only
URL:            https://github.com/chaosky/sil6250-fedora
Source0:        %{name}-%{version}.tar.gz
BuildArch:      noarch
Requires:       dkms

%description
Source-only package for the SIL6250 ACPI mailbox driver and its root-only
udev rule. Registration, module signing, build and loading are manual.
The package does not install a fingerprint authentication service.

%prep
%autosetup -n %{name}-%{version}

%install
install -d -m 0755 %{buildroot}%{_prefix}/src/sil6250-%{version}
install -m 0644 kernel/{dkms.conf,Makefile,sil6250.c,sil6250_uapi.h} \
    %{buildroot}%{_prefix}/src/sil6250-%{version}/
install -Dm 0644 kernel/69-sil6250.rules %{buildroot}%{_udevrulesdir}/69-sil6250.rules

%files
%license LICENSE GPL-2.0-only.txt THIRD_PARTY_NOTICES.md THIRD_PARTY_NOTICES.zh.md
%{_prefix}/src/sil6250-%{version}/
%{_udevrulesdir}/69-sil6250.rules
