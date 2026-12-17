# 第三方组件与许可声明

Aria 自有代码采用 [MIT 许可证](LICENSE)。第三方组件仍适用各自的许可条款，根目录的许可证不替代它们。

下表对应 [dependencies.json](dependencies.json) 中的 `resolved` 记录。下载文件经过校验，缓存不纳入版本控制。若显式指定源码、目标、SDK 或版本，实际选择可能不同。分发前请核对构建所用的组件，详见[依赖管理与回退](docs/dependencies.md)。

| 组件 | 当前选择 | 许可证 | 用途 |
|---|---|---|---|
| [Mira](https://github.com/dqsjqian/Mira) | 1.5.0 | MIT | 为可选 HTTP 适配器提供传输和按需启用的 TLS。该集成不启用 WebSocket、HTTP/2 或 HTTP/3。 |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | HTTP 适配器的 JSON 实现，二进制文件可能包含编译后的模板代码。 |
| [OpenSSL](https://github.com/openssl/openssl) | 4.1.0 | Apache-2.0 | 为 HTTP 提供 TLS，随包构建时生成静态库。 |
| [doctest](https://github.com/doctest/doctest) | 2.5.3 | MIT；内嵌部分适用 Boost-1.0 | 只用于测试，不属于安装后的 Aria 库。 |
| [Qt Core、Gui 和 Widgets](https://doc.qt.io/qt-6/licensing.html) | 构建时选择的 Qt 6 SDK | LGPL-3.0-only；另有上游规定的 GPL 或商业许可 | 可选 Qt 适配器。插件和内嵌第三方组件另有声明。 |

## 源码归属

- **Mira**：Copyright (c) 2026 dqsjqian。见所选源码中的 [LICENSE](https://github.com/dqsjqian/Mira/blob/v1.5.0/LICENSE)。
- **nlohmann/json**：Copyright (c) 2013–2025 Niels Lohmann。见 [LICENSE.MIT](https://github.com/nlohmann/json/blob/55f93686c01528224f448c19128836e7df245f72/LICENSE.MIT)。使用 MIT 许可的内嵌代码还包括 Evan Nemerson（2016–2021）的 `include/nlohmann/thirdparty/hedley/hedley.hpp`、Florian Loitsch（2009）的 `include/nlohmann/detail/conversions/to_chars.hpp`，以及 Björn Hoehrmann（2008–2009）和 The Abseil Authors（2018）的作品。安装时会将所选 JSON 头文件中的 SPDX 归属声明提取到 `json-ATTRIBUTIONS.txt`。
- **OpenSSL**：见 [LICENSE.txt](https://github.com/openssl/openssl/blob/2f4e3a5fec05394068cfa7379890ab552483a8a6/LICENSE.txt)。所选归档没有单独的 `NOTICE` 文件。分发修改版时，保留适用的上游声明并标注变更。随附的 Text::Template 1.56 仅为构建工具，采用 GPL-1.0-or-later 或 Artistic-1.0，不会链接进 Aria。
- **doctest**：Copyright (c) 2016–2023 Viktor Kirilov。所选头文件还标明 Catch/lest 部分适用 [Boost Software License 1.0](https://www.boost.org/LICENSE_1_0.txt)。重新分发测试源码时须保留声明。当前构建使用经过校验、内容未经修改的下载文件。

## 分发源码和二进制文件

本仓库不包含已下载的依赖源码缓存或 Qt SDK。提供下载链接不能代替分发源码或编译产物时必须附带的许可证副本。

SDK 和应用的分发者须提供实际包含的组件所需的许可证和归属声明，包括静态链接进其他库的代码。安装或打包时，构建系统会把 Aria 文档、实际选择的 Mira、JSON、OpenSSL 许可证和可用的 `NOTICE*` 文件复制到 `share/licenses/aria`，具体路径受 `CMAKE_INSTALL_DATADIR` 影响。

父工程提供的依赖如果没有可用的源码许可文件，应在安装或打包前设置 `ARIA_JSON_LICENSE_FILE`、`ARIA_OPENSSL_LICENSE_FILE` 及适用的 `ARIA_<NAME>_NOTICE_FILES`。普通构建不受影响。自动收集文件并不意味着所有二进制分发，尤其是 Qt 部署，都已满足许可义务。

使用 LGPLv3 许可的 Qt 时，随包提供必要声明和 LGPLv3、GPLv3 两份许可正文。静态链接可按 LGPLv3 第 4(d)(0) 条提供相应库源码和可供重新链接的应用材料；也可按第 4(d)(1) 条采用符合要求的可替换共享库机制。分发 Qt 二进制文件时，须按适用方式提供对应源码、修改内容及构建材料，特定情况下还须提供安装信息。本仓库不提供完整 Qt 源码或重新链接包。请查阅所用 SDK 对应的 [LGPLv3](https://doc.qt.io/qt-6/lgpl.html)、[GPLv3 第 6 条](https://doc.qt.io/qt-6/gpl.html)及 [Qt 第三方组件清单](https://doc.qt.io/qt-6/third-party-libraries.html)。Qt 不适用 Aria 的 MIT 许可。

重新分发编译器、运行时 DLL 或系统 SDK 文件时，须遵循它们各自的条款。GCC 运行时例外和 Microsoft 可再分发条款并非对这些文件的通用 MIT 授权。

## 历史依赖

当前构建不再使用 cpp-httplib 或 CPM.cmake。曾包含这些组件的旧版本仍适用原许可证及声明。
