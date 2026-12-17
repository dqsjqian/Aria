# 参与 Aria 的维护

## 3.5 维护策略

自 2026 年 12 月 16 日起，Aria 3.5 系列进入维护期。**业务是内核，交互是入口。** 维护工作优先解决正确性、安全、兼容性、打包、文档和经测量确认的性能问题。当前没有排期中的功能扩张计划。各版本的变化见[版本记录](CHANGELOG.md)。

- 命令行和批处理只用 `aria::core` 就可以运行。框架不强制引入窗口、事件循环、数据库、网络栈或 AI 服务。
- 生命周期由应用按需选用。`Feature`、`FeatureScope` 和 `FeatureProvider` 沿用 3.x 旧类型的身份和头文件入口，已编译库保持 ABI 2。停用功能不会释放贯穿对象生命周期的订阅。
- 平台控件归适配器所有。浏览器宿主通过 [Mira](https://github.com/dqsjqian/Mira) 提供 HTTP/SSE。客户端网络请求、持久化和部署由应用负责。[AriaTutorial](https://github.com/dqsjqian/AriaTutorial) 提供完整教学工程，[AriaTools](https://github.com/dqsjqian/AriaTools) 展示跨端集成。
- 本系列不另建 SwiftUI 框架、全局运行时、第二套生命周期体系或逐次出现的行身份层，不扩展二进制接口范围，也不默认记录每次写入的来源。列表仍按稳定句柄表示行，删除代表项时遵守 PD-3。重新讨论上述决定时，请给出可复现的限制和兼容性分析。

## 如何提交修复

1. 先提供最小复现和预期结果，注明受影响的[生命周期](docs/reference/lifecycle.md)、[错误](docs/reference/error-model.md)、[集合](docs/reference/list-diff-contract.md)或[诊断](docs/reference/diagnostics.md)契约。设计和依赖变更先开议题，说明备选方案、迁移成本、回滚方法和测试计划。破坏性变更须单独评估主版本，不能混入维护补丁。
2. 在 `modules/*/tests/` 增加回归用例。用例名或注释引用相应编号，例如 `L-N`、`E-N`、`D-N`、`S-N` 或 `SE-N`。先验证旧实现确实失败，再验证修复后通过。
3. 一个变更请求只解决一个问题，同步修改相应指南或契约。保留原有应用数据、头文件路径和接口身份。性能相关改动用[可复现的实测](docs/reference/performance.md)说明；如需调整 `benchmark/thresholds.json`，必须解释依据。用户试用与开发效率的目标不是实测结论。
4. 给出编译器、环境、测试命令和结果，区分本机、模拟器、真机与交叉编译。至少在一种受支持的工具链上跑通 `ctest --output-on-failure`。发布前还应覆盖全新构建、增量构建、离线复用、独立工程消费 SDK、无界面命令、可选组件、相关平台适配器、跨库 ABI、内存与线程检测、文档和下游回归。

## 构建与测试

使用 CMake 3.21 或更高版本及支持 C++23 的工具链，例如 GCC 14+、Clang 19+、AppleClang 21+ 或 MSVC v143 及以上。Qt 适配器需要 Qt 6.4+。准备 Python 3.14+，按[构建与依赖指南](docs/dependencies.md)安装锁定的工具。导出的 CMake 目标会向消费方传递 C++23 要求。

```bash
python scripts/build.py --test
python scripts/build.py --platform qt --test
python scripts/build.py --config Debug --build-dir build/flavors/asan --cmake-arg=-DARIA_ENABLE_ASAN=ON --cmake-arg=-DARIA_ENABLE_UBSAN=ON --test
python scripts/build.py --config Debug --build-dir build/flavors/tsan --cmake-arg=-DARIA_ENABLE_TSAN=ON --test
```

`build/` 只容纳各个构建目录，不可直接作为配置目标。普通功能开关可在同一构建目录中修改；工具链、架构、检测器或 ABI 选项变化时换目录。修改响应式核心前，先在独立的检测构建中运行压力测试：

```bash
cmake --build build/flavors/asan -j --target aria_fuzz
ARIA_FUZZ_ITERS=200000 ./build/flavors/asan/bin/aria_fuzz
```

| CMake 开关 | 默认值 | 用途 |
|---|---|---|
| `ARIA_BUILD_TESTS` | `ON` | 单元测试、模糊测试及 CTest |
| `ARIA_BUILD_BENCHMARK` | `ON` | 编译基准程序 |
| `ARIA_BUILD_SHARED` | `ON` | 构建共享库，跨动态库验收依赖此项 |
| `ARIA_BUILD_QT6`、`ARIA_BUILD_HTTP` | `OFF` | 分别启用 Qt 和 HTTP/REST/SSE 适配器 |
| `ARIA_ENABLE_ASAN`、`ARIA_ENABLE_UBSAN`、`ARIA_ENABLE_TSAN` | `OFF` | 地址、未定义行为和线程检测 |

上表是直接配置 CMake 的默认值。统一脚本会按平台和参数选择功能，可先用 `--dry-run` 查看实际计划。

## 代码与分层约束

- 使用 `.clang-format`、`.clang-tidy` 和[公开 API 规范](docs/reference/api-style.md)。把警告当错误处理；只有确认是误报时才能局部抑制，并写明原因。
- `core` 和 `abi` 不依赖外部运行库。`async` 建立在 `core` 之上，`binding` 通过 `FeatureScope` 和导航使用异步取消能力。`BindingEngine` 不直接依赖 `AsyncCommand`；用 `bind_view_lifetime` 等回调连接二者。
- 核心、运行时和绑定层不新增外部运行依赖。适配器依赖须锁定来源、版本与校验值，使用 `cmake/ariaFetchPinned.cmake` 和统一依赖工具。
- 提交贡献即同意依据本项目的 [MIT 许可证](LICENSE)授权。
