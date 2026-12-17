# `scripts/`：仓库级脚本

这里的脚本用于构建、测试、性能测量和维护 Aria 框架。要运行或开发完整示例应用 **AriaTools**，请使用它自己的仓库和构建说明。

## 脚本速查

| 脚本 | 平台 | 用途 |
| --- | --- | --- |
| [`build.py`](./build.py) | 全平台，Python 3 | 配置、构建和测试原生、Qt、Web、iOS 与 Android 目标。Windows 可选 `--toolchain msvc\|mingw`，`--dry-run` 只打印计划。 |
| [`dependencies.py`](./dependencies.py) | 全平台，Python 3 | 调用固定版本 ForgeDeps 的兼容入口，提供 `resolve` 和 `update` 子命令。先按 `requirements-build.txt` 安装依赖。 |
| [`bench.py`](./bench.py) | 全平台，Python 3 | 校准 `profile`、绝对预算检查 `check`、场景命令 `scenarios`、配对比较 `compare`、三阶段验证 `validate` 和发布验证 `verify-release`。 |
| [`docs.py`](./docs.py) | 全平台，Python 3 | 提供 Doxygen 输入过滤 `filter`、HTML 预处理与检查 `prepare`/`check`、接口校验 `api-check`、双语首页及四篇指南的示例验证 `examples <installed-sdk-prefix>`，并可用 `doxygen` 安装固定版本的生成器。 |
| [`tidy-gate.sh`](./tidy-gate.sh) | macOS/Linux | 与 `clang-tidy-baseline.txt` 比较，仅在新增问题时报告失败。 |
| [`pick-ios-simulator.py`](./pick-ios-simulator.py) | macOS | 为模拟器测试选择可用的 iPhone 机型与 iOS 运行时组合。 |
| [`run-android-tests.py`](./run-android-tests.py) | 全平台，Python 3、adb | 在 Android 模拟器或真机上部署并运行原生测试。 |

## 构建目录

生成的产物都位于 `build/` 下，各配置的 CMake 缓存彼此隔离：

```text
build/
├── ide/                    VSCode CMake Tools 工作区
├── flavors/
│   ├── release/            默认发布构建
│   ├── debug/              调试构建
│   ├── asan/               AddressSanitizer + UBSan
│   ├── tsan/               ThreadSanitizer
│   ├── tsan-gate/          发布前线程检查
│   ├── bench/              基准测试构建
│   └── msvc/               Visual Studio 构建
├── unified/                build.py 默认目录，按构建计划隔离
├── platforms/
│   └── android/            Android NDK 交叉编译
└── dist/
    ├── tree/               安装后的 SDK 目录结构
    └── archives/           发布归档
```

需要从零验证时可选用新的构建子目录。`CMakeLists.txt` 会拒绝直接把 `build/` 根目录用作配置目录。

## 构建与测试

```bash
python3 scripts/build.py --test                                # release + ctest
python3 scripts/build.py --config Debug                        # debug
python3 scripts/build.py --config Debug --cmake-arg=-DARIA_ENABLE_ASAN=ON --cmake-arg=-DARIA_ENABLE_UBSAN=ON --test
python3 scripts/build.py --config Debug --cmake-arg=-DARIA_ENABLE_TSAN=ON --test
python3 scripts/build.py --platform android --ndk <path>       # Android NDK
python3 scripts/build.py --toolchain msvc --test               # Windows MSVC
python3 scripts/build.py --toolchain mingw --test              # Windows MSYS2 UCRT64
```

用 `--dry-run` 查看完整命令计划，不写入磁盘。

常用环境变量：

- `CC` / `CXX`：在 macOS、Linux 或 MSYS2 上指定编译器。
- `QT_DIR`：为适配器构建指定与编译器匹配的 Qt 6 安装路径。
- `ARIA_NO_QT6=1`：关闭 Qt 6 适配器，已有的构建缓存同样生效。
- `ARIA_NO_APPKIT=1`：在 macOS 上关闭 AppKit 适配器探测。

## 维护检查

检查基准测试预算和文档中的接口引用：

```bash
python3 scripts/bench.py check
python3 scripts/docs.py api-check
```

## AriaTools

AriaTools 是完整的示例应用。它与框架分开构建，界面及产品依赖的变化不会改变框架的构建目录。环境准备、编译、运行与调试步骤请查阅 AriaTools 首页。
