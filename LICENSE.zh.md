# SIL6250 Fedora 组件许可

[English](LICENSE) | **简体中文**

Copyright (c) 2026 chaosky

本仓库按组件授权。各项许可仅适用于下列范围内的原创内容，不能为整个项目任选一种许可证。第三方内容沿用其原有声明和条款，详见[第三方说明](THIRD_PARTY_NOTICES.zh.md)。

## GPL-2.0-only（仅 GNU 通用公共许可证第 2 版）

- `ffi/` 和 `include/` 下的核心代码、接口和组件配置
- `native/sil6250.c` 和 `physical/check.c`
- `tests/` 及其子目录内的 C 和 Rust 测试代码

## MIT

- `scripts/` 下的原创工具和配置
- `packaging/` 下的脚本与 RPM spec 文件
- `physical/Makefile`、`physical/report.py` 和 `physical/test_report.py`
- `native/overlay.py`
- `tests/` 及其子目录中的 `.sh` 脚本

未另行标明的原创文档、仓库级配置和校验清单默认采用 MIT。其他未列明的原创程序代码默认采用 GPL-2.0-only。文件中的明确许可声明优先。构建脚本和 spec 文件的许可不改变构建产物中各组件的许可。

完整文本见 [GPL-2.0-only](LICENSES/GPL-2.0-only.txt) 和 [MIT](LICENSES/MIT.txt)。[LGPL-2.1-or-later](LICENSES/LGPL-2.1-or-later.txt) 随第三方组件说明提供。
