# 版本记录

所有对 **aria** 的重要更改均记录在此。

> Aria 是一个开源项目（MIT 许可证）。我们遵循语义化版本控制：`MAJOR` 版本在引入破坏性变更时递增，`MINOR` 版本在添加向后兼容的功能时递增。2026-08 的 `1.0.0` → `1.1.0` 更新标志着项目的首次公开发布；2026-09 的 `1.2.0` 包含文档和 CI 阶段的工作，无 API 变更；`1.2.1` 是一个维护补丁（依赖更新 + CI 修复，无 API 变更）；`2.0.0` 在 ABI 2 上重构了生命周期和集合契约。优先级和待办事项详见 [维护策略](docs/ROADMAP.md)。

---

## 3.5.1 — 2026-12-30

公共 API 与编译后的 ABI（2）不变。

- 发布预编译产物包：macOS、iOS 真机、iOS 模拟器、Android、Linux、Windows（MSVC 与 MinGW UCRT64）。下游在依赖锁中写入 `"packages": "packages.json"` 即可使用，见[使用产物包](docs/dependencies.md#packages)。
- HTTP 适配器改用 Mira 1.7.0 与 OpenSSL 4.1.1（含多项安全修复）。
- CI 只构建 Release；内存、线程检测、模糊测试和 clang-tidy 改用保留断言的 RelWithDebInfo。Windows 上的 Qt 升到 6.12.1。

## 3.5.0 — 2026-12-16

3.5 系列进入维护期。继续支持 C++23、ABI 2 和现有 3.x 头文件，应用无需迁移。

- 在已安装的 CMake 包中暴露 `aria_INSTALLED_COMPONENTS`，无需加载未请求的适配器。检查运行时/头文件版本和 CLI 输入。
- 两种返回类型的异步命令都提供 `cancel_all_in_flight()`，可取消已启动的调用，之后仍能提交新调用（L-37）。
- 在命令、资源和验证器边界处保留依赖图循环及其原始异常，而不是报告通用的异步失败（E-23）。
- 在调试构建中创建和移除响应式观察者时检查是否在所属线程上操作（L-11）。信号断开保持线程安全。
- 将内存适配器的诊断 ID 匹配到其视图类型（`fake`，L-39.1）。
- 用已安装的 SDK 编译指南示例，并在同一套 macOS 工具链上比对五个共享库与 v3.4.2 的导出符号。
- 在 Linux 上单独运行 sanitizer 模糊测试，与 macOS 的线程检查分开进行。

- 关闭 WebAssembly 适配器提案。已发布的适配器均予保留。Web 宿主继续使用原生 HTTP/SSE 适配器和浏览器客户端。

- 添加 `aria::binding::Feature`、`FeatureScope` 和 `aria::app::FeatureProvider` 作为首选拼写方式。现有头文件和 3.x 类型标识符仍保持有效。非图形程序可直接使用 `aria::core`，无需使用这些可选类或视图适配器。

- Qt6 文本绑定：当模型回显一个已在行或文档编辑器中可见的编辑时，保留光标和原生撤销历史。

## 3.4.2 — 2026-12-15

- 使用 Mira 1.5.0 对于 HTTP 适配器。编译后的 Aria ABI 保持为 2。
- 修复异步验证期间部分子节点生命周期转换和临时有效通知的问题，并明确订阅的生命周期。
- 恢复移动后的独立投影，忽略空列表输入，优化单次前向位移，并在持续发布下处理到期定时器。
- 允许在 `when_any` 的两种变体中使用可移动构造、不可赋值的结果。

## 3.4.1 — 2026-11-30

- 更新 HTTP 适配器的依赖锁定版本为 Mira 1.4.0 和 OpenSSL 4.1.0，并使用 ForgeRecipes 0.1.11 进行依赖构建。公共 API 和编译后的 ABI（2）保持不变。

## 3.4.0 — 2026-11-25

- HTTP 适配器现在基于Mira 1.3.0版本进行构建。编译后的Aria ABI版本仍为2；请使用新SDK重新构建基于头文件的消费者。
- 列表移除谓词和协调键可以读取同一个列表；从选择器发起的结构性编辑在能够使其索引失效之前会被拒绝。
- 大型响应式读取集使用一个标识符索引。长无环级联可以稳定下来，而不会削弱失控反馈的保护机制。
- `Channel::send_checked` 区分接受与关闭而无需更改 `send`。可取消的竞态在胜者之后跳过尚未启动的工厂。
- HTTP 静态挂载接受卷根目录和通过 `StaticFileOptions::max_bytes`（默认 16 MiB）绑定的缓冲文件；原始构造函数和配置布局保持不变。

2026年11月审查的早期修复：

- `when_all` 不再在所有子节点同步完成时从 `await_suspend` 中恢复其调用者。以前遍历就绪子节点的循环会在每次迭代中增加栈空间，导致栈溢出（约 20k 次迭代）。
- `AsyncCommand`: 一个调用在动作返回报告 Cancelled 后被取消或取代，且未写入 `last_result` 或 `last_error`。一个较慢的 `LatestOnly` 搜索在较新的搜索之后完成，不再覆盖较新的结果。
- `schedule_on` 会观察包含的 `CoroutineScope` 的取消状态。在作用域中等待的任务继承其取消令牌；当作用域被取消时，仍排队的作业会在取消线程上立即恢复并抛出 `OperationCancelled`。在 UI 线程销毁 ViewModel 不再会阻塞 5 秒的 join 超时，然后继续进入已销毁的对象。新增重载 `schedule_on(executor, token)`；`CancellationToken::none()` 在取消后仍保持清理作业存活。
- 当协程被其执行器（已关闭或销毁）丢弃时，它会以 `OperationCancelled` 重新恢复协程，而非泄露帧并阻塞作用域连接。
- New `CancellationCallback` (std::stop_callback semantics) 在销毁时撤回其注册。Timeouts, retries, child scopes 和 `co_await token` 使用它，因此对长期存在的令牌进行有限等待不再累积回调（以及它们保留的结果），直到取消；并且一个在 `co_await token` 上停放并被销毁的协程之后永远不会被恢复。现在，抛出的取消回调将通过 callback-failure sink 报告，而不是被静默丢弃。
- `CoroutineScope(const CancellationToken&)`: 父 token 以引用方式获取（源兼容）。
- `Computed::on_changed`、`bind` 和 `observe` 在调用回调时不会跟踪：回调内部的读取操作不再成为重新运行回调的依赖。
- 一个抛出异常的节点不再使 MaybeDirty 中其余的刷新轮次挂起；刷新完成并重新抛出第一个失败，后续的失败则传递给回调失败接收器。
- `embedded_project_configure` 会转发父项目的 `CMAKE_BUILD_TYPE` 和 `CMAKE_OSX_ARCHITECTURES`，因此在 macOS 上执行 `scripts/build.py --platform web --test` 时，会使用父项目的 OpenSSL 艺术制品，而非在构建租约内尝试替换它（且普通的 CTest 不再重新构建 OpenSSL）。

后续修复来自同一审查：

- **行为变更：** 一个观察到已取消作用域的 `schedule_on` 跳转现在会在跳转目标执行器线程上抛出 `OperationCancelled`，而不是在工作线程或取消线程上。此前，从工作线程发出的跳转在取消后会在工作线程上抛出：`AsyncCommand::co_execute` 让 `OperationCancelled` 逃逸（它被文档说明永远不会抛出），并且命令的账本在图线程上写入了 `is_executing`（触发调试断言）。一个从其他线程取消的 UI 跳转仍会保持排队，并由 `CoroutineScope::cancel_and_join()` 在 UI 线程上恢复；一个在自身执行器线程上取消的跳转仍会立即恢复。
- 新 `try_schedule_on(executor[, token])`：相同跳转，返回 `false` 而非抛出。`AsyncCommand` 使用它将作用域取消报告为 Cancelled 结果。
- 队列恢复操作被执行器复制后现在共享其单个恢复：无论哪个副本先运行都会恢复协程，且只有当所有副本被销毁且未运行时，该恢复才被丢弃。此前复制会夺取恢复权，因此运行原始操作无效，副本销毁时会将协程作为取消状态恢复。
- `schedule_on` 到 `InlineExecutor` 会继续在原位置执行，而不是恢复嵌套在 `post()` 中的协程。
- 从作用域中撤回取消回调的操作复杂度为 O(log n)（之前是线性扫描），因此多个线程对同一作用域的并发操作不再导致二次方退化。
- **行为变更：** 响应式图的绝对刷新上限为 4,096 轮（原为 65,536），因此失控的级联会快速失败而非阻塞 UI 线程。非进度守护机制保持不变。
- **行为变更：** 超过 `StaticFileOptions::max_bytes` 的静态资源现在返回 500（服务器端限制），而非 413（描述请求体的错误）。
- `MainThreadExecutor` 的析构函数和 `clear()` 会将排队的 hops 标记为取消（它们的 unwinding 运行随后进行），并且撤回一个 `CancellationCallback` 不应在其回调持有的锁下发生。

在 `CoroutineScope` 内，`co_await schedule_on(...)` 可以抛出 `OperationCancelled`，并且一个丢弃队列跳转的执行器会在恢复协程时将其标记为取消而非泄漏。依赖于跳转永不抛出或丢弃工作永不运行的代码必须处理这些情况。

## 3.3.0 — 2026-11-16

- 可选的 `aria::i18n` 模块支持显式 locale 上下文、精确目录查找、可配置回退、XML 资源、事务性重载和响应式文本绑定。Locale 实例不共享全局翻译后端。
- 新增可选的 `aria::app` 模块，包含模块排序、缓存与新鲜 ViewModel 工厂、可撤销扩展点、插槽、类型化路由目标以及事务性启动/关闭。业务接口和平台视图保留在应用中；新模块无需 UI、JSON 或网络功能。
- 在安装的 SDK 中独立导出两个组件，包括重定位包消费测试。在桌面、Sanitizer 和 Android CI 配置中对它们进行测试。
- 保持现有的核心 ABI 版本，并将运行时发布版本与 CMake 项目版本同步。

## 3.2.6 — 2026-10-27

- 安装的包配置现在将 Windows 系统库（`ws2_32 gdi32 advapi32 crypt32 user32`）附加到 `OpenSSL::Crypto` 目标上。OpenSSL 自带的 CMake 配置省略了这些库，而其静态归档文件引用了 `select`、`send` 和 Winsock API，导致消费者可执行文件在 MinGW 和 MSVC 上因未定义的 `__imp_` 引用而链接失败。

## 3.2.5 — 2026-10-27

- 当消费者父作用域中已导入 Qt 组件时，从 Aria 的嵌套配置作用域报告其包/组件成功。这使得包可重复使用，无需重复执行 `find_package(Qt6)`，同时确保 CMake 不会标记 Aria 的 Qt 组件为不可用。

## 3.2.4 — 2026-10-27

- `aria_find_qt6` 实际上重用了导入的 Qt6。守卫通过 `foreach(... IN LISTS ARGN)` 收集其组件列表，但宏并未按预期展开：列表返回为空，每次调用都会重新搜索，而 Qt 6.10 的 `Qt6EntryPointPrivateConfig` 在第二次 `add_library` 调用 `EntryPointMinGW32` 时中止——正是该守卫添加以避免的失败。使用 `IN ITEMS` 迭代 `${ARGN}` 可解决问题；两种路径在本地均已验证。

## 3.2.3 — 2026-10-27

- `aria_find_qt6` 重用了已导入的 Qt6 组件。Qt 的 `Qt6EntryPointPrivateConfig` 无条件地创建其导入目标，因此在一个配置过程中如果再次调用 `find_package(Qt6)`，会出现错误 "add_library 无法创建已存在的导入目标 EntryPointMinGW32" —— 每个查找 Qt 的消费者（所有情况）在 MSYS2 UCRT64 上新 Qt 版本到达时都会遇到此问题。

## 3.2.2 — 2026-10-27

- 每个模块宏对应一个静态链接开关。静态构建定义了 `ARIA_ABI_STATIC`，而 `aria_runtime` 仍使用 `ARIA_RUNTIME_BUILD` 编译，因此 `IDispatcher` 从一个 DLL 导出，其基础 `IDelayedScheduler` 并未导出：MSVC 14.51 报告 C4275 错误，`/WX` 会将其变为错误。`aria_abi` 现在发布 `ARIA_STATIC_LINKAGE`，它会清空所有模块宏。这是每个通过 ForgeDeps 使用 `ARIA_BUILD_SHARED=OFF` 构建 Aria 的消费者在 Windows 上遇到的问题。
- 文档中所使用的工具链版本遵循 CI 配置：GCC 16+，Clang 23+，Xcode 27+，Visual Studio 2026，NDK r30+。

## 3.2.1 — 2026-10-26

- 使用 ForgeDeps 0.4.4 进行依赖解析，验证源码和共享制品环境。ForgeRecipes 0.1.4 提供 JSON、doctest 和 OpenSSL 配方；Aria 导入它们的包而非重新构建供应商代码。两者均通过发布标签固定，Python 3.14 是支持的最低版本。
- 在整个可移植配置/构建/测试会话中，通过读取器租约持有完整的依赖图，保留父包和显式源覆盖。将 OpenSSL 平台配方移出此仓库。
- 传递所选 Python 解释器通过构建和 CI 入口点，并验证离线重用、缓存篡改和独立安装的消费者。
- 安装可重用的 `aria/binding/testing/fake_adapter.hpp` 辅助头文件，以便下游测试可以使用 SDK 而无需访问 Aria 测试源代码。
- 选择 Mira 1.2.0 而保留 ABI 版本 2。
- 保持由 Mira 事件循环计数的 parked SSE 等待者，直至唤醒或关闭，防止在 SSE 协程仍挂起时关闭完成。

- 校准配对回归门（协议 v3.1）：十二个批次均值统计量承载决策；批次P99统计量保持完全测量，使用固定样本证据并记录为观测值。
- 将脚本接口合并为每个域一个入口：`build.py`（单个构建入口）、`bench.py`（校准配置、绝对预算检查、场景冒烟测试、配对比较、三阶段验证和基准验证）和 `docs.py`（Doxygen 输入过滤器、HTML 准备/检查、文档 API 检查和固定 Doxygen 安装程序）。移除了各平台构建包装器、项目骨架、同步和过滤辅助工具、依赖更新包装器以及拆分的基准/文档脚本；sqlite/quickjs 提供者模块被合并至 `dependencies.py`。24 个脚本减少至 7 个。

## 3.2.0 — 2026-10-09

- 选择已发布的 Mira 1.1.1 HTTP 依赖项并保留 ABI 版本 2。
- 在保持 CMake 包搜索顺序的同时，一致地处理等效依赖前缀路径，并拒绝真正不同的缓存标识。

- 将校准的历史绝对预算与同运行者发布的回归结果分开。保留每个原始数值上限和增长工作负载；不兼容的配置文件明确不可用，且重复运行无法通过最佳N次选择隐藏失败。
- 添加一个版本化的固定窗口集合/异步基准测试，包含1,024个批次，相同版本的发布/候选框架以及固定成本分层计划：64对配对块用于固定窗口工作负载，512个用于所有传统指标。使用独立的A-A和实际20%延迟控制来验证测量结果，然后通过联合中位数比区间门控所有十二种场景。保留无法判定的结果非零，并保留原始样本、最坏情况诊断和来源信息；将P99描述为批次均值的百分位数，而非单个操作的百分位数。
- 需在 macOS/AppleClang、Linux/GCC 14 和 Windows/VS2026 MSVC 上分别进行独立完整的性能合格性验证。保留 macOS TSan/fuzz 和每个先前不可用的测量结果；一个平台不能替代另一个。
- 将固定窗口场景分别部署在独立进程中，以确保List、Filtered、Sorted和Async的测量不被无关场景分隔。保留所有工作负载、R64/P512样本、24项统计指标以及10%限制；在测量候选场景前，需先进行新鲜的A-A和真实延迟控制。
- 明确处理 Handle Windows `.exe` 身份和项目 DLL 的来源，保留 Release 布局并报告实际的 MSVC `/O2` 标志。将原生 MSVC 功能/ASan/SDK CI 任务迁移到 VS2026 并使用 v145 工具集。

- 保持夜间定期任务在计划或手动运行重叠时处于活动状态，以防止并发取消导致其固定样本被截断。

- 在完整的活顺序扫描中内联具体实现的SortedList比较器；保持已删除比较器的兼容性并共享一个目标实例。有序源尾插入在非抛出布局提交前预先分配，而不是镜像插入到第二个工作副本中。
- 可直接从调用所拥有的参数元组调用异步操作，移除普通操作的转发协程分配。保持引用参数和取消令牌的生命周期跨挂起。
- 在调用之间保留一个共享的 AsyncCommand 操作目标。保持可变回调状态，避免在运行开始时调用用户复制构造函数，同时保持挂起操作和借用参数生命周期的完整性。
- 通过原子等待/通知机制等待 worker-pool 空闲状态，避免在最后一个任务之后额外获取队列互斥锁。保留并发生产者、多个空闲等待者、嵌套任务、异常恢复和加入前的清理。
- 使用 C++ 原子发布纪元与 wait/notify 实现工作线程可用性；保持队列序列化和空闲线程加入，同时避免工作线程条件变量唤醒/重锁握手。添加重复唤醒、并发生产者和空闲关闭回归问题。
- 避免在主线程分发中为每次调用分配向量，重复所属线程的比较交换操作和所属线程到自身的唤醒。保留批量顺序、异常路由、外来线程唤醒和阻塞等待。
- 添加一个便携式 Python 配置/构建/测试条目，包含只读命令计划、显式交叉目标和隔离的平台/工具链/配置缓存。

- 保留每次基准测试运行的原始输出和故障前的诊断信息，以便夜间构建产物能够解释均值/P50/P95/P99之间的差异。添加离线回归测试以验证输出保留、阈值故障和二进制退出码，而不改变性能阈值或框架语义。
- 跳过非响应式列表元素类型的订阅安装记录，并在不牺牲稳定性、待写入或异常安全检查的前提下，简化 SortedList 的实时相邻顺序验证。
- 添加一个可选的夜间基线修订版，用于交替相同运行器的收集测量值。保留所有原始运行记录，并保持上限门禁 intact。

## 3.1.1 — 2026-09-30

- 保持独立的 HTTPS 回归测试与严格的 GCC 警告兼容，同时保留证书、主机名和关闭功能的覆盖率。

## 3.1.0 — 2026-09-30

- 将 HTTP/TLS 后端适配至 Mira 1.0.0，包括循环绑定的 TLS 流构造。在此集成中保持 WebSocket、HTTP/2 和 HTTP/3 禁用。
- 要求使用 CMake 3.21，并在静态 SDK 依赖发现中保留实际的 Mira 版本。消费者必须针对所选 Mira SDK 重新构建；其源兼容性策略不保证稳定的二进制 ABI。
- 保留 Mira 的第三方库存及其 MIT 许可证在 SDK 包中。
- 使用独立的证书和主机名验证执行 HTTPS 测试，并覆盖已建立和待处理 TLS 连接的关闭操作。

## 3.0.2 — 2026-09-30

- 在安装的 SDK 和发布存档中包含框架和选定 HTTP 依赖项的许可证文本和归属信息。验证缺失的分发材料是否与实际选定的源代码和提供的目标一致。
- 更新第三方通知并记录 Qt/运行时分发义务。依赖许可证仍与框架的 MIT 许可证分开。

## 3.0.1 — 2026-09-30

- 未指定的依赖项将解析为最新稳定版本一次，然后在单个 `dependencies.json` 中重用嵌入的版本/提交/SHA256 结果。显式版本优先；`scripts/update_dependencies.py` 会原子地刷新所有或选定的条目。CMake 覆盖使用隔离的构建目录锁，安装的 Qt 发现支持精确版本请求。使用框架测试验证选定的 OpenSSL 4.0.3 和 doctest 2.5.3。
- 强化派生列表的重入安全性与投影失败恢复，突变部分失败后使反应依赖项失效，并拒绝返回悬空引用的可调用包装器。排序视图保留额外的 O(n) 工作布局以确保安全比较/提交。
- 修复了空 Task 等待、Channel 异常路径、取消回调、执行器关闭/线程所有权、虚拟时钟溢出和 AsyncResource 观察者重入问题。`when_all` 现在接受使用 monostate 插槽的 void 子节点。
- 保留初始绑定期间的更新，保护被销毁的表单字段，拒绝 ViewModel 所有权循环和生命周期递归，并在销毁回调运行前关闭原生适配器注册。
- 修复 HTTP SSE 挂起/准入死锁和 worker-result 发布竞态。要求状态/点击/命令 POST 请求使用 JSON Content-Type，并允许静态 SDK 资源如 `/aria_client.js` 位于 API 前缀旁边。
- 将 C++23 推广至已安装的消费者，隔离可选适配器导出，修复静态 HTTP/TLS SDK 依赖项，且在共享配置锁下验证缓存依赖项字节。添加离线缓存和重定位 SDK 测试，以及静态 TLS CI 任务；更新过时的集成说明。通过路径解析框架拥有的 CMake 辅助工具，防止父项目通过同名过时辅助工具遮蔽依赖项验证。
- 当消费一个捆绑的 TLS SDK 时，拒绝已有的 foreign OpenSSL 目标，并在配置时提供组件诊断，而非后续的 ABI/链接失败。仅核心和可选 HTTP 发现仍可用。

## 3.0.0 — 2026-09-25

Aria 3.0 将框架迁移到 C++23，并在 [Mira](https://github.com/dqsjqian/Mira) 上重建了 HTTP 适配器，Aria 的配套 coroutine 原生网络库。外部依赖现在使用哈希固定下载，而非嵌入文件或子模块。迁移说明：[3.x 迁移说明](docs/migration-guide.md#from-2x-to-3x)。破坏性变更：C++23 基线，`HttpAdapter` 传输替换，`native_server()` 移除。

### 3.0 基础设施

- **C++23 是每个模块和消费者的最低标准。** GCC 14+ / Clang 19+ / AppleClang 21+ / MSVC v143。`CMAKE_CXX_STANDARD` 的默认值和配置时检查均从 20 调整为 23。GCC 13 在仅移动的 coroutine 消费者上会 ICE，clang-18 的 `__cpp_concepts` 会隐藏 `std::expected` 从 libstdc++；这些都是编译器缺陷，不是库的问题 —— CI 矩阵已迁移到 gcc-14 / clang-19 以证明最低要求。

### 3.0 HTTP 适配器（aria::http）

- **cpp-httplib 已被 Mira 取代。** 适配器现在运行一个事件循环线程（通过 Mira 使用 kqueue / epoll / IOCP），每个连接作为协程处理，并维护一个工作线程池用于同步路由逻辑和用户回调。线协议（REST + SSE，协议版本 2）保持不变；浏览器和 Web SDK 无需更新。
- **`native_server()` 已移除。** 它是一个已文档化的逃生口，用于泄露 cpp-httplib 的实现。自定义路由映射到 `register_command()`。
- **SSE 不再为每个客户端占用一个工作线程。** 流式响应在循环中挂起一个协程，因此 `max_sse_clients` 是唯一的准入限制（旧的 `worker_threads - 1` 限制已取消；`max_sse_clients = 0` 现在默认为 64）。
- **TLS 支持映射到 Mira 的 TLS 模块** (OpenSSL 3+/4.0)：服务器证书、可选的强制客户端验证（`tls_ca_file`），以及最低协议版本控制。TLS 1.0/1.1 仍不可用。
- **静态挂载** (`HttpAdapterConfig::static_root`) 现在由适配器本身提供：默认 `index.html`，基于扩展名的 Content-Type，以及拒绝路径遍历。不支持范围请求和目录列表。
- 绑定地址必须为数字形式（如 "127.0.0.1"，"0.0.0.0"）；"localhost" 映射到 IPv4 的回环地址。独占绑定语义通过 Mira 的 `ListenOptions::exclusive` 传递（Windows 使用 `SO_EXCLUSIVEADDRUSE`）。

### 3.0 依赖模型

- **不包含第三方源代码、不使用git子模块、不使用CPM。** 每个外部依赖项仅下载一次，通过`cmake/ariaFetchPinned.cmake`调用点中固定的SHA256校验，并缓存至`build/_deps`目录，适用于不同构建风味：Mira 0.1.0（发布资源），nlohmann/json 3.12.0（`json.tar.xz`），doctest 2.5.3（单头文件），OpenSSL 4.0.2（发布资源，TLS构建）。
- 离线覆盖：`-DARIA_PIN_<NAME>_SOURCE_DIR` 直接使用本地树；`-DFORGEDEPS_CACHE_DIR` 重新定位缓存目录。
- `third_party/`目录和OpenSSL子模块已被移除。

---

## 2.0.0 — 2026-09-14

Aria 2.0 在库之间共享响应式图、诊断信息和调度器 ABI；修复了回调销毁、协程取消和绑定所有权问题；并通过可重入的派生视图使集合事件拥有且可重放。迁移说明：[2.x 迁移说明](docs/migration-guide.md#from-12x-to-2x)。破坏性变更：ABI 2，拥有 ListChange 负载，仅移动订阅所有权，显式 Web SDK 状态字段和 HTTP 协议 2 整数值。

### 2.0 基础设施和 API 变更

- `ARIA_ABI_VERSION` 是 2；重新构建所有消费者和适配器。共享构建现在将 `aria_abi` 作为共享基础，与运行时和绑定一同包含。仅核心目标会解析其完整的依赖图、诊断存储和延迟调度器基础，而无需链接运行时服务。反应图在动态库之间共享，而非通过头文件本地静态存储进行复制。
- `ListChange<T>::item` 拥有一个 `shared_ptr<T>`；Reset 持有一个非空的拥有快照。批处理索引描述了增量接收器镜像，而生产者可能已经持有最终的批处理状态。消费者必须使用事件负载，而不是重新读取源索引。嵌套的编辑遵循当前的批处理；新订阅者跳过之前已提交的排队事件。
- 信号取消会跳过尚未开始的回调，包括当前扇出中后续的回调。已经执行的回调可能会完成。在断开/清除过程中捕获的销毁操作发生在注册表锁之外。
- `main_dispatcher()` 返回一个拥有 `shared_ptr<IDispatcher>` 的快照。`SimpleDispatcher::pump/run_one` 需要创建线程。极端延迟会导致饱和，回调可以安全地销毁其分发器。
- `Subscription::detach()` 已移除；请使用 `release()`。断开回调支持直接使用独占捕获。Bag 明确按插入逆序断开连接，并允许递归清除。`inplace_function` 在构造时要求目标可复制构造。
- 容器重新注册同时替换值和生命周期模式。工厂在解析之间保留可变状态，并在注册表锁之外执行；并发调用的工厂会自行同步其状态。

### 新增

- 稳定ID QComboBox选择，支持变化选项和可选选择；枚举控件的整数转换绑定。
- 实现实现跨库依赖跟踪和仅核心链接的验收测试，以及现有的类型擦除 IProperty 测试。
- 显式选择 C++23 构建版本，同时保留 C++20 作为基线。
- Android原生测试CI和模拟器运行器，更广泛的Windows适配器和安装SDK消费测试，以及可重复的API参考发布。

### 修复

- 响应式待处理工作和跟踪读取在回调和批量刷新期间容忍节点销毁。初始属性绑定容忍源销毁；计算缓存构造失败不会留下悬空边，且缓存赋值失败会保留之前的依赖集。
- 响应式图跟踪、诊断注册和备用节点ID在动态库之间共享。抛出跟踪回调会在不中断传播的情况下报告。
- 集合事件拥有其负载，并通过链式过滤/排序/映射/去重/分组/分页视图正确重放。重复的项句柄保留其多重性，包括批量排序键更改。范围操作和未更改顺序的协调避免重复的向量移位。源移动保留 SortedList 中等效键的源顺序。
- 协程作用域会加入挂起的子节点，定时器/超时路径保留其完成状态，命令销毁会取消所有正在进行的调用令牌。执行器队列清理会释放锁外的捕获；极端延迟会导致饱和而非溢出。
- 分离任务通过编译器管理的帧销毁完成，避免了 MSVC AddressSanitizer 检测到的最终等待者使用后释放问题。分离一个已完成的任务会在不恢复最终挂起点的情况下释放其帧。
- GCC 13 集合通知辅助函数使用一个命名的默认可调用对象；Windows 构建避免了宽度相关的哈希转换和一组事件不必要的移动。
- 具有状态的可调用对象和转换器对象在调用之间保留其身份。空函数指针表示一致；可调用对象构造失败时，包装器处于脱钩状态。
- Qt、AppKit 和 UIKit 的视图销毁会失效队列中的回调和列表通知。JNI 调用显式管理线程附加、引用、UTF-8/UTF-16 转换和待处理的 Java 异常。
- HTTP状态/点击通知保留准入顺序，绑定排队工作并支持从回调中销毁。已安装的HTTP目标提供匹配的依赖头文件、定义和可选的链接依赖。
- 构建脚本选择与编译器匹配的 Qt 库，并显式重置可选的 Qt/sanitizer 缓存状态。编辑器任务使用 Bash 3.2；验证脚本拒绝不完整的基准输出和分析器失败。
- 已安装的 Linux 共享库通过相对于起源的运行时路径解析同处的 Aria 依赖项，包括消费者直接链接条目中因 `--as-needed` 而被省略的依赖项。
- 绑定引擎根据其调度策略将工作线程中的标量、转换后的文本和命令输入进行 marshal 操作。排队的回调拥有其事件数据，并在视图销毁、引擎清除或引擎销毁时被取消；同步设置器的回显仍被抑制。
- Channel 为选定的接收者保留每个已发送的值，防止竞争消费者导致误判 EOF。容量为零的 Channel 支持按到达顺序进行 rendezvous，关闭时保留已接受的值并释放停放的发送者和接收者。
- HTTP 替换已绑定视图不再在注册表锁下销毁。旧的销毁操作无法擦除替换视图的状态或订阅。
- HTTP 将 `worker_threads` 应用于固定线程池，并原子性限制 SSE 客户端，使普通 REST 请求保留执行能力。
- SSE 连接按顺序接收初始值、可见性、启用状态（包括点击视图），以及随后的状态更新。
- HTTP 验证请求的结构、已注册的视图、匹配的字段类型以及确切的数值范围后再进行修改。无效的请求返回 JSON 错误。
- HTTP 心跳等待是可中断的。启动/停止操作是串行化的，启动会等待监听就绪，而停止会将报告的端口重置为零。
- 浏览器 SDK 将可见性/启用通道与视图 ID 分离，防止与点号命名发生冲突。订阅释放是幂等的，每个注册独立，并移除空回调桶。
- 浏览器 SDK 反射断开连接，报告成功重连，错误/关闭时处理待处理的连接尝试，忽略过期的连接回调，并拒绝不成功的 HTTP 响应。

### 兼容性

- HTTP protocol 2 保持 64 位整数精度。JS 安全整数范围内的值仍作为 JSON 数字和 SDK `number` 值；更大的值在传输过程中使用十进制字符串和 SDK `bigint` 值。设置器接受 `bigint` 和十进制字符串，但拒绝不安全的 `number` 输入。服务器仍接受原生范围内的精确 legacy 整数 JSON 标记。SDK 接受安全的 protocol 1 数字事件，并拒绝那些精度已经丢失的不安全数字事件。处理大整数的消费者在渲染或序列化为 JSON 时必须考虑 BigInt。
- 显式设置的 HTTP 工作线程数必须至少为两个；零表示自动调整，但最小值仍为两个。自动调整后，有效的 Server-Sent Events（SSE）容量不能超过 `worker_threads - 1`。将 SSE 客户端限制设为零仅移除额外配置的上限，不会释放保留的 REST 工作线程。

### 文档与验证

- 项目描述明确声明支持 C++23，并保留 C++20 作为默认和最低支持版本；语言模式支持与基础升级是分开的。
- 修正了 HTTP 指南，使用实际路由、请求字段、适配器所有权以及随附的 `AriaClient` ESM SDK，并包含一个编译示例。
- 入门示例使用真实的 Qt 视图包装器、当前验证错误以及一个所属的异步完成路径。包示例请求 Aria 2.0；指南中的完整程序在 C++20 和 C++23 模式下均被编译和测试。
- 新增了框架拥有的 HTTP/SSE 和 Node SDK 的回归测试，确定性的 Channel 交错，绑定分发器/生命周期覆盖，以及一个实际的 QComboBox 文本双向绑定测试。HTTP 和 SDK 测试已在 Linux Release/sanitizer 和 macOS Release CI 配置中启用。
- 路线图已简化，修正了枚举转换指南，并记录了实现的选项/选择支持、C++23评估以及实际操作复杂度。Pages工作流在部署前构建并检查生成的API参考；首次公开部署仍作为发布门禁。

## 1.2.1 — 已发布基线

Aria 是一个现代 C++20 MVVM 框架 —— 跨平台、分层、以协程为核心。以下描述已发布的 1.2.1 基线版本。

### 2026-09-03 — 发布 1.2.1

没有API或ABI变更（`ARIA_ABI_VERSION` 保持为1）。维护补丁：所有捆绑依赖项已更新至最新版本，修复了四个CI/基础设施缺陷。

- doctest 2.5.0 → 2.5.3. 被包含的头文件现在包含一个小补丁（`#if _MSC_VER >= 1945` 周围的 C4865 抑制）：C4865 是 VS 2026 / MSVC 19.45 中的警告，而较旧的 MSVC 2022 工具集在未知警告编号上会触发 C4619 —— 在 `/WX` 下为致命错误。`/wd4619` 无法抑制该警告，因为该警告是在 `__pragma` 评估期间发出的，在命令行过滤器应用之前。
- CMake 构建树保护机制不再对通过 `add_subdirectory()` 引入 Aria 的消费者触发；它仅保护独立的顶层 Aria 构建（AriaRead 的 `<root>/build` 以前会触发此机制）。
- 夜间模糊任务自2026-09-01起每晚均失败：`ASAN_OPTIONS=detect_leaks=1` 在 macOS 上的 ASan 不支持，并且结合 `abort_on_error=1` 会导致模糊器在启动时中止。LeakSanitizer 在 Apple Silicon 运行器上不存在；该选项在 Linux 上默认在支持时开启，因此被忽略。
- `actions/checkout` v4 → v7 和 `actions/upload-artifact` v4 → v7，清除 Node 20 的弃用警告。

## 1.2.0

### 2026-09-01 — 发布 1.2.0

本次发布无API变更，仅进行文档如实说明，并新增两个实际起作用的门控机制：README不再声称与其他框架相关，clang-tidy基线被强制执行，且一组异步测试不再在Linux上泄露废弃的协程帧。

### 2026-09-01 — test: 断言 when_all 的并发性通过观察它

`when_all: real parallelism` 在本次发布中被重写三次，且在 CI 上失败了三次，而 `when_all` 本身是正确的。第三次失败确定了问题：`parallel=216ms` 对比 `sequential baseline=220ms`，在同一台运行器上几分钟后测量。

三个真正重叠的50毫秒睡眠无法达到216毫秒。这个数字几乎全部是固定开销——在一个经过净化的3核运行环境中，线程池调度和仪器化占据了50毫秒的睡眠时间，而经过的时间中不再包含任何重叠信息。第一个版本的固定上限和第二个版本的基准不匹配都是真实的错误，但第三个版本在方法上是正确的，仍然失败了，因为没有任何系数能够挽救一个信号完全丢失的测量结果。

因此，测试不再测量持续时间。`ConcurrencyProbe` 计数同时执行的任务体数量，并保持一个最高水位标记：重叠的子节点将其推至 3，串行的子节点则保持为 1。这是被测试的属性，且与机器运行速度、负载或 instrumentation 无关。

验证通过：在 ASan 下通过；在 12 核上运行 24 个 spinning 进程的六次连续运行中通过——这是破坏所有三个定时版本的条件；将 `when_all` 恢复为顺序 await 会使其失败（`peak concurrency=1`），因此并非空话。

`sleep_then` 和 `run_parallel_sum` 在时间比较移除后变得不可达，因此被删除而非作为装饰保留。这也将此文件的 `avoid-reference-coroutine-parameters` 计数从 8 降至 4，低于已提交的 clang-tidy 基线。

### 2026-09-01 — test: 在 with_timeout::Fail 中释放被放弃的内部帧

在 `async_tests` 中，使用 GCC 14 / Clang 20 在 ASan+LSan 下进行完整 Linux 构建时，发现约 1.1 KB 的内存泄漏，涉及 10-11 次分配，该问题自初始提交以来一直存在。此处使用 macOS `leaks` 工具复现（LeakSanitizer 在 macOS 上完全无法运行，因此 CI 从未发现此问题）：11 次泄漏 / 2080 字节，根本原因是 `drive_inner_for_fail_` 协程帧上的 `ROOT CYCLE`。

报告中的诊断 —— 认为 `timeout.hpp` 需要清理逻辑或 `final_suspend` 钩子 —— 是错误的，一行探针就说明了原因：将 `vt.advance_by(500ms)` 添加到失败用例中，泄漏数从 6 降至 0，而无需修改框架。`Task::start_detached` 在 `final_suspend` 处释放帧，而 `final_suspend` 仅在 coroutine 被恢复时才可到达。两个测试将内部挂起在 500ms 虚拟延迟上，将时钟推进到 100ms 以使定时器获胜，然后让执行器终止 —— 因此被放弃的帧从未被恢复，从未到达 `final_suspend`，并在退出时仍被分配。生产调度器持续运行，因此总能到达。

修复了测试中的缺陷，其中缺陷为：`no-token factory + deadline` 和 `parent-cancel beats deadline` 现在会在执行器超出作用域之前，将时钟推进到内部延迟之后。每个案例均已验证（6 → 0 和 5 → 0），全测试套件通过：135/135 个测试通过，402 个断言，0 个内存泄漏 / 0 字节。

值得注意的是：ASan+UBSan 的组合仅存在于 macOS 任务中，因为在 macOS 上 LeakSanitizer 不可用，而 Ubuntu 任务则不运行任何 sanitizers。因此，Linux 上的内存泄漏检测在 CI 中仍存在空白——本次提交修复的是泄漏问题，而非检测盲区。

### 2026-09-01 — 文档：使两个入门示例自行解释

读者反馈：30秒示例难以理解。`engine` 出现得毫无征兆，没有任何说明其来源，示例也未明确指出哪些部分是 ViewModel，哪些是 View —— 这正是整个框架的核心区别。

ViewModel部分是一个没有UI头文件的结构体（并附注说明其在控制台测试中运行）。View部分则回答了单平台版本引发的问题——“我是否需要用C++编写五次UI？”——通过可折叠的五个适配器连接方式展示：Qt6（纯C++）、UIKit和AppKit（Objective-C++ `.mm`，UI仍为Storyboard/SwiftUI）、Android（UI在Kotlin/Compose，C++仅负责连接且Kotlin持有监听器所有权）、Web（浏览器中完全不使用C++——其在服务端运行并通过SSE推送）。每个部分都是十二行，包含相同的三个步骤，明确指出：ViewModel在所有五个平台上的字节完全一致。

虽然将一个代码片段拆分为五个部分，但原句中使原文值得一读的那行代码 `vm.people = 4` 以及标签自行变化的特性被去掉了。五个 wiring 块却没有回报。现在有一个关闭的区块，它只修改 ViewModel 而不执行其他操作，同时它也作为记录两个新来者否则会偶然发现的行为的地方：连续更改两个属性会触发两次推送并短暂显示中间值，`reactive::batch` 会将这些合并为一次推送，如果最终结果等于当前值则完全不通知。这些计数（2, 1, 0）是通过订阅计数器测量的，而不是从读取图代码中断言得出的——该探针第一次运行时报告为 0 而预期为 1，因为所选数字恰好等于屏幕上已有的值。

类名是经过 grep 验证的真实名称：`qt6::QtAdapter` / `QtView`，`uikit::UIKitAdapter` / `UIKitView`，`appkit::AppKitAdapter` / `AppKitView`，`jni::JniAdapter` / `JniView`，`http::HttpAdapter`。最初的草案发明了 `Qt6ViewAdapter`，而 Android 和 Web 片段的草案在 `Property<double>` 上调用了 `bind_text_oneway`，这无法编译——该重载仅接受 `std::string` 类型的源。两者在提交前都被发现，第二个通过编译 README 自己的代码被发现：ViewModel 加上 Qt6 的绑定被原封不动地提取到翻译单元中，并与真实头文件进行类型检查，过程干净。适配器指南也展示了 `BindingEngine engine(adapter)` 使用裸对象，但构造函数接受的是 `shared_ptr<IViewAdapter>`，因此 README 中全程使用 `make_shared`。

示例中的“Hello-world”片段同样存在简化版的问题：`auto sub =` 没有解释，且后续代码从未使用 `sub`，这看起来像是死代码。实际上相反——它正是保持订阅活动的唯一因素。现在它被文档化为一个 RAII 生命周期句柄，说明了如果丢弃它会发生什么，还包含一个显式的 `release()` 示例。该注释中提出的四个行为声明（初始同步立即触发；更新随后发生；`release()` 会静音；丢弃返回值则立即断开连接）均通过编译并运行示例片段进行验证，而非通过推理得出——这也是预期输出中缺失的 `"count = 0"` 行被发现的方式。

### 2026-09-01 — README: 删除框架对比表格

外部评审指出“如何比较”表格中有两个事实性错误；对其余内容进行审计后又发现了四个错误。表格声称 Qt 没有响应式引擎，只有“手动 `connect`”（Qt 6.0 提供了 `QProperty` / `QBindable`，具备自动依赖跟踪），声称 Qt 需要为每个平台重写 QML（QML 是跨平台的），声称 Qt 没有 Web 支持（Qt for WebAssembly 自 5.13 版本起已成为支持平台），并引用了一个名为 `QCoroutine` 的 Qt 类（该类不存在——Qt 完全不支持原生 `co_await`；实际解决方案是第三方库 QCoro）。

每个单元格都是可以修复的，但表格本身才是问题所在：40个断言涉及四个不断演进的框架，每个断言都能在几秒钟内被反驳，它们对读者决定Aria是否合适并没有决定性作用。那里的错误声明所消耗的信任，比一个bug更多——一个bug是技艺上的失误，而对别人项目的错误声明则是态度上的失误。

替换为一个“where Aria fits”部分，说明 Aria 唯一做的事情，然后列出其 **costs**（C++20 floor, 没有控件，模板层需要重新编译，适配器由你负责，年轻生态），并加上一个明确的“不适用”段落，指向 Flutter 和 Qt Quick，适用于那些希望 UI 能跟上的用户。其他框架仅在它们是正确答案时被提及。

本次还完成了以下改动：

* `Tests 75+` 和 `Build` 标志是陈旧的手动维护数字 → 已替换为实时 CI 工作流徽标。
* 中文的 README 仍然克隆了 `dqsjqian/aria.git` 并执行了 `cd aria`；提交 d270d06 仅修复了英文版。
* `README.html` / `README.en.html` 以及 `scripts/open-readme.sh` 被删除。它们是 Markdown 文档的手动维护镜像，每次文档变更都需要进行两次修改，且两个副本均存在上述错误。GitHub 原生支持 Markdown 渲染。
* `scripts/README.md` 缺少 `tidy-gate.sh` 和 `pick-ios-simulator.py`；`docs/reference/api-style.md` S-41 携带了一个多余的内部注释。

### 2026-09-01 — clang-tidy gate 现在已强制执行

门在审计模式下运行：由于磁盘上没有基线文件，它打印了 2289 个发现并以 0 退出。`scripts/clang-tidy-baseline.txt` 现在从 CI 艺术制品中获取，因此门在新债务上失败。

发现两个危险情况正在关闭此对象时。

* CI 安装了 `brew install llvm`，即最新版本。它现已升级至 23.x，但在使用 23.1.0 运行相同代码树时，报告了 **59 个新条目** —— 如 `readability-trailing-comma`、`cppcoreguidelines-explicit-constructor` 等，这些规则在 22.x 中并不存在。这并非新增债务，而是新的规则集，会在无关提交上触发误报。LLVM 主版本现已固定为 `llvm@22`，与基线保持一致。
* 由于仍可能存在偏差（如故意提升或局部运行），基线记录生成它的版本，当主版本不同时，门会大声警告，而不是无解释地输出大量NEW条目。基线注释行在比较时会被跳过。

验证通过：自比较无问题；注入的NEW和GREW案例均被检测到；在本地23.1.0版本下，网关在版本警告下退出1；CI 22.1.8的发现与提交的基线对比无异常。

### 2026-08-31 — 验证错误模型的目标

`docs/reference/error-model.md` §7 是树中最后一个仍以 **"P0-ε target mapping (TODO)"** 为标题的章节。它命名了四个模糊器；`ls modules/core/fuzz/` 确认它们当时并不存在。现在这四个模糊器均已存在。

* **`fuzz_async_command_cancellation_no_error`** (E-20 条款 2) — 不变量是 *负面* 的，那种不会导致任何失败却逐渐腐烂的类型：当取消操作开始影响 `last_error` 时，UI 会在每次导航时增加一个虚假的红色横幅。条款 1 和 2 也组合成比单独任何一个更强的约束 —— 因为条款 1 在 `execute()` 入口时清除错误界面，一个被取消的调用必须让其保持 **干净**，而不是仍然显示之前的失败。一个只实现“取消时不写入”的实现可以通过简单的测试，却会失败这个测试。随机 `succeed / fail / timeout / cancel` 走向一个长期存在的命令，加上直接固定的 `fail -> cancel` 顺序。

* **`fuzz_error_property_equality_gate`** (E-11 / L-21) — 一个重试循环产生十个相同的失败必须只通知一次，而不是十次，即使每个失败都有一个全新的 `exception_ptr`。参考模型明确列出了 E-11 的字段列表 **而不** 调用 `operator==(Error, Error)`：使用库自身的运算符会使断言成为一个同义反复，因为修改运算符将同时修改模型。通过变异验证 — 比较 `inner` 内部 `operator==` 的情况现在被检测到，而在最初草案中则被静默接受。

* **`fuzz_validator_field_path`** (E-22 条款 1) — `field_path` 是 *validator* 的不变量，它有四个产生位置（`rule` / `warning` / 以及两个 `end_pending` 的重载）。调用者形状的重载是故意不对称的：框架会填充一个 **空** 的 `field_path`，但不能覆盖调用者已设置的值。一行“总是赋值”只会破坏其中一半，而这正是该模糊测试所捕捉的情况。

* **`fuzz_error_from_exception_table`** (E-13 / E-12) — 映射是一个有序的 `catch` 链，`expects_inner` 跟随每个分支调用的 *factory* 而非异常的丰富性：`Error::user_error` 没有 `inner` 参数，因此两个 `UserError` 分支会丢弃 `exception_ptr`，而 `catch (...)` 会转发它 —— 一个裸露的 `throw 42` 最终 **会** 带有一个 inner 指针。这种反直觉的行为使得“整理”它可能会静默地改变可观测行为。

每个模糊测试用例均通过故意破坏实现并确认实际失败来进行反向验证：交换 `out_of_range` 映射、覆盖调用者的 `field_path`、将取消状态泄露至错误接口，以及将 `inner` 添加至 `operator==` 中，现在都会导致失败。

`error-model.md` §7 现在为 **"Verification targets"**，文档说明了每个契约中不显而易见的部分（条款 1 + 2 的组合、等值模型中的同义反复陷阱、回填不对称性、工厂驱动的 `inner` 保留），以便下一位读者无需从断言中重新发现这些内容。



`docs/reference/diagnostics.md` §7 原标题为 **"P0-ε target mapping (TODO)"**，列出了四个验证目标，但其中 none 存在。trace-sink 机制 —— 安装/清除竞态、异常吞咽、作用域嵌套以及零开销快速路径 —— 均无模糊器和基准测试，而 `lifecycle.md` 中的七个 `L-N` 模糊器均存在。该缺口在 race-trace 工作完成后更为关键，因为仲裁事件从定时器线程和工作线程发布。

目前这四个都已存在并且在普通套件中运行：

* **`fuzz_trace_sink_install_race`** (D-21) — 发布线程与安装线程之间的竞态。每个接收器拥有一个堆守护锁，在销毁时翻转，因此在自身销毁后被调用的接收器会统计为失败，而不是仅被 ASan 检测到的读取已释放内存。该竞态要求在快照加载与调用之间发生交换，而单线程测试无法产生这种情况。

* **`fuzz_trace_sink_throw_swallow`** (D-22) — 在包括一种**不**继承自 `std::exception`（契约是 `catch (...)`）的类型在内的轮换计划中抛出异常，适用于所有四个发布重载方法，并验证槽位能够存活：逃脱的异常不应作为副作用而清空接收器。

* **`fuzz_trace_sink_scoped_nesting`** (D-23) — 随机深度的作用域栈，其中在栈中间注入一个裸的 `install_trace_sink`，在每次展开步骤时断言当前暴露的接收器。

* **`aria_bench_trace_sink`** (D-24) — 一种比较而非绝对数值：受控无接收器路径必须位于纯 `has_trace_sink()` 噪声范围内，而未受控路径必须明显高于它，否则 AD2 受控约定将毫无价值。在空闲 M 系列宿主上测量：受控路径 p99 为 7.9ns，快速路径 8.5ns，未受控路径 10.2ns，安装接收器 37.8ns — 快速路径比纯受控路径高出 0.6ns，这即是 D-24 声称的量化值。

`aria_fuzz` 现在包含 17 个案例 / 约 2.0M 断言。四个新的基准行已在 `benchmark/thresholds.json`（包括通用块和 `macos-arm64` 块）以及 `scripts/check-bench.sh` 中注册，该脚本自身的注释要求如此；`check-bench.sh` 报告所有 12/12 指标均在预算范围内。

编写 D-23 修正了一个错误的假设，而非发现框架的 bug：直观模型（“一个裸安装在它发生的位置以下每一层都可见”）仅在 `bare_at + 1 == depth - 1` 时成立。通过一个临时探针验证了实现；现在模糊器会按层级计算预期值，并在旁边记录推理过程。

在 `asan` 模式下运行扩展测试套件时，暴露出 `fuzz_async_command_dtor` 中一个**先前存在的未定义行为**，与新工作无关：命令使用 `static_cast<int>(rng.u32())` 覆盖了完整的 32 位范围，而动作体中的 `x * 2` 在大负数时溢出。UBSan 中止了整个模糊二进制文件的运行——因此 `asan` 模式从未获得过干净的模糊运行。该参数与该模糊器竞态（析构函数 vs `execute`）无关，因此现在被限制在范围内。

### 2026-08-31 — UIKit table-source 测试，以及路线图修正

`UIKitTableSource` 是四个列表/表格桥接器中唯一完全没有测试的，Qt6 有 `test_list_model.cpp`，AppKit 有 `test_appkit_table_source.mm`，JNI 现在有 `test_jni_list_source.cpp`，因此其行计算和派生列表支持完全依赖于代码审查。

* **`test_uikit_table_source.mm`**: 六个测试用例涵盖所有 `ListChange` 变体，`shared_ptr` 身份在移动后的保持，越界 `at()`，`FilteredList`，`MappedList<Source, Target>` 身份，以及销毁时从表格和源分离。作为独立二进制文件注册，与 `test_uikit_conformance` 分开，因此表格回归测试在 CI 中自行命名，而非隐藏在 "conformance" 中。

* **CI**: 现在 `uikit` 任务在一个已启动的设备上同时构建并运行两个模拟器目标。

在实际 iOS 模拟器中验证（6/6 个案例，43 个断言），并非仅编译；破坏 `apply_move_` 的插入索引导致其中三个失败。未更改任何框架代码——这是已发布行为的覆盖率。

此关闭的路线图项 *Derived collections → UI adapter wiring* 被发现**早已实现**：所有四个适配器均通过 `requires ::aria::ListSourceOf<L, T>` 接收其源，因此包括 `DistinctList` / `PagedList` / `GroupedList` 在内的所有派生列表均已无需手动同步层直接绑定。该条目描述的工作已不存在。现已在 `Landed` 中记录此情况，并且 `docs/ROADMAP.md` 的维护规则新增了“在处理条目前检查代码”的条款，因为过时的路线图声明可能导致重新实现已发布的 API。

### 2026-08-31 — JNI 列表数据源（RecyclerView）

Qt6、UIKit 和 AppKit 各自提供了列表/表格数据源；JNI 没有提供，因此文档中描述的 Android 解决方法是在 C++ 侧用 `"\n"` 连接列表项，然后在 Kotlin 侧拆分回来——这会丢失项身份、逐行差异检测和选择功能。

* **`JniListSource<T>`** (`aria/adapters/jni/JniListSource.hpp`) 接受任何 `aria::ListSourceOf<L, T>` —— 其他三个适配器所消费的相同概念 —— 并将 `ListChange<T>` 映射到 RecyclerView 的术语：`notifyItemInserted` / `notifyItemRemoved` / `notifyItemChanged` / `notifyItemMoved` / `notifyDataSetChanged`。行保持为 `std::shared_ptr<T>`，因此身份在转换过程中得以保留。

* **`JniRecyclerNotifier`** (`aria/adapters/jni/JniRecyclerNotifier.hpp`) 是 JNI 部分：它持有一个全局引用到托管的 `RecyclerView.Adapter`，在初始化时解析一次 `notifyItem*` 方法 ID（避免在每次通知时进行 JNI 反射查找），并暴露 `sink()`。`valid()` 在查找失败时报告错误，而不是静默丢弃更新。

两者分开是有意为之。RecyclerView.Adapter 位于托管侧，无法像 Qt / UIKit / AppKit 那样作为 widget 指针持有，因此通知目标是一个 `NotifySink` 可调用对象 —— 这也意味着 **`JniListSource` 没有 `<jni.h>` 依赖，其差异计算在普通的宿主测试套件中运行**。新的 `jni_list_source` ctest 目标（注册在 `modules/core/tests/` 下，而非 ANDROID-gated 的适配器测试中）涵盖了所有六种变更类型、衍生列表、身份保持、越界访问以及销毁时分离。此前整个 JNI 适配器从宿主构建中完全不可达，因此在该位置添加的列表桥接器将无法执行任何断言。

作用域与其他三个适配器一致：没有新的集合模型，没有 Compose 特定的 API，也没有线程 marshalling — Aria 没有 looper 抽象，因此一个在非主线程发出的生产者需要将 `sink()` 包裹在 `Handler` post 中。文档位于 `docs/guide/adapters/jni.md`，包括 `notifyItemMoved` 接收原始 `(from, to)` 对的契约，不进行 Qt 风格的 `+1` 调整（由测试固定 —— 这是经典的端口错误）。

### 2026-08-31 — 异步跟踪的竞态感知功能

`with_timeout`, `when_any` 和 `when_all` 已经内部仲裁了竞态，但未公开任何信息：只有 `AsyncCommand` 和 `AsyncResource` 达到了 `TraceSink`，因此“哪些参与者获胜，其他为何停止”对工具而言是不可见的，尽管这些工具已经能够看到每一个响应式刷新和绑定分发。

* **六个仲裁事件**，在 `docs/reference/diagnostics.md` 中指定为 **D-31.1**：`race_start` / `race_won` / `race_timeout` / `race_loser_cancel` / `race_parent_cancel` / `race_end`，归类于现有的 `TraceCategory::Async`。不新增类别，也不新增负载字段 —— `trace::Async` 的 `source` 命名组合器（`with_timeout` / `when_any` / `when_any_cancellable` / `when_all`），`generation` 携带每操作的编号（参与者数量、胜者索引或已通知的失败者）。

* **每场比赛中，只有 `race_won` / `race_timeout` / `race_parent_cancel` 中的一个发生** — 它们是同一个 CAS 的三个互斥结果，由已经取得的分支内部发布。一个输掉比赛且较晚完成的参与者不会发布任何内容，因此事件计数不会随参与者数量增加而增长。

* **`race_loser_cancel`** 是每个竞态产生一个事件，而非每个失败者，其中失败者的数量通过 `generation` 指示。一个 N 方竞态保持 O(1) 个事件。

* `race_timeout` 携带 `Error::timeout(...)`，`race_parent_cancel` 携带 `Error::cancellation(...)`，与 D-12 保持一致。

新内部头文件 `aria/async/detail/race_trace.hpp` 包含发布辅助函数和操作 / 源拼写，因此 `has_trace_sink()` 网关（AD2）仅存在一次而非每个仲裁点，拼写错误的操作将导致编译错误而非无匹配过滤器的事件。

无sink时零成本：每次发布都会通过与其余诊断协议相同的单加载和分支门控，如`test_async_diagnostics.cpp`中的无sink情况所验证。无公共API变更，仲裁本身的行为也无变化——129个现有的异步测试保持原样通过。

### 2026-08-31 — 确定性 `Container` 销毁

修复了一个真实的、与时间相关的缺陷，而非增加表面积：`runtime::Container` 将单例存储在 `unordered_map` 中并通过 `clear()` 释放，因此销毁顺序是 **未指定** 的。一个服务若持有另一个服务的引用，可能会观察到已销毁的依赖项，而是否发生则取决于哈希顺序——这种最难复现的 bug。

* **销毁现在按反向注册顺序**进行，`clear()` 和 `~Container()` 均适用。先注册提供者再注册消费者，容器不会将已销毁的依赖项传递给析构函数。单例和工厂共享同一顺序（此前为两个独立清除表），重新注册类型时会替换实例，但**保持其原始位置**——值改变，依赖顺序不变。

* **`~Container()`** 不再依赖默认成员清除。它运行与 `clear()` 相同的有序路径；此前即使未调用 `clear()`，析构函数也会继承 `unordered_map` 的顺序。

* **每个值在内部互斥锁释放后被销毁**，因此服务析构函数可以回调到容器（`resolve` / `has` / `register_*`）而不会发生自我死锁 —— 这是 A11 危险，下一层。尚未到达的条目仍可解析，因此消费者析构函数仍可以访问它之前注册的提供者。

无API变更：无新类型、无新方法、无签名变更。契约为**L-40**在`docs/reference/lifecycle.md`，`test_container.cpp`通过五个案例绑定， revert到前序顺序的四个案例失败，*死锁*了重入析构器的案例。

超出作用域，故意不实现：完整的依赖图顺序销毁，这需要在构造时记录解析图。参见 `docs/ROADMAP.md` → *已评估并拒绝*。

### 2026-08-21 — 可绑定的派生值，适配器拥有视图，适配器基类

首轮审阅2026-08字段审查分类（参见`docs/ROADMAP.md` → *Landed*）。均为新增内容；无现有API行为变更。

* **`Computed<T>` 可绑定。** 新概念在 `aria/concepts.hpp` 中引入 —— `ReadOnlyReactive`、`ReadOnlyReactiveOf<T>`、`ReadOnlyReactiveOptional` —— 描述 "可读 + 可观察"，`Property<T>` 和 `Computed<T>` 都满足这一特性。每个单向绑定器现在都接受它们：`bind_*_oneway`（文本 / 布尔 / 整数 / int64 / uint64 / 浮点 / 双精度），`bind_visible`，`bind_enabled`，`bind_text_projected`，`bind_optional_text`，`bind_text_converted_oneway`。派生的显示值不再需要一个镜像 `Property` 加上手动编写的 `on_changed`。

  所发布的 `Property<T>&` 重载版本被保留于新约束模板旁边，因此导出符号保持其 ABI，`Property` 参数仍会选择非模板重载。**双向绑定器仍仅限于 `Property`** —— 计算值没有写回路径，因此 `bind_text(computed, view)` 仍为编译错误，在 `test_binding_readonly_source.cpp` 中静态断言。

* **`BindingEngine::adopt(IView&, Subscription)`** 将任意订阅传递给视图的每个视图桶，视图销毁或引擎销毁时释放。这是对类型化的 `bind_*` 接口未涵盖情况的逃生口，并消除了“全局订阅向量永不释放”的变通方法。

* **适配器拥有句柄 → `IView` 映射。** `QtAdapter::view_for(QObject*)`、`AppKitAdapter::view_for(NSView*)` 和 `UIKitAdapter::view_for(UIView*)` 缓存每个原生句柄的一个包装器，因此重复调用共享一个单一的订阅桶。Qt 在 `QObject::destroyed` 时驱逐；基于 ARC 的适配器保留其句柄，并为提前丢弃控制的主机添加 `release_view(handle)`。所有三个适配器都在适配器互斥锁之外销毁缓存的视图，因为视图拆解会重新进入适配器自身的桥接清理。

* **`ViewAdapterBase`** (`aria/binding/view_adapter_base.hpp`) — 可选继承基类，将所有 25 个 `IViewAdapter` 操作默认到符合 L-39 但未受支持的路径（通过 `runtime::Logger` 在稳定 `<platform>_adapter` 分类下发出警告，然后返回安全默认值）。新适配器仅需重写 `platform_name()` 以及其工具包支持的操作。`report_unsupported` 是 `virtual` 的。`IViewAdapter` 本身保持不变。

* **`DispatcherExecutor` / `DispatcherScheduler`** (`aria/runtime/dispatcher_executor.hpp`) 桥接 `IDispatcher` 到 `IExecutor` / `IDelayedScheduler`。此前这些接口仅存在于 Qt 示例中，因此每个宿主都需要复制它们。

* **可诊断的执行器注入。** 三个 `AsyncCommand` 执行器错误现在命名的是补救措施，而不仅仅是违规行为，并且启动顺序约束是契约 **L-5b** 在 `docs/reference/lifecycle.md`：平台执行器和定时器必须在任何 `AsyncCommand` 所属的视图模型被构造之前安装。

* **Docs.** `docs/guide/binding.md` 的快速参考现在是完整的（此前遗漏了 `bind_*_oneway` 数值、`bind_text_converted*`、`bind_view_lifetime` 和 `adopt`，且从未提及 `Computed`）。食谱 8 从 `ViewAdapterBase` 开始，并说明一致性测试套件包含在公共头文件中。

* **一个旗舰应用替代两个演示套件。** 用户面对的集成场景现在仅存在于 [AriaTools](https://github.com/dqsjqian/AriaTools)。Aria 中的 `examples/` 目录已被移除，其契约值已迁移至模块测试和 `tests/acceptance/`：TodoMVC 派生集合工作流为核心测试，跨 DSO 的 `IProperty` 仍作为真实共享库的接口，UIKit 合规性作为独立的模拟器目标运行，而非嵌套在示例应用中。

* **UIKit 遵从性暴露出两个隐藏的集成缺陷。** CMake 目标现在显式链接 CoreGraphics，其双值回调正确读取 `UISlider` 和 `UIStepper` 发送者，而非无条件地将每个 `UIControl` 视为滑块。

* **JNI 管理事件入流。** `JniAdapter::notify_*` 完成 Java/Kotlin → C++ 半双向绑定。Android 监听器保留原生监听器所有权，并通过与 `BindingEngine` 相同的 `JniView` 包装器转发文本/布尔/数值/点击事件；未绑定的通道为安全无操作。桥接在发出前捕获共享所有权，因此视图销毁不会使正在进行的回调失效。

### 2026-06-09 — 支持子模块的构建 + HTTP 逃生出口

Aria 现在可以通过 `add_subdirectory()` 从父 CMake 项目安全地消费，该父项目需满足以下条件：

* 使用其自身的 `CMAKE_INSTALL_PREFIX`。
* 构建（或查找）其自己的 OpenSSL。
* 用户希望在 aria::http 的监听套接字上注册自定义 REST 路由。

具体改动：

* Aria 自己的 CMake 文件中所有对 `CMAKE_SOURCE_DIR` 的引用都被替换为 `PROJECT_SOURCE_DIR` (`CMakeLists.txt`, `cmake/BuildOpenSSL.cmake`, `cmake/PackageRelease.cmake`, `modules/adapters/http/CMakeLists.txt`)。当 Aria 是顶层项目时，这两个变量是相同的；当 Aria 是子模块时，前者错误地解析为父项目的根目录，从而破坏了 `third_party/{openssl,cpp-httplib,nlohmann_json}` 路径。
* `cmake/BuildOpenSSL.cmake` 现在在父项目已定义 `openssl_external` 目标时提前返回，而非报重复目标错误。此提前返回是契约性的 —— 如果父项目提供了该目标，它必须同时暴露 `OPENSSL_INCLUDE_DIR` 加上 `OPENSSL_LIBRARIES`（或 `OPENSSL_SSL_LIBRARY`/`OPENSSL_CRYPTO_LIBRARY`），以便像 `find_package(OpenSSL)` 这样的消费者继续正常工作。未能做到这一点将导致一个带有帮助信息的硬配置错误。
* `cmake/PackageRelease.cmake` 现在仅在 `PROJECT_IS_TOP_LEVEL` 为 true 时被包含。此前即使作为子模块，它也会 `set(CMAKE_INSTALL_PREFIX ... CACHE PATH "" FORCE)`，静默地劫持父项目的安装前缀。
* `aria::http` 暴露了 `HttpAdapter::native_server() -> httplib::Server&`，这是一个强类型逃生口，允许消费者注册自己的 REST 路由 / 静态挂载 / 分块响应到同一个监听套接字上。cpp-httplib 的 include 现在仅通过 `BUILD_INTERFACE` 公开 —— 已安装的消费者在头文件中仍能看到前向声明的 `httplib::Server`，但无法访问实现部分，保持高级 API 作为标准接口。`native_server()` 的稳定性遵循 `cpp-httplib` 的。

### 2026-06-08 — HTTP/REST/SSE 适配器

一个新的平台适配器 —— `aria::adapters::http::HttpAdapter` —— 落地于 `modules/adapters/http/`。它是继 Qt6、AppKit 和 UIKit 之后的 **第四个生产级适配器**，允许一个 ViewModel 通过小型 JSON REST + Server-Sent-Events 协议驱动浏览器前端，且不脱离 `IViewAdapter` 的契约。

* **HTTP via `cpp-httplib`** (Yuji Hirose, MIT, vendored single-header). 路由、分块 SSE 流、工作线程池 —— 所有功能均来自上游仓库。
* **使用 `nlohmann::json` 处理 JSON**（Niels Lohmann，MIT，仓内单头文件）。经过模糊测试，正确处理 UTF-8，解析错误可精确定位到行和列。
* **HTTPS 通过封装的 OpenSSL 3.5.x** (Apache-2.0)。通过 `cmake/BuildOpenSSL.cmake` 从源代码构建，因此部署不依赖于用户系统的 OpenSSL。支持 TLS 1.2 / 1.3，可选的 mTLS 通过客户端 CA 打包实现。可通过 `HttpAdapterConfig::tls_cert_file` / `tls_key_file` / `tls_ca_file` / `tls_min_version` 配置。使用 `-DARIA_HTTP_ENABLE_TLS=OFF` 可禁用以构建仅 HTTP 版本。
* **Vanilla-JS SDK** — `modules/adapters/http/web-sdk/aria_client.js`，一个约 250 行的纯 ESM 模块，可在任何现代浏览器中运行，无需构建步骤。
* **双向绑定** — 服务端 `Property<T>` 变化通过 SSE 推送；浏览器端更新则通过标准的 `on_text_changed` / `on_click` 等回调接收回来。
* **`examples/4-web-mvvm`** — 一个工作中的双向演示示例，包含计数器、问候语和重置功能，演示了状态推送、点击事件、自定义命令和 HTTPS 的使用。
* **RFC** — `docs/rfc/0001-http-adapter.md` 文档描述了协议设计、线程模型、安全默认值和决策日志。

WebSocket 支持有意不在作用域内：SSE 协议覆盖了超过 95% 的 "ViewModel 状态推送" 使用场景，且适配器的抽象有意设计为封闭集合，使下游消费者无需在传输方式间做出选择。

### 最新框架级加固（P1 能力完成阶段）

此遍历将五个 P1 轨道转换为编号的、契约绑定的原始元素，使其加入框架的承诺表面。每个元素均通过 ID 从权威文档中引用，以便失败断言可追溯至其权威描述。

* **P1-A `Loadable<T>` 标准可加载视图模型** — 一种五态联合类型（`Idle / Loading / Refreshing / Success / Error`），与 SwiftUI `Task.Result` / Compose `LoadState` 功能相当。位于 `aria/loadable.hpp`（LO-1..LO-6），通过一个派生的 `Property<Loadable<T>>` 与 `AsyncResource` 连接，该属性在每个状态变更点同步写入。由 15 个 LO-N 测试用例及四个 `AsyncResource <-> Loadable` 互转用例（成功 / 错误+SWR / 清除 -> Idle / 刷新 -> Refreshing）固定。

* **P1-B `AsyncValidator<T>` 一等异步验证** — V-1 最新值胜出，V-2 挂起语义，V-3 取消不会作为错误出现，V-4 `ValidationKey + rule_id`，V-5 相同值去重，V-6 生命周期取消在分离时触发。位于 `aria/async/async_validator.hpp`。快速修复：`CancellationSource` 析构器现在在移动后实例上是安全的（之前在 `state.cancel = CancellationSource{}` 模式中会触发 SIGSEGV）。由 `test_async_validator.cpp` 固定（4 个 InlineExecutor V-N 情况，加上 4 个 `MainThreadExecutor + ThreadPoolExecutor` 交错情况，测试了过期丢弃、取消不作为错误、销毁取消进行中的操作以及验证器在规则完成前销毁的情况）。

* **P1-C 派生集合完成** — 三个新集合，具有严格的、按源顺序的增量契约：`DistinctList<T, Key>`（PD-1..PD-5，按槽标识符顺序可见的向量）
  + 每个键对应的重复袋，最坏情况下每个派生事件的复杂度为 O(N_visible)，尾部推送的摊还复杂度为 O(1)，`PagedList<T>` (PG-1..PG-5，源更新和重窗口的复杂度为 O(page_size))，`GroupedList<T, Key>` (PGR-1..PGR-6，每个组内部为 `ObservableList<T>`，外部槽位锚定到种子项的源位置)。这三种结构在单个源突变时从不静默回退到 `Reset`。PD-2 / PGR-4 明确覆盖中间插入情况：新键/组插入到两个现有源位置之间时，会定位到对应的派生/外部槽位，而不是追加到末尾。由 30 个 PD/PG/PGR 案例（其中 4 个专门针对中间插入/前置插入/冻结位置回归）所固定。`aria_bench_derived_list` 表中 n=10⁵ 的测试行显示：DistinctList 的 push_back 操作在尾部插入新键耗时约 3.2 µs，PagedList 在窗口外的 push_back 操作约 400 ns，PagedList 的 page_index 跳转约 7.5 µs，GroupedList 向现有组中 push_back 约 900 ns。

* **P1-D 性能基准和复杂度契约** — `docs/performance.md` (PERF-1..PERF-5) 为每个公开的响应式 / 列表 / 验证器 / 异步 / 诊断 / 可加载 / 绑定 / ABI 操作设定了 HONEST 复杂度上限。PERF-2 硬性规则：衍生集合绝不会在单一源突变时静默发出 `Reset`；每个衍生事件的最坏情况复杂度为 O(N_visible)（与 `FilteredList` / `SortedList` 一致）。基准快照以 n=10⁵ 为锚点，是 PERF-5 退化阈值，而非复杂度声明。反模式表涵盖了常见的性能陷阱（如在热路径中使用 `source.snapshot()`、缺少 `has_trace_sink()` 检查、在 `Computed` 中进行突变等）。

* **P1-E 导航协议升级**：`binding/navigation.hpp` 支持 N-1，逐条选择 `Presentation::Push` 或 `Presentation::Modal`，并可调用 `dismiss_modal()`；N-2，通过返回 `std::shared_future< std::optional<R>>` 的 `push_for_result<R>(...)` 和 `dismiss_with<R>(value)` 传递带类型的结果；N-3，每个条目有自己的 `CancellationSource`，通过 `top_token()` 获取令牌，离开时取消尚未完成的工作；N-4，通过 `register_route("users/{id}", factory)` 和 `route("users/42", opts)` 实现深链接路由，选项为 `RouteOptions{clear_stack, presentation}`。原有 `push / pop / replace / clear / pop_to_root` 接口完全向后兼容。7 个 N-N 用例覆盖模态与压栈的区别、dismiss_with 类型不匹配时的回退、导航器销毁时将待定结果置为 nullopt，以及深链接的 clear_stack 和 Modal 选项。

### 最新框架级加固（P0 hard-bedrock 通过）

此次遍历将每个“happy path API”转换为带有契约编号的编号不变量。每个项均通过ID从权威文档中引用，因此失败的断言可追溯至其权威描述。

* **P0-α.1 验证密钥 / 字段路径协议** — 每个验证器消息现在都通过 `ValidationKey { field_path, rule_id }` 进行键控，并流入 `aria::Error`（类型为 `Validation`）。`FormValidator` 跨字段规则使用空 `field_path` 和 `form_rule_<N>` 默认值。
* **P0-α.2 统一 `aria::Error` / `ErrorKind` 分类体系** — 八种错误类型枚举（`UserError / Validation / AsyncFailure / Cancellation / Timeout / BindingFailure / GraphCycle / InvariantViolation`），可复制的值类型，与 `Property<std::optional<Error>>` 兼容，提供 `from_exception()` 映射及各子系统工厂。Validator、AsyncCommand（`last_error` + 方便的 `last_error_message`）和 AsyncResource（`error` + `error_message`）均收敛至该体系；协议已固定在 `docs/error-model.md`（E-N 编号）并由 `test_error_model.cpp` 验证。
* **P0-α.3 列出差异合约 + 框架符合性** — `docs/list-diff-contract.md` (LD-N IDs) 主席规则 `Insert / Remove / Replace / Move / Reset / ItemChanged` 语义；新增 `test_list_conformance.cpp` 每个事件都针对 `ObservableList::snapshot()` 进行镜像，因此任何适配器都有一个可立即使用的引用进行消费。
* **P0-β 生命周期不变量** — `docs/lifecycle.md` 收集了框架已承诺的所有不变量（`L-N` ID 跨图线程亲缘性、订阅、计算动态依赖、在发出期间取消订阅、视图销毁时释放、异步取消/析构）。由 `test_lifecycle_invariants.cpp` 验证，并通过新的模糊测试套件进行压力验证。
* **P0-γ 统一诊断** — `aria::TraceEvent` + `aria::TraceSink` (`install_trace_sink()` / `clear_trace_sink()` / RAII `ScopedTraceSink`). 六个子系统现在在同一通道上发出事件：反应图 (`graph.flush.*`), 异步命令 (`async_command.*`), 异步资源 (`async_resource.*`), 验证器 (`validation.*`), 绑定引擎 (`binding.*`), 可观察列表 / 派生集合 (`list.*`). 固定在 `docs/diagnostics.md` (D-N 编号); 通过 `test_diagnostics.cpp` 验证。
* **P0-δ API 风格审计** — `docs/api-style.md` (S-N 编号) 收集了命名空间、命名、错误、生命周期和异步入口风格的契约；概念约束 + `static_assert` 消息在调用点提供第一个 IDE 诊断，而非 30 层 SFINAE。
* **P0-ε 可靠性 / 模糊套件** — 七个框架级模糊器锤炼生命周期不变量。默认适度运行（50k 次迭代 / 模糊器）约需 1.5 秒；夜间运行通过 `ARIA_FUZZ_ITERS=1000000` 覆盖以达到 lifecycle.md 中的头部数字。覆盖范围：`fuzz_signal_unsubscribe_during_emit`（L-13）、`fuzz_computed_dynamic_dep`（L-17）、`fuzz_reactive_reentrant_set`（L-20）、`fuzz_binding_view_destroy_race`（L-32）、`fuzz_observable_list_mutation_storm`（L-31）、`fuzz_cancellation_race`（L-36）、`fuzz_async_command_dtor`（L-37）。可通过 `ARIA_FUZZ_SEED=...` 复现。

上述所有 P0 项均为 **绿色**：9/9 个 ctest 套件通过，包括新增的 `fuzz_tests`（默认设置下 ≥ 860k 断言）。

### 核心（响应式层）

* `Property<T>` / `Computed<T>` / 依赖 `Graph` 支持拓扑刷新、循环检测和重入安全的通知。
* `IProperty` 类型擦除视图（通过 `Property<T>` 实现，包含 `get_any` / `set_any` / `subscribe_any` / `type` 方法），支持跨翻译单元插件场景，相比模板直接调用带来约 5–7 ns 的 vcall 开销。
* `ObservableList<T>` 支持范围操作（`insert_range` / `remove_range` / `move`），包含 `ListChangeKind::{Insert,Remove,Replace,ItemChanged,Move,Reset}` 类型的变更通知，并提供 O(1) 复杂度的 `index_of` 方法。
* 衍生集合 — `FilteredList<T>` / `SortedList<T>` / `MappedList<Source,Target>` — 带有严格的增量契约（谓词 / 比较器 / 映射器变化从不退化为完整的 `Reset`；`ItemChanged` 跨越排序边界会触发 `Move`）。
* `GraphInspector` — flush-trace 回调（enqueue / skip / execute / duration_us），完整循环路径（`A -> B -> C -> A`），调试时检测 `Computed` 写入 `Property`，自动命名节点。

### 异步层与协程

* `IExecutor` 接口带有安全能力 + `executor_traits` / 概念；`InlineExecutor`，`ThreadPoolExecutor`，`MainThreadExecutor`（生产级：所属线程亲和性，递归排空，条件变量阻塞，`run_one`）。
* `co_await schedule_on(executor)`, `co_await schedule_after(...)`.
* `with_timeout(task, deadline, OnTimeout::{Cancel,Fail})` — `Cancel` 协作地通过 `CancellationToken` 撤销；`Fail` 快速失败并让父任务继续执行，同时让内部任务脱离执行。基于 `detail::RaceSlot<R>`，该机制使用经过 TSan 压力测试验证的两阶段 `try_claim → write result → publish → notify` 协议（70 011 个 publish 路径，无竞态）。
* `when_all` / `when_any` / `when_any_cancellable` — 竞态感知，`await_suspend` 竞态窗口经过审计，失败者要么协作取消，要么安全分离。
* `AsyncCommand<R>`（以及 `AsyncCommand<void>`）——通过组合实现继承，使用 RAII 管理 `Invocation`，支持 `latest_only` / `drop_if_running` 策略，可链式调用 `with_timeout(...)` / `with_retry(...)`，编译时和运行时防护防止 "InlineExecutor 作为依赖图 + 非 Inline 工作线程" 的错误组合。
* `retry` / `retry_if` / `retry_with_backoff` (固定 / 指数).

### 绑定

* `BindingEngine` 使用 `ui_dispatcher` 和 `DispatchPolicy::{Direct, AlwaysPost, SmartMarshal}` 实现 VM→View 的绑定转换。
* `bind_text_oneway`, `bind_text_twoway`, `bind_command`, `bind_visibility`, `bind_enabled`, `bind_list`, …
* `IViewAdapter` 数值表面（int / int64 / uint64 / double / string）带有溢出饱和辅助函数，并在损失转换时通过 `Logger::warn` 发出警告。
* `FormValidator` — 聚合有效性 / 污点 / 待处理状态，跨字段规则，提交门作为 `Command<>` 的谓词；由 `examples/1-qt-showcase` 中的真实 Signup 表单驱动（邮箱 / 密码 / 确认密码 / 同意条款 / 跨字段规则 + 提交门）。

### 适配器

* `aria::adapters::qt6` — `QtAdapter`, `QtView`, `QtDispatcher`, `ObservableListModel<T>`（完整的 `QAbstractItemModel`），实现了完整的适配器兼容性测试套件，包括可选的数值扩展（通过 `QSpinBox` 提供 `int64` / `uint64`，通过 `QDoubleSpinBox` 提供 `float`），确保覆盖率与 AppKit / UIKit 一一对应。
* `aria::adapters::appkit` — 用于生产级 macOS AppKit 的适配器，采用 pimpl 模式和按视图类型缓存桥接，ARC 与 C++ 订阅生命周期严格同步；包含 `appkit_conformance` ctest 目标。
* `aria::adapters::uikit` — 用于 iOS UIKit 的生产级适配器，架构与 AppKit 相同；应用内符合性运行器在 iPhone 17 Pro Max 上通过 25/25 测试。
* 顶层 CMake 选项 `ARIA_BUILD_QT6 / APPKIT / UIKIT / JNI / WASM` 均为可选，默认为 `OFF`。UIKit 子目录包含一个第二层 `iOS sysroot` 禁用门，当在 macOS 主机上配置时会失败。

### 示例

* `examples/1-qt-showcase` — 旗舰 Qt6 演示示例，涵盖聊天、搜索、购物车、注册表单、派生集合等功能。
* `examples/2-macos-appkit-mvvm` — 独立 Xcode 项目，原生 AppKit + Objective-C++，ViewModel 通过 `BindingEngine` 进行绑定。
* `examples/3-ios-oc-uikit-mvvm` — 独立 Xcode 项目，原生 UIKit + Objective-C++，通过 `BindingEngine` 绑定 ViewModel，应用内符合性运行器。
* `examples/inspector-demo` — 一个 `GraphInspector` 的实践教程，展示 flush-trace 和循环路径诊断功能。

### 构建、持续集成和文档

* CMake ≥ 3.20, C++20, 隐藏默认可见性, `compile_commands.json` 导出。
* `aria::warnings` 接口目标；ASan / UBSan / TSan 切换。
* 捆绑的 doctest 在 `third_party/doctest/` 下，无需网络获取。
* `scripts/init-project.{sh,ps1}`, `scripts/build.{sh,ps1}`, `examples/1-qt-showcase/scripts/run.{sh,ps1}` 用于一次性初始化启动。
* 夜间基准门限 — 每个 `bench_*` 目标按行报告 `mean / p50 / p95 / p99`；`benchmark/thresholds.json` 指定了每个指标的 P99 上限（带有尺度感知的 ×1.5 / ×2 / ×3 余量）；`scripts/check-bench.sh` 解析运行结果，任一指标超限都会导致 CI 失败。夜间工作流 `.github/workflows/nightly.yml` 将红绿标记的结果摘要表写入 `GITHUB_STEP_SUMMARY`。
* **CI 矩阵完成（冲刺4-#4）** — 在现有的 macOS / Ubuntu / Windows-MSYS2 任务之上新增三个新门：
  * **Windows MSVC native** (`windows-msvc` in `ci.yml`) — Visual Studio 17 2022 + Qt 6.7.2 二进制安装在 `windows-2022`，Release 配置 → 编译 → ctest → 安装 smoke。项目“Windows ABI 稳定性”声明的必要条件。
  * **clang-tidy 检查**（`ci.yml` 中的 `clang-tidy`）：依据 `compile_commands.json`，对每个 `modules/*/include/ aria/**.hpp` 头文件应用项目的 `.clang-tidy` 规则，使用 `--warnings-as-errors='*'`。检查不通过就不能合入 PR。
  * **TSan 夜间检查**（`nightly.yml` 中的 `tsan`）：每晚使用 `ARIA_ENABLE_TSAN =ON` 的 Debug 构建和 `TSAN_OPTIONS=halt_on_error=1` 运行完整的 ctest 矩阵。考虑开销，不在每个 PR 上执行。本地 `scripts/init-project.{sh,ps1}` 新增五项 VSCode 任务：`aria: configure (ASan+UBSan)`、`aria: ctest (ASan+UBSan)`、`aria: configure (TSan)` 和 `aria: ctest (TSan)`（这两项仅限 macOS/Linux），以及 `aria: clang-tidy (all headers)`。可在 IDE 中复现全部检查，无需记住各项 `cmake -DARIA_ENABLE_*` 参数。
* `docs/architecture.md` 涵盖了分层设计、ABI 稳定性策略以及协程竞态模型。Doxygen 构建为可选功能。

---

## 维护策略

`CHANGELOG.md` 是当前已发布的功能快照。工作待办事项和有意延迟的项目存放在 [`docs/ROADMAP.md`](docs/ROADMAP.md) 中，它是路线图决策的单一真实来源。

请将此文件专注于已实现的功能。不要在此重复路线图；重复的待办事项列表会导致偏离并产生虚假工作。
