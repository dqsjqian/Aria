# Aria API 设计规范

> 本文件是框架**API风格**的权威参考。与 [`lifecycle.md`](./lifecycle.md) 一起构成标准的“阅读这些即可编写 Aria 风格代码”。任何命名、命名空间、包含路径、错误信息、模板诊断或弃用论证最终都应引用本文件。每个契约项以 `S-N` 编号，用于代码和提交信息中的引用。
>
> Aria APIs 应该易于发现、使用和正确使用。其设计遵循三个原则：
> 1. **一致**：每个模块中等价的事物以相同的形态出现。
> 2. **Direct**：用户在输入第一个字符之前就知道要自动补全的内容。
> 3. **可诊断性**：误用会产生一个一行的人类可读错误信息，由编译器生成——绝不会出现30帧的SFINAE爆发。

---

## 0. 概述

```
Public namespace      Scope                          Users should use     Implementation namespace
-------------------------------------------------------------------------------------------------
aria::                Top-level public API (core)    yes — preferred      —
aria::async::         Async + coroutine public API   yes — preferred      —
aria::binding::       View binding + ViewModels      yes — preferred      —
aria::runtime::       App runtime services           yes — preferred      —
aria::i18n::          Optional localization          yes — preferred      —
aria::app::   Optional app composition       yes — preferred      —
aria::abi::           ABI boundary type-erasure      ⚠ advanced users    —
aria::reactive::      Reactive implementation        no — internal        yes
aria::detail::        Type-erasure signal wrappers   no — internal        yes
aria::*::detail::     Per-module impl details        no — internal        yes
aria::*::testing::    Framework-bundled test kits    yes — for tests      —
```

---

## 1. 命名空间契约

### S-1: 单个公共入口点

**共享应用基础原语通过 `aria::` 暴露** — 使用核心响应式 API 的用户仅需编写 `aria::`：

| Category | 公共符号 | 说明 |
| --- | --- | --- |
| 响应式基础 primitives | `Property<T>` / `Computed<T>` / `Effect` | 状态、派生值和副作用 |
| Subscription | `Subscription` / `SubscriptionBag` | 统一的 RAII 分离机制，允许在对象析构时自动分离其关联的资源，确保资源在所属线程之外安全释放，避免潜在的竞态条件。 |
| 命令 | `Command<Args...>` | 同步命令 |
| 集合 | `ObservableList<T>` / `FilteredList<T>` / `SortedList<T>` / `MappedList<U,V>` / `ListChange<T>` / `ListChangeKind` | 集合 + 派生集合 |
| 数据校验 | `Validator<T>` / `ValidationState` | 每个字段的验证器 + 表单状态 |
| Abstractions | `IProperty<T>` | ABI友好的接口 |
| Globals | `batch` / `untracked` / `BatchScope` / `UntrackedScope` / `dep` | 控制原语 |
| Exceptions | `CircularDependencyError` | 反应失败信号 |
| Concepts | `PropertyValue` / `EqualityComparable` / `Observable` / `InvocableR` | 模板约束 |

**域内公共导出**：

- `aria::`（根命名空间，统一调度器基础）— `IScheduler` / `SchedulerCaps` / `has_caps` / `require_caps` / `unsupported_capability` / `IDelayedScheduler`。
- `aria::`（热路径零分配可调用工具） — `function_ref<R(Args...)>` / `inplace_function<R(Args...), N, Align>` / `bad_inplace_function_call`.
- `aria::`（统一的回调失败报告通道） — `CallbackFailure` / `CallbackFailureSink` / `set_callback_failure_sink` / `current_callback_failure_sink` / `report_callback_failure`.
- `aria::async::` — `Task` / `AsyncCommand` / `AsyncResource` / `Channel` / `CancellationSource` / `CancellationToken` / `OperationCancelled` / `with_timeout` / `when_any` / `when_any_cancellable` / `when_all` / `IExecutor` / `InlineExecutor` / `VirtualTimeExecutor`.
- `aria::binding::` — `BindingEngine` / `IView` / `IViewAdapter` / `Converter<T,U>` / `ConversionError` / `ViewModel` / `ViewModelScope`; 适配器符合性设施位于 `aria::binding::testing::conformance::`。
- `aria::runtime::` — `Logger` / `Container` / `IDispatcher` / `EventBus` / `install_default_diagnostics` / `uninstall_default_diagnostics`.
- `aria::abi::` — `IProperty`、`SignalErased` / `SlotErased` 以及 `SlotInvokeFailureHook` / `set_slot_invoke_failure_hook` 的 v-table 桥（仅在编写跨动态库桥接时相关）。

> **统一调度器基类**：每个调度器（`IExecutor` / `IDelayedScheduler` / `IDispatcher` 及其子类）通过虚继承从 `aria::IScheduler` 继承，并通过 `caps()` 返回一个 `SchedulerCaps` 位掩码来报告其功能。一个组件通过单行 `has_caps(s, SchedulerCaps::Delay | SchedulerCaps::MainThread)` 检查需求；如果缺少该功能，`require_caps` 将抛出 `unsupported_capability`。旧的 `IExecutor::post` / `IDelayedScheduler::post_after` / `IDispatcher::post_delayed` 作为 `IScheduler::schedule` / `schedule_after` 的等效别名被保留。

> **热路径可调用契约**：
> - `aria::function_ref<R(Args...)>` — 非拥有型，`sizeof == 2 * sizeof(void*)`，可复制且无副作用。用作参数类型以接受任何可调用对象，而无需强制进行 `std::function` 的复制或堆分配。**绝不要**将其作为字段存储 —— 它不会延长目标的生命周期。
> - `aria::inplace_function<R(Args...), N=32, Align=alignof(max_align_t)>` — 拥有者，`N`字节内联缓冲区；**容量溢出是编译时 `static_assert`，绝不会发生堆分配**。仅当被擦除的可调用对象可复制/移动时才可复制/移动。使用场景：(1) 拥有回调的派生列表（`FilteredList::Predicate` / `SortedList::Comparator` / `MappedList::Mapper` / `DistinctList::KeyOf` / `GroupedList::KeyOf` 被切换为 `inplace_function<…, 32>`；零堆分配契约由类型系统强制保证）；(2) 任何你希望长期保留 lambda 但绝对禁止其静默调用 `malloc` 的场合。
> - 选择规则：**短生命周期的同步回调** → `function_ref`；**长生命周期且容量已知** → `inplace_function`；**长生命周期且容量未知/跨越ABI边界** → `std::function`。它们共同构成了“非拥有、固定容量拥有、无界拥有”三元组。

> **统一的回调失败报告通道**：每个框架内部边界，若“必须保持 `noexcept` 但调用用户代码”（线程池工作线程 / 主线程 drain & run_one / SimpleDispatcher 泵 & run_one / VirtualTimeExecutor advance & run_until_idle / ABI 插槽跳板 / 异步分离路径），则必须通过 `aria::report_callback_failure(category, std::current_exception())` 进行路由。
>
> - **命名规范**: 使用点分式，`module.subsystem.action`，例如 `"executor.thread_pool.worker"` / `"executor.main_thread.drain"` / `"executor.main_thread.run_one"` / `"runtime.simple_dispatcher.pump"` / `"runtime.simple_dispatcher.run_one"` / `"executor.virtual_time.advance"` / `"executor.virtual_time.run_until_idle"` / `"abi.slot.invoke"` / `"async"`（遗留异步接口）。
> - **存储位置**：`sink_storage()` 的实际定义位于 `libaria_abi`（单个翻译单元）；**每个 SHARED 模块共享同一个物理槽位**，避免了 "inline static 跨 DSOs" 的存储重复问题。槽位失败钩子（`aria::abi::set_slot_invoke_failure_hook`）遵循相同的模型。
> - **默认行为**：未安装任何 sink 时，stderr 会输出一行 `[aria.callback_failure] <category>: <message>`。宿主应用程序在 `main()` 中调用 `aria::runtime::install_default_diagnostics()` 将每个 sink 桥接到 `aria::Logger::error`，并将类别前缀为 `aria.`（例如 `aria.executor.thread_pool.worker`）。
> - **不变量**：`report_callback_failure` 本身从不抛出 —— 如果用户安装的接收器抛出，则框架的 stderr 备用处理程序会处理它。这保证了框架内部的 `noexcept` 边界永远不会调用 `std::terminate`。
> - **ABI bridge**：ABI 层不能反向依赖 core；`SlotInvokeFailureHook` 是 ABI 的注入点，通过 `runtime::install_default_diagnostics()` 在启动时桥接到 `report_callback_failure("abi.slot.invoke", …)`。

> **转换失败语义契约**：历史上 `aria::binding::Converter<T,U>` 仅有 `to_view` / `to_model` 字段，内置的 `to_model` 在解析失败时静默返回 `T{}`（如 `int` → 0，`double` → 0.0），业务代码无法区分“用户输入了 0”与“输入无效”。
>
> - **新字段**：`std::function<std::optional<T>(const U&)> try_to_model`。`std::nullopt` 表示 "无法解析"；这是绑定引擎优先使用的通道。
> - **严格的 to_model**：内置转换器（`int_to_string` / `double_to_string` / `bool_to_yes_no`）解析失败时会**抛出 `aria::binding::ConversionError`**（派生自 `std::runtime_error`），不会悄悄返回 0。`try_to_model` 字段提供等价且不抛异常的实现。
> - **引擎端契约**：在 View → Model 路径上，`BindingEngine::bind_text_converted` 绑定文本转换。
>   1. 调用 `try_to_model` 后；在 `std::nullopt` 时 **不写入 Model**，并通过 `aria::report_callback_failure("binding.converter", nullptr, "converter.try_to_model rejected input")` 报告。
>   2. 当用户提供的转换器未填充 `try_to_model` 时，将回退到用 `try/catch` 包裹的 `to_model`，并将其路由至同一通道（类别 `"binding.converter"`）。两种路径均保证 Model **绝不会被写入带有虚构默认值**。
> - **尾随垃圾严格性**：内置的数值转换器使用 `std::stoi(s, &consumed)` / `std::stod(s, &consumed)` 并断言 `consumed == s.size()`，因此 `"12abc"` 会被检测为无效输入而非 `12`。
> - **向后兼容性**：旧版入口点 `c.to_view(x)` / `c.to_model(s)` 保留 — `to_model` 仅将 "坏输入返回 0" 升级为 "抛出异常，由引擎捕获"。宿主将在日志中看到 `binding.converter` 事件；模型不再静默损坏。

> **绑定引擎跟踪辅助契约**：`BindingEngine::dispatch_to_view_<Fn>` 是一个模板成员函数，因此每个绑定参数 `Fn` 都会实例化一次。三个分支（主线程上的 `Direct` / `SmartMarshal` / `dispatcher.post`）在两个点（“视图销毁”和“VM→视图写入”）各需发出一个 `TraceCategory::Binding` 事件——总共六个 `publish_trace_unchecked` 调用点。
>
> - **辅助抽象**：两个非模板静态成员，`BindingEngine::trace_drop_(std::string_view platform) noexcept` 和 `trace_emit_(std::string_view platform) noexcept`，是那六个调用点背后唯一的实体。它们封装了 `aria::trace::Binding{ platform_str, "", "view_destroyed_drop" / "vm_to_view" }` 负载的构造以及 `publish_trace_unchecked` 的发布。
> - **保留的保护机制**：调用点仍保留 `if (tracing) trace_drop_(platform)` / `if (::aria::has_trace_sink()) trace_emit_(platform_copy)` — 确保在跟踪关闭时无调用开销（即使 `noexcept` 辅助函数仍需将输入字符串复制到其参数中，该保护机制也可短路）。模板体不会因辅助函数提取而变慢。
> - **为何非模板**：这些辅助函数有意设计为普通函数，而非辅助模板，以避免 `dispatch_to_view_<Fn>` 的模板膨胀也将追踪负载构造代码复制到每个实例中。BindingEngine 当前有 5 个实例化分支 — 它们共享相同的辅助代码，零重复。
> - **为何使用静态**：帮助函数不依赖于 `*this`，仅依赖于平台字符串。将它们设为 `static` 可使调度器发布的 lambda 直接调用 `BindingEngine::trace_drop_(platform_copy)` 而无需捕获 `this`，从而在结构上避免了 "引擎已销毁但仍有 lambda 引用 this" 的悬垂访问风险。
> - **未来跟踪事件**：之后添加的任何新 BindingEngine 跟踪事件必须遵循相同的四个不变量：非模板 + `static` + `std::string_view` 参数 + `noexcept`，并在调用点使用 `has_trace_sink()` / `tracing` 守护。

### S-2: `aria::reactive::` 是实现命名空间

**禁止**：
- 公共文档示例中使用长格式 `aria::reactive::Property` 的情况。
- 用户教程和 README 文件演示 `aria::reactive::*`。

**允许**：
- 内部实现头文件之间的相互引用。
- 非常罕见的情况，用户确实需要像 `Graph::set_graph_thread()` / `Graph::is_on_graph_thread()` 这样的底层 API。
- `aria::reactive::GraphInspector` 是 **一个公开的诊断工具**，但应通过提升的别名 `aria::GraphInspector` 访问（参见 S-3）。

### S-3: 诊断工具也被推广到 `aria::`

`reactive::GraphInspector` 必须通过 `using reactive::GraphInspector` 提升至 `aria::GraphInspector`。所有用户 **应** 使用的内容不得要求输入实现命名空间。这是 S-1 的一个具体实例。

### S-4: `aria::detail::` 是位于 ABI 上方的类型擦除桥接模块

`aria::detail::TypedSignal<...>` 和 `aria::detail::ReactionNode` 等将 `aria::abi::SignalErased` 和类似 `Node` 的 ABI 原语封装为强类型的内部桥接器。

**用户不得直接使用它们。** 在框架内部，它们必须完全限定引用为 `aria::detail::TypedSignal<...>`；裸名 `detail::TypedSignal` 是 **禁止的**，因为如果用户写了 `using namespace aria::reactive`，则裸名 `detail::` 会解析为 `aria::reactive::detail`，从而导致歧义。

### S-5: 每个模块的 `*::detail::` 遵循单文件原则

`aria::async::detail::` / `aria::reactive::detail::` / 每个模块的 `detail::` 命名空间:
- **仅可在同一模块的实现文件内部访问。**
- 不得出现在该模块的公共头文件签名中（出现在私有/受保护/静态辅助函数中是允许的）。
- 需要跨模块共享的“实现细节”必须提升到 `aria::detail::` 或 `aria::abi::`，而非从他人模块的 `detail::` 中借用。

---

## 2. 包含路径契约

### S-10: 所有面向用户的头文件始终使用 `<aria/...>`。

```cpp
#include <aria/property.hpp>
#include <aria/observable_list.hpp>
#include <aria/async/async_command.hpp>
#include <aria/binding/binding_engine.hpp>
```

永远不要要求用户编写像 `<aria/reactive/property.hpp>` 这样的深层路径。深层路径属于实现细节。

### S-11: 框架内部包含也使用了较长的 `aria/` 路径

框架自身的 .hpp / .inl 文件通过 **统一的长 `"aria/..."` 路径** 相互包含；相对路径和裸文件名是被禁止的：

正确：
```cpp
#include "aria/observable_list.hpp"
#include "aria/subscription.hpp"
#include "aria/detail/typed_signal.hpp"
```

错误：
```cpp
#include "subscription.hpp"           // relies on include path
#include "../subscription.hpp"        // relative path
#include "concepts.hpp"               // bare same-dir name
```

原因：
- IDE 跳转到定义功能更加稳定。
- 不依赖于 CMake `target_include_directories` 的 `PUBLIC` / `PRIVATE` 顺序。
- grep / file-move-safe.
- 顶级框架均遵循此约定（Boost、Folly、abseil、Eigen、QtCore 自身模块包含）。

### S-12: 每个模块一个单一外观伞形头文件

每个模块都暴露一个伞形头文件作为“一站式”入口；建议示例和快速入门使用它：

| Umbrella | Module |
| --- | --- |
| `<aria/aria.hpp>` | 所有公开的核心 API |
| `<aria/async/async.hpp>` | 所有公开的异步 API（如有） |
| `<aria/binding/binding.hpp>` | 所有公开的 binding API（如有） |
| `<aria/runtime/runtime.hpp>` | 所有公开的运行时 API（如存在） |

子头文件仍可单独包含；伞形头文件只是一个方便的入口点。

---

## 3. 命名风格契约

### S-20: 类型使用 `PascalCase` 命名。

`Property` / `ObservableList` / `BindingEngine` / `AsyncCommand`. 缩写词采用首字母大写，非全大写：`IoExecutor`，而非 `IOExecutor`（遵循 Google 风格）。

### S-21: 函数和方法使用 `snake_case`。

`prop.set(v)` / `prop.on_changed(fn)` / `list.push_back(x)` / `engine.bind_text(...)`.

### S-22: 模板参数和概念使用 `PascalCase`。

```cpp
template<PropertyValue T>
class Property;

template<typename Fn>
    requires std::invocable<Fn>
void launch(Fn&&);
```

### S-23: 成员使用 `trailing_underscore_`

私有数据成员是 `name_`：
```cpp
private:
    std::vector<Slot> slots_;
    std::shared_mutex mutex_;
```

### S-24: 仅在真正必要时使用宏，所有全大写前缀的 `ARIA_`

`ARIA_BINDING_API`, `ARIA_NO_DISCARD`, `ARIA_DEPRECATED`。**永远**不要使用宏来声明用户可见的 API；仅用于平台分支和导出装饰。

### S-25: 异步入口命名

- 协程工厂：`launch` / `start_detached`
- awaitable 工厂：`schedule_on(executor)` / `schedule_after(scheduler, delay)`
- 组合器：`with_timeout` / `when_any` / `when_any_cancellable` / `when_all` / `retry`
- 取消：`CancellationSource` / `CancellationToken` / `throw_if_cancelled`

### S-26: 观察者注册与立即触发命名的差异

| Shape | Naming | 首次触发行为 |
| --- | --- | --- |
| 订阅仅用于接收，永不触发 | `on_changed(fn)` / `observe(fn)` / `on_destroy(fn)` / `on_click(fn)` | 未被调用 |
| 触发一次，之后持续观察 | `bind(fn)` | 同步调用一次 |
| RAII 的副作用 | `Effect e{fn}` | 构造函数仅在一次初始化时触发。 |

此命名契约固定于 [`lifecycle.md`](./lifecycle.md) L-19；本文档仅重述该契约。

---

## 4. 错误和诊断（另见 P0-α.2 错误模型）

### S-30: 编译时诊断优先级

按“对用户可读性”排序，模板入口点必须至少满足前两个条件：

1. **`concept` 约束**：出现在模板参数列表中 —— IDE 会立即提示 "约束未满足"。
2. **`static_assert` fallback**：在模板体内，用 **一行** 说明问题并提出建议。
3. **SFINAE / `requires` 子句**：仅作为内部实现细节，绝不在用户面向的诊断信息中作为首行出现。

反模式（30帧 SFINAE）：
```cpp
template<typename Fn>
auto AsyncCommand::Builder::action(Fn fn) {
    return /* ... wait until std::invoke fails and produces a wall of text ... */;
}
```

正确：
```cpp
template<typename Fn>
    requires AsyncActionFn<Fn, T>     // S-30 line 1
auto Builder::action(Fn fn) {
    static_assert(!std::is_pointer_v<Fn>,
        "AsyncCommand::action expects an invocable; "
        "did you forget () after a function name?");   // S-30 line 2
    /* ... */
}
```

### S-31：运行时错误信息必须可定位

抛出的异常必须在 `what()` 中包含：
- **什么**: 发生了什么 ("反应循环检测到").
- **位置**：位置线索（节点调试名称 / 文件 / 函数）。
- **如何**：一个关于下一步的提示（“检查写入自身依赖的 Effect”）。

`CircularDependencyError` 已经符合（携带节点名列表）。`OperationCancelled` 是常规控制流，不需要 "where"。

### S-32: 所有观察者内部的异常必须被捕获并忽略

根据 [`lifecycle.md`](./lifecycle.md) L-13：在信号发出过程中，从用户回调抛出的异常必须被框架捕获。行为不端的处理程序 **不得** 阻止后续处理程序的执行。

响应式子系统的 `recompute()` 是一个特例：异常会被传播回 `Graph::pull`，该函数将节点恢复为 `Clean` 状态并重新抛出。

### S-33: adapter `platform_name` 和未支持的 widget 契约

`IViewAdapter::platform_name()` 返回一个 **稳定的 lowercase id**，与 `IView::kind()` 完全匹配：

| 适配器 | `platform_name()` | `IView::kind()` |
| --------- | ------------------- | ------------------ |
| Qt6 | `"qt6"` | `"qt6"` |
| AppKit | `"appkit"` | `"appkit"` |
| UIKit | `"uikit"` | `"uikit"` |
| Fake | `"fake"` | `"fake"` |

由于跟踪事件、诊断接收器、日志过滤器和展示路由均通过 `platform_name()` 字符串进行匹配，混合大小写会破坏 "按平台过滤日志" 的正则表达式。新适配器必须遵循小写 ID 规则。

**不支持的控件行为**：每个接收到适配器不支持的控件类的 `set_*` / `get_*` / `on_*_changed` / `on_click` 操作，必须通过对应的 `warn_unsupported_(op, native)` 辅助函数，并发出一行警告信息：

```
<op>: no binding path for widget class '<cls>'      # Qt6 side
<op>: no binding path for view class '<cls>'        # AppKit / UIKit side
```

通过 `aria::runtime::Logger::warn(category, msg)` 路由，其中 category 设置为 `"qt_adapter"` / `"appkit_adapter"` / `"uikit_adapter"`。在发出警告后，适配器 MUST 安全地返回一个 "零订阅 `Subscription{}`" / "默认值 0 / false / 空字符串"；禁止抛出或访问 `nullptr`。

原因：
- 旧版 AppKit / UIKit 设计中使用 `if (![o isKindOfClass:...]) return {};` —— 静默提前返回 —— 导致 ViewModels 绑定到错误的 widget 且毫无提示。这正是顶级框架绝不能存在的“黑暗地带”。
- 三个适配器的不支持路径必须是**对称**的：相同的 op 加相同的 widget 不匹配 → 相同的警告格式 → 相同的安全返回值。一个宿主的测试用一套代码覆盖所有三个平台。
- 该警告未进行速率限制。适配器是热点路径，但不受支持的分支仅在“用户绑定错误控件”时触发——这是一个真实的诊断信号，不应被压制。

---

## 5. 废除与兼容性

### S-40: 项目不提供任何 `deprecated` API

Aria 遵循语义化版本控制；**在演进过程中我们不保留已弃用的别名**。每个 P0/P1 闭包在同一提交中会直接破坏所有调用点，并在同一提交中迁移适配器、测试用例和文档片段。

原因：
- 一个已弃用的别名是 "tomorrow's debt"。
- 项目目标是“最佳同类”——容忍一个已弃用的块，即容忍树中一个不优雅的代码块。
- 在无外部用户演进窗口期间，这是最干净的方案。

### S-41: 源代码中不得包含版本字面量

- 源代码 / 头文件 / 内联文档 / 提交信息中不得包含版本字面量，如 `v2.x`、`since 1.x`、`v1.x`。
- 版本演进仅记录在 `CHANGELOG.md` 和 `README.md` 中。
- 注释、文档和测试必须使用英文。中文仅允许在中文本地化的 README（`README.md`）中使用。

---

## 6. 风格检查清单（PR 审查清单）

在合并任何 PR 之前，请进行自我审查：

```
[ ] Public APIs do not require the user to write aria::reactive::* / aria::detail::*
[ ] Includes use the long "aria/..." path (incl. .inl)
[ ] Template entries have BOTH a concept constraint AND a one-line static_assert
[ ] Naming follows PascalCase types / snake_case functions / trailing_underscore_ members
[ ] No new deprecated aliases
[ ] No version literals in source; no Chinese comments / docs / tests outside README.* (Chinese defaults)
[ ] Exception what() satisfies the What/Where/How recipe
[ ] detail/testing namespaces stay in their lanes: detail does NOT appear in public signatures
[ ] Consistent with the relevant L-N in lifecycle.md; if there's a conflict, fix lifecycle.md first
```

---

## 7. 文档治理

样式调整必须按照 **文档变更 → 代码变更 → 测试变更** 的顺序进行；反向操作不允许（避免“代码先漂移，文档随后跟进”）。
