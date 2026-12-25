# SIL6250 内核层独立验证（Fedora 44）

[English](KERNEL.md) | **简体中文**

`sil6250-dkms` RPM 只提供固定版本的内核模块源码、许可文件和仅允许 root 访问设备的 udev 规则。软件包不含安装或卸载脚本。安装后仍需手动登记 DKMS、按需登记机器所有者密钥（MOK）和加载驱动。安装不会替换 Fedora 原生 `fprintd` 或更改 PAM 配置。

上游内核文件的 SPDX 标识为 `GPL-2.0`，上游根目录的 `LICENSE` 则是 LGPL 2.1 文本。公开再分发前请向上游核实授权。

## 构建和预检

在工程根目录以普通用户运行。需要当前内核的 kernel-devel、编译工具和 rpm-build。脚本先核对 `vendor/sil6250/SHA256SUMS`，从项目内的 `vendor/sil6250/kernel/` 复制模块源码到临时目录，试编译模块并检查 udev 规则、内核版本和 ACPI 别名，核对 RPM 中的源码与许可文件，最后丢弃临时 `.ko`。可直接使用解压后的源码包。本地 RPM 未签名，摘要只校验文件一致性。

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

首次安装时模块和源码目录不存在是正常的。若存在同名软件包、驱动、规则或 DKMS 记录，先核对来源，避免覆盖已有安装。确认没有其他待处理 MOK 请求。以下命令需要你在本机输入管理员密码，逐步执行，遇到意外错误就先停止。**保持 Secure Boot 和 SELinux 开启。**

## 手动构建和签名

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

使用 DKMS 构建日志里实际显示的公钥证书路径。下面是默认路径示例。如果没有签名、签发者不符或证书来源不明，先停止。不要导入私钥或来自其他设备的证书。

```bash
cert=/var/lib/dkms/mok.pub
sudo openssl x509 -inform DER -in "$cert" -noout -subject -serial -fingerprint -sha256
sudo mokutil --test-key "$cert"
```

若证书已经受信任，不必再导入。否则核实这是本机 DKMS 使用的签名证书，确认信任该密钥签出的所有模块后，才执行下列命令。导入时自行设置一次性密码。保存工作，重启进入 MOK Manager，选择 Enroll MOK，核对证书信息并确认，然后完成重启。若无法确认，取消登记。

```bash
sudo mokutil --import "$cert"
mokutil --list-new
```

## 加载和验证

重启后重新确认当前内核有相应的已签名模块。设备可能已由 ACPI 自动加载。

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

确认 `/dev/sil6250` 是字符设备，属主和属组为 `root:root`、权限为 `0600`。不要放宽权限。保持 Fedora 原生 `fprintd` 与 PAM 配置不变。

接下来按[真机测试说明](../physical/README.zh.md)操作。每一步都先抬手，待本次提示出现后至少一秒再按。如果没有响应，请再次抬手并稍候。应用保留跨操作抬手检测，避免连续使用同一次触碰。

## 回滚

先关闭所有使用此设备的测试程序。仅在本次新登记了 sil6250/0.1.0 时执行，卸载失败不要强行移除。上游设置 AUTOINSTALL=yes，在手动登记后，未来新内核可能也有对应模块。以下 --all 只针对明确指定的模块名和版本。先检查 dkms status，再删除 DKMS 登记，最后卸载源码包。检查 dnf 事务，勿删除其他模块或 DKMS 本身。不要清空或删除共享 MOK。

```bash
dkms status -m sil6250
if test -d /sys/module/sil6250; then sudo modprobe -r sil6250; fi
sudo dkms remove -m sil6250 -v 0.1.0 --all
sudo dnf remove --no-autoremove sil6250-dkms
sudo udevadm control --reload
dkms status -m sil6250
```
