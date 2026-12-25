# Fedora 44 上的 SIL6250 指纹识别测试

[English](README.md) | **简体中文**

本项目用于测试 WIKO Hi MateBook 14 上的 Silead SIL6250 指纹传感器。测试程序通过私有的 libfprint 1.94.100 调用 Rust 指纹匹配库。无需指纹传感器或管理员权限，即可运行软件测试并构建两个 RPM。

**当前版本仅供独立测试。** 硬件兼容性和识别准确率仍需实测。请勿替换系统的 libfprint，也不要让系统的 `fprintd`、GDM 或 PAM 加载私有库。请勿用它解锁电脑或批准提权。录入模板只保存在测试进程的内存中，进程退出后即失效。

## 快速导航

| 目标 | 操作说明 | 检查要点 |
|---|---|---|
| 无硬件构建和测试 | [构建和验证](#构建和验证) | 所有检查通过，两个 RPM 摘要均匹配 |
| 准备传感器 | [内核模块指南](packaging/KERNEL.zh.md) | 模块已加载，`/dev/sil6250` 属于 `root:root`，权限为 `0600` |
| 检查设备 | [真机测试指南](physical/README.zh.md) | 已安装的程序能找到私有库，设备可以正常打开、关闭 |
| 测试两根手指 | [采集与复核结果](#采集与复核结果) | 先用每组 3 次的小样本检查流程，复核异常匹配后再考虑增加次数 |

只做软件测试时停在第一步即可。后续步骤涉及安装软件和信任内核模块签名密钥，需要在本机确认。

## 构建和验证

在 Fedora 44 x86_64 上准备以下工具和依赖。

- GCC、Make、Meson、Ninja、pkg-config、GLib 和 OpenSSL 开发文件、GObject Introspection
- Rust、Cargo、Python 3、`python3-rpm` 和 `python3-gobject`
- Git、curl、cpio、util-linux 提供的 `flock`、`rpm-build`、DKMS 和与当前内核匹配的 `kernel-devel`

仓库已包含 SIL6250 内核模块和 Rust 核心库，无需另行检出上游仓库或初始化子模块。首次构建需要联网获取缺失的 Fedora 和 Cargo 依赖。

请以普通用户运行以下命令。已有本仓库的用户可直接在工程根目录从 `./scripts/verify.sh` 开始。

```bash
git clone https://github.com/chaosky/sil6250-fedora.git
cd sil6250-fedora
./scripts/verify.sh
(cd dist && sha256sum -c SHA256SUMS)
```

脚本校验源码摘要，构建两份彼此隔离的 libfprint，运行软件测试，生成并检查两个本地 RPM。整个过程不安装软件包、不加载内核模块、不打开传感器、不连接系统指纹服务，也不改动系统认证、SELinux 或安全启动设置。

构建目录为 `build/`，各阶段日志位于 `build/logs/`，交付目录为 `dist/`。同一模式重新构建时会清理该模式的临时源码和编译产物，请将修改写在工程源文件中。RPM 为本地未签名包，文件摘要只帮助核对内容。

| 路径 | 用途 |
|---|---|
| `vendor/sil6250/` | 内核模块、Rust 核心库、原始许可文本与文件摘要 |
| `native/sil6250.c` | 实现 FpDevice，异步执行录入和识别，由 libfprint 将单模板验证转为识别 |
| `native/overlay.py` | 将驱动注册到 libfprint 1.94.100 的专用源码副本 |
| `ffi/`、`include/sil6250_ffi.h` | 封装上游 Rust 采集、特征提取和比较接口 |
| `build/test/prefix/` | 使用固定测试数据的私有库，禁止用于真实设备 |
| `build/real/prefix/` | 使用实际 Rust 实现的私有库，仅构建 SIL6250 驱动 |
| `dist/sil6250-dkms-*.rpm` | 内核模块源码和 root 专用 udev 规则，需单独登记、签名及加载 |
| `dist/sil6250-test-*.rpm` | 真机测试程序、私有库和结果汇总工具 |

## 分层复测

上述一键验证已包含跨层测试。准备好构建目录后，也可以单独运行对应层的检查。

```bash
cargo test --manifest-path ffi/Cargo.toml --locked --release
./tests/run-native.sh
./tests/pipeline/run.sh
```

- Rust 单元测试检查特征模板和操作状态。测试代码不接触个人指纹。
- 原生接口测试通过 libfprint 公共 API 检查 15 阶段录入、重试、读回模板、匹配与拒绝、多个模板识别、错误、取消及恢复。它链接独立的 C 测试实现，仅验证控制流程。
- [离线跨层测试](tests/pipeline/README.zh.md)用于检查原生驱动与 Rust 代码之间的数据传递。模拟样本不能用于估算真实误识率，也不能证明固件兼容。

私有驱动使用 libfprint 的虚拟设备发现接口，仅接受固定值 `FP_SIL6250=/dev/sil6250`。这是发现开关，设备枚举成功只代表驱动已注册。真实设备需要完成节点检查、打开、通信、录入和验证各步。硬件版和模拟版分别构建，真实库不提供运行时切换到模拟采集的选项。

## 采集与复核结果

先阅读[内核模块预检、签名和回退步骤](packaging/KERNEL.zh.md)。保持安全启动与 SELinux 开启，只信任已核实来源的本机证书。按[真机测试指南](physical/README.zh.md)核对并安装两个本地包。交互提示与报告使用简体中文。

以下命令均从工程根目录以普通用户运行，每步查看结果后再继续。只有 `--open` 和 `--run` 会通过 `sudo` 启动已安装的设备程序。轻触传感器即可，避免按下电源键。

```bash
./scripts/collect.sh --probe
./scripts/collect.sh --open
./scripts/collect.sh --run --trials 3
./scripts/collect.sh --run
```

每次 `--run` 都会重新录入，再分别测试已录入和未录入的手指。短测每组 3 次，默认每组 30 次。若未录入的手指也能通过，请停止认证集成并复核本次记录。

每次调用分别写入 `results/<UTC时间>-<随机后缀>/`。先看 `report.txt`，再根据需要对照 `events.csv` 和 `environment.txt`。预检失败时可能没有 CSV。报告使用明确匹配或拒绝的次数作为分母，重试、超时和设备错误单独统计。

软件测试无法验证真实的内核接口、嵌入式控制器通信、休眠恢复、活体检测或生物识别安全性。当前实现没有增加系统级模板加密，也不提供系统登录集成。

## 许可证与来源

本项目按组件授权。驱动和 Rust FFI 使用 GPL-2.0-only，独立的构建、打包和报告工具使用 MIT。各文件的适用范围见 [组件许可说明](LICENSE.zh.md)，完整许可文本在 [LICENSES/](LICENSES/)。

[AlexDaichendt/sil6250-linux](https://github.com/AlexDaichendt/sil6250-linux/tree/c09cb5ae18070090f7d8fa6692164fe8dab5021d) 的内核模块与 Rust 核心库保留原始许可声明。上游根目录的 LGPL-2.1 文本与部分源码的 GPL-2.0 标识不同。详见[第三方说明](THIRD_PARTY_NOTICES.zh.md)。
