# 第三方组件与来源

[English](THIRD_PARTY_NOTICES.md) | **简体中文**

第三方内容保留各自的版权、许可和免责声明。仓库根目录的组件许可仅适用于本项目原创部分。

## SIL6250 内核模块与 Rust 核心库

[AlexDaichendt/sil6250-linux](https://github.com/AlexDaichendt/sil6250-linux/tree/c09cb5ae18070090f7d8fa6692164fe8dab5021d) 的固定提交为 `c09cb5ae18070090f7d8fa6692164fe8dab5021d`。内核模块署名 Alexander Daichendt。

`vendor/sil6250/` 原样收录了该提交的以下文件。项目另生成 `vendor/sil6250/SHA256SUMS`，列出收录文件及其校验值。

- `kernel/` 中的模块源码、接口头文件、Makefile、DKMS 配置和 udev 规则。
- `sil6250/Cargo.toml` 和 `sil6250/src/` 下的 Rust 核心库。
- 上游根目录的 `LICENSE`。

上游内核源码、头文件和 Rust 源文件使用 `SPDX-License-Identifier: GPL-2.0`，上游根目录的 `LICENSE` 则是 GNU LGPL 2.1 文本。两者不一致。本项目保留原始文件和声明，没有替上游选择或变更许可证。对外再分发前请向上游核实适用范围。

## libfprint 和 Fedora 构建输入

构建使用 [libfprint v1.94.100](https://gitlab.freedesktop.org/libfprint/libfprint/-/tree/v1.94.100)。源码压缩包取自 [Fedora 44 源码 RPM](https://kojipkgs.fedoraproject.org/packages/libfprint/1.94.100/1.fc44/src/libfprint-1.94.100-1.fc44.src.rpm)。构建时在独立副本的 Meson 配置中加入本项目的 SIL6250 驱动。测试 RPM 包含由此生成的私有库。

Fedora 的 libfprint spec 标注 `LGPL-2.1-or-later AND NIST-PD`。主要库代码按 LGPL 2.1 或后续版本授权，`libfprint/nbis/` 中的 NIST 代码附有公有领域声明与免责声明。具体以 libfprint 的 `COPYING` 和各文件声明为准。

## 其他依赖

Rust 依赖的来源与版本见 `ffi/Cargo.lock`。Fedora 开发包包括 libfprint、libgusb、libusb1 和 json-glib，版本与校验值见 `scripts/prepare.sh` 和 `scripts/SHA256SUMS`。各依赖沿用上游发布的许可，分发构建产物时应一并核对实际包含的依赖和相应声明。
