# Test the SIL6250 kernel module on Fedora 44

**English** | [简体中文](KERNEL.zh.md)

The `sil6250-dkms` RPM contains the pinned module sources, license files, and a udev rule that restricts device access to root. It has no install or uninstall scripts. Installing it leaves DKMS registration, Machine Owner Key (MOK) enrollment, and module loading to you. It leaves Fedora’s `fprintd` and PAM configuration unchanged.

The upstream kernel files carry `GPL-2.0` SPDX identifiers, while the upstream `LICENSE` contains the LGPL 2.1 text. Confirm the terms with upstream before redistributing the package.

## Build and inspect the RPM

From the project root, run the following commands as a regular user. You need the C build tools, `rpm-build`, and a `kernel-devel` package matching the running kernel. An unpacked project source archive works too.

The build script checks `vendor/sil6250/SHA256SUMS`, copies the sources from `vendor/sil6250/kernel/` into a temporary directory, and test-builds the module. It checks the udev rule, kernel version, and ACPI alias, compares the RPM contents with the source and license files, then discards the temporary `.ko`. The local RPM is unsigned. Its digests verify file integrity only.

```bash
./packaging/build-kernel.sh
pkg=./dist/sil6250-dkms-0.1.0-2.fc44.noarch.rpm
rpm -K "$pkg"
rpm -qpl "$pkg"
rpm -qp --scripts "$pkg"
uname -r
rpm -q dkms kernel-devel-"$(uname -r)"
mokutil --sb-state
mokutil --list-new
dkms status -m sil6250
modinfo sil6250
ls -ld /usr/src/sil6250-* /etc/udev/rules.d/*sil6250* /sys/module/sil6250
cat /sys/bus/platform/devices/SIL6250:00/modalias
```

On a first install, expect `modinfo` and `ls` to report missing files. If you find an existing package, module, udev rule, or DKMS entry for SIL6250, check its origin before proceeding. Check for pending MOK requests as well.

**Keep Secure Boot and SELinux enabled.** Run the privileged steps individually and enter your administrator password locally when prompted. Stop if a command fails unexpectedly.

## Register, build, and sign the module

```bash
sudo dnf install "$pkg"
sudo dkms add -m sil6250 -v 0.1.0
sudo dkms build -m sil6250 -v 0.1.0 -k "$(uname -r)"
sudo dkms install -m sil6250 -v 0.1.0 -k "$(uname -r)"
dkms status -m sil6250
modinfo -F filename sil6250
modinfo -F signer sil6250
modinfo -F sig_key sil6250
```

Check the signing certificate path in the DKMS build log. Replace the default path below if your system uses a different one. Stop if the module is unsigned, the signer differs from the expected one, or you cannot verify the certificate’s origin. Never import a private key or a certificate from another computer.

```bash
cert=/var/lib/dkms/mok.pub
sudo openssl x509 -inform DER -in "$cert" -noout -subject -serial -fingerprint -sha256
sudo mokutil --test-key "$cert"
```

If `mokutil --test-key` confirms that the certificate is already enrolled, skip the import. Otherwise, verify that this is the signing certificate for DKMS on this computer. **Enrolling the key means trusting all modules signed with it.** Proceed only if you accept that trust.

```bash
sudo mokutil --import "$cert"
mokutil --list-new
```

Choose a one-time password when prompted by `mokutil --import`. After checking the pending request, save your work and reboot. In MOK Manager, select **Enroll MOK**, check the certificate details, confirm with your one-time password, and finish rebooting. Cancel enrollment if you cannot verify the certificate.

## Load the module and check the device

After any reboot, check that the running kernel has the expected signed module. The system may have loaded it automatically when it detected the ACPI device.

```bash
mokutil --sb-state
dkms status -m sil6250 -k "$(uname -r)"
modinfo -F signer sil6250
sudo udevadm control --reload
sudo modprobe sil6250
udevadm settle
ls -lZ /dev/sil6250
readlink -f /sys/bus/platform/devices/SIL6250:00/driver
journalctl -k -b -g 'sil6250|SIL6250' --no-pager
```

Confirm that `/dev/sil6250` is a character device owned by `root:root` with mode `0600`. Keep those permissions and leave Fedora’s `fprintd` and PAM settings unchanged.

Continue with the [hardware tests](../physical/README.md). Lift your finger between presses and wait at least one second after each prompt before touching the reader. If it does not respond, lift your finger again and pause. The driver waits for a release between operations so it cannot count the same touch twice.

## Roll back

Close all test programs using the device. Use the following steps only if you registered `sil6250/0.1.0` during this procedure. If the module will not unload, stop and check what is using it. Never force removal.

The upstream DKMS configuration sets `AUTOINSTALL=yes`. After registration, DKMS may also build the module for newer kernels. Review `dkms status` first. The `--all` option below removes only the specified module and version across kernels. Remove the `sil6250-dkms` package last. Review the DNF transaction to make sure it keeps DKMS and unrelated modules. Leave any shared MOK in place.

```bash
dkms status -m sil6250
if test -d /sys/module/sil6250; then sudo modprobe -r sil6250; fi
sudo dkms remove -m sil6250 -v 0.1.0 --all
sudo dnf remove --no-autoremove sil6250-dkms
sudo udevadm control --reload
dkms status -m sil6250
```
