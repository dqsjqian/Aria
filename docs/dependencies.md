# 依赖版本与可复现构建

Aria 只维护一份 [`dependencies.json`](../dependencies.json)。每项依赖的来源只声明一次，`version` 表示可选的版本要求，`resolved` 记录自动生成的解析结果。省略版本、留空或写 `"latest"` 表示首次解析或主动更新时选择最新稳定版。日常构建复用已有结果。将这个文件提交到仓库，持续集成才能复现同一组依赖。

[更新与回退操作指南](dependency-updates.zh.md)介绍了常用命令。长期固定的版本应写进声明，`--version` 只覆盖本次调用。仅更新部分依赖时，用 `--only` 逐项选中要覆盖的依赖。提交前检查锁定结果的差异并重测下游。下载内容不符合预期时，不要修改校验和来接受它。保留不相关的修改，恢复上一次可用的锁定结果，再重建匹配的产物。能离线解析锁文件，不代表能离线完成构建。

## 命令行与版本选择

ForgeDeps 负责解析依赖、核验源码和保存共享产物。独立发版的 ForgeRecipes 提供构建配方。请在构建所用的 Python 3.14+ 环境中安装指定版本：

```bash
python -m pip install -r requirements-build.txt
python -m forgedeps init /path/to/shared-dependencies
```

首次构建和命中已验证缓存时，CMake 都会调用该包；离线构建仍需安装 Python 和 ForgeDeps。仅构建核心并关闭测试和 HTTP 时不会加载它们。`scripts/build.py` 会把自身使用的解释器传给 CMake。直接调用 CMake 时，可用 `-DFORGEDEPS_PYTHON_EXECUTABLE=/path/to/python` 指定解释器。可选的 `FORGEDEPS_CMAKE_DIR` 指向包内的 CMake 目录，通常由 `python -m forgedeps cmake-dir` 自动定位。也可用已登录的 `gh` 命令行客户端访问 GitHub API。

```bash
python3 scripts/dependencies.py update --file dependencies.json
python3 scripts/dependencies.py update --file dependencies.json --only mira
python3 scripts/dependencies.py update --file dependencies.json --version json=3.12.0 --version openssl=4.0.3
python3 scripts/dependencies.py resolve --file dependencies.json --offline
```

本次调用指定的版本优先于声明中的版本。若声明固定了版本，下次不带覆盖参数解析时会恢复该版本。若声明采用默认或最新稳定版策略，普通解析会保留上次命令行选定的版本，直到再次显式指定或更新。`--only` 限制写入范围；与版本覆盖同时使用时，必须选中每个被覆盖的依赖。

选中项作为一个整体进行原子更新。结果中记录完整的 GitHub 提交哈希和下载文件的 SHA256。`request_hash` 绑定来源字段与版本选择策略，任一发生变化都会使旧结果失效。这个哈希用于一致性检查，并非上游签名。请勿手改 `resolved`。复用缓存前，下载文件和解压后的源码会分别接受校验。更新成功后仍要验证兼容性。

## 在 CMake 中接入源码

```cmake
set(ARIA_DEPENDENCIES_FILE "${CMAKE_SOURCE_DIR}/dependencies.json" CACHE FILEPATH "")
include("${ARIA_DIR}/cmake/ariaDependencies.cmake")
aria_resolve_dependency(NAME json VERSION json_version URL json_url SHA256 json_sha)

include("${ARIA_DIR}/cmake/ariaFetchPinned.cmake")
aria_fetch_pinned_archive(NAME json)
# ARIA_PINNED_JSON_SOURCE_DIR names the verified source directory.
```

`NAME` 不区分大小写。`FILE` 为单次查询指定另一份完整的依赖文件。可用 `REVISION` 和 `TAG` 指定接收结果的变量名。父工程必须声明所选 Aria 功能涉及的全部依赖。对无关依赖，拉取函数仍保留显式传入 VERSION/URL/SHA256 的接口。包装函数只处理 Aria 的策略；解析、下载、解压、加锁和缓存校验都由 ForgeDeps 负责。缓存布局属于其内部实现，旧的 Aria 专用缓存可能需要联网重新填充一次。

ForgeRecipes 在已注册的共享工作区中构建 JSON、doctest 和 OpenSSL。各项目从经过校验的安装前缀导入它们。实际编译器、SDK、架构、配置和 ABI 选项相同时，不同项目复用同一份产物。输入改变后，会等正在使用的读者退出，再替换固定位置上的产物。各工程的构建目录不会再编译一份第三方库。可用 `FORGEDEPS_HOME` 显式选择另一个已初始化的工作区。

`scripts/build.py` 先准备所有依赖环境，再在配置、构建和测试期间为整张依赖图持有读租约，防止并发替换。`forgedeps-environment.json` 记录选用的各代产物。直接调用 CMake 也会准备并验证同一环境；如果构建或安装另起进程，可按下例在租约保护下执行：

```bash
python -m forgedeps run --environment build/flavors/custom/forgedeps-environment.json -- cmake --build build/flavors/custom
```

使用多配置生成器时，将 `ARIA_DEPENDENCIES_CONFIGURATION` 设为即将构建的配置。跨平台构建脚本会自动传入此值。Mira 可以使用选定发行版的源码，也可以通过 `ARIA_PIN_MIRA_SOURCE_DIR` 指定本地源码。父工程通过依赖环境提供完整 Mira SDK 时，Aria 改为导入该 SDK。共享版 Aria SDK 的配方必须在取得构建租约前就在依赖图中声明 HTTP 所需的依赖。父工程已提供的完整目标和显式指定的包前缀仍优先。

如果上游最新发行版仍有可复现的问题，影响必需的行为，请遵循[共同维护策略](https://github.com/dqsjqian/ForgeDeps/blob/main/docs/DEPENDENCY-MAINTENANCE.md)：维护改动范围明确的分支，保留上游历史与许可证，补充回归测试，发布经过测试且不可变的版本，并持续跟踪上游。

可以用 `ARIA_DEP_JSON_VERSION`、`ARIA_DEP_DOCTEST_VERSION`、`ARIA_DEP_MIRA_VERSION`、`ARIA_DEP_OPENSSL_VERSION` 指定源码库版本。例如：

```bash
cmake -S . -B build/flavors/custom -DARIA_BUILD_HTTP=ON -DARIA_DEP_JSON_VERSION=3.12.0
```

覆盖版本和缺失的解析结果会写入构建目录下被版本控制忽略的 `dependencies.json`，不改变源文件。这份生效文件绑定源文件的完整指纹；更新原始要求或结果会使旧选择失效。要恢复项目策略和结果，清空缓存中的版本选项，例如 `-DARIA_DEP_JSON_VERSION=`。需要团队共享的版本应通过更新命令写入，不要手改构建缓存。

<a id="packages"></a>

## 使用产物包

从 3.5.1 起，[Release](https://github.com/dqsjqian/Aria/releases) 附带预编译产物包和索引 `packages.json`。下游在 `dependencies.json` 的 `aria` 和 `mira` 条目各加一行，再重新解析：

```json
"packages": "packages.json"
```

```sh
python -m forgedeps resolve --file dependencies.json --update --only aria --only mira
```

锁文件记录索引的 SHA256，索引再记录每个包的 SHA256。配置时 CMake 逐个说明依赖来自产物包还是源码。每个包都含 `core`、`async`、`runtime`、`binding`、`i18n`、`app` 和下列适配器：

| 包 | 适配器 | 最低系统或工具链 |
| --- | --- | --- |
| `macos-arm64-appleclang21` | Qt 6、AppKit、HTTP（TLS） | macOS 13.0，Qt 6.12.1 |
| `ios-arm64`、`iossimulator-arm64` | UIKit | iOS 15.0 |
| `android24-arm64` | JNI | Android API 24，NDK r30 |
| `linux-x64-gcc16` | Qt 6、HTTP（TLS） | glibc 2.41，Qt 6.8.2 |
| `windows-x64-msvc<版本>` | Qt 6、HTTP（TLS） | 同一 `_MSC_VER`，Qt 6.12.1 |
| `windows-x64-mingw-ucrt-gcc16` | Qt 6、HTTP（TLS） | MSYS2 UCRT64，Qt 6.12.1 |

Mira 和 OpenSSL 取自 [Mira 的产物包](https://github.com/dqsjqian/Mira/blob/main/docs/dependencies.md#packages)。只发布 Release 静态库；需要共享库，或使用其他编译器、C++ 标准时，自动改用源码。`FORGEDEPS_PACKAGES=off` 始终编译源码，`require` 则在没有可用包时报错。完整规则见 [ForgeDeps 文档](https://github.com/dqsjqian/ForgeDeps/blob/main/docs/PACKAGES.md)。

## 离线构建与本地源码

`resolve --offline` 要求文件中已有相符的元数据。CMake 的 `-DARIA_DEPENDENCIES_OFFLINE=ON` 还要求源码下载已缓存。共享工作区中必须已有选定的源码与产物。`FORGEDEPS_CACHE_DIR` 仍用于选择 Mira 源码接入和通用拉取函数使用的旧式源码缓存，不会改变共享产物的安装位置。

`-DARIA_PIN_JSON_SOURCE_DIR=/path/to/json` 可直接提供源码目录；Mira、doctest 和 OpenSSL 也有对应选项。共享存储会为第三方覆盖源码制作快照并计算内容哈希，不会改写已验证的下载缓存。兼容性由调用方负责。以源码方式接入 Mira 时会直接使用指定目录。父工程已经提供的依赖目标也优先于源码版本要求。

## 已安装的 Qt SDK

更新命令不负责安装 Qt。`aria_find_qt6` 在 CMake 可见的位置内按版本目录自然降序查找，并保留显式指定的 `Qt6_DIR`、`CMAKE_PREFIX_PATH` 和工具链的优先级。`-DARIA_DEP_QT_VERSION=6.10.0` 要求本机已安装这一精确版本，找不到就报错，不会自动改用其他版本。查找结束后会恢复父工程的包排序设置。
