# 架构设计

Aria 的存在是为了赋予每个人构建自己软件的能力。第一个版本可能从一次对话开始。下一个版本仍必须是一个正常的 C++23 项目，其他人可以阅读、测试和修改。

[维护策略](ROADMAP.md) · [架构图](marketing/images/aria-arch.svg)

## 一份业务内核，多种交互入口

**业务是内核，交互是入口。界面可以没有，规则只写一次。**

应用程序由其做出的决策定义，而非由屏幕定义。宿主发送一个意图并观察结果。它可以是CLI、AI工具、批处理作业或原生窗口。宿主无需实现`IView`。

| 宿主 | 输入 | 输出 | 附加要求 |
| --- | --- | --- | --- |
| CLI / 自动化 | 参数或标准输入 | 标准输出（stdout）、标准错误（stderr）和退出状态（exit status）是进程间通信的常见方式，用于传递程序执行结果和错误信息。 | 除 `aria::core` 外，无其他用于响应式命令的模块。 |
| 进程内代理或任务 | 带类型的调用 | 结果或订阅 | 应用程序控制权限和生命周期 |
| Native UI | 手势、编辑或选择 | 原生控件 | 绑定和所选适配器 |
| Web UI 是一个用于构建交互式网页界面的框架，它允许开发者使用 C++23 的特性来创建响应式的用户界面。 | HTTP 动作 | REST / SSE | 可选的 HTTP 宿主和 Mira |

- **意图输入。** 解析参数或将手势转换为用户操作。布局、键盘行为、焦点、动画和可访问性保持原生。
- **一次决定。** 共享 C++ 拥有身份、验证、状态转换、持久化决策、取消和恢复。将平台 API 保留在服务背后。一个普通类就足够了；在需要时才使用生命周期辅助功能。
- **状态输出。** 核心发布可观察值和可用操作。视图进行渲染，不会携带业务规则的第二份副本。

例如，一个本地对话框询问是否保存编辑的便签。共享核心决定是否允许导航，在写入失败时保留草稿，并且仅在成功或显式丢弃时才选择下一个便签。不同的平台可以使用内联提示而无需重写任何这些规则。

**设计测试：** 应用程序能否在不创建窗口的情况下完成该交互的测试？第二个宿主能否在不复制分支的情况下使用同一测试？若不能，请在添加框架抽象前检查边界。

## 设计目标

1. **一个核心，可选宿主。** 直接使用逻辑，通过 CLI，或通过桌面、Android JNI、iOS UIKit 和浏览器适配器进行调用。
2. **显式依赖。** 核心模板链接编译后的 `aria::abi` 基础设施。按需添加 `runtime`、`binding` 和平台适配器。
3. **定义二进制边界。** 共享模块使用相同的基础设施和兼容的 C++ ABI。模板布局变更需要重新编译；主要边界变更将获得新的 ABI 版本。
4. **编译时契约。** 概念在其公共入口点约束响应式源、值和回调。
5. **可度量的性能。** 图操作保持在同一个所属线程上并重用遍历存储。内存分配取决于值类型、订阅设置和增长；基准测试测量实际工作负载和构建设置。信号回调在注册表锁之外运行。

## 分层模型

```
                      Application code
                              │
            ┌─────────────────┼─────────────────┐
            ▼                 ▼                 ▼
        Adapters       Adapters           Adapters
       (Qt6/AppKit)   (JNI/UIKit)        (HTTP/Web)
            │                 │                 │
            └────────┬────────┴────────┬────────┘
                     ▼                 ▼
              ┌────────────┐    ┌─────────────┐
              │   binding  │    │   runtime   │  ← shared libs
              └─────┬──────┘    └──────┬──────┘
                    └─────────┬────────┘
                              ▼
                  ┌──────────────────┐
                  │   core / async   │   ← header-only templates
                  └─────────┬────────┘
                            ▼
                  ┌──────────────────┐
                  │       abi        │   ← shared foundation
                  └──────────────────┘
```

如上图所示，展示了基础层和适配器。两个独立的可选功能与适配器并列存在：`aria::i18n` 将核心与目录、区域状态和响应式文本绑定链接；`aria::app` 将绑定和运行时与模块注册表、功能工厂、贡献和插槽链接。两者均不需要平台适配器、JSON 包或网络功能。有关所有权、查找、注册和迁移契约，请参见 [本地化与应用组合](guide/application-composition.md)。

### `aria-abi`

编译后的基础拥有类型擦除的信号、版本元数据、进程范围的反应图、诊断存储以及延迟调度器基类。它遵循 `ARIA_BUILD_SHARED`：默认共享，静态链接的应用程序为静态。`aria::core` 链接了这个完整的基础；使用 Property 不需要链接运行时服务。

共享模块必须链接同一个基础库。独立地将静态副本链接到多个插件中会导致各自独立的全局状态。C链接无法桥接不兼容的C++标准库：宿主和适配器必须使用兼容的编译器、标准库、运行时和配置ABI。2.0.0边界使用`ARIA_ABI_VERSION == 2`。

### `aria-core`

仅头文件模板，构建于单一**reactive dependency-graph**引擎（参见 `aria/reactive/`）：

- `Property<T>` — 一个**源节点**。写操作标记依赖项为脏；读操作会自动注册当前活动的评估（计算/效果）作为依赖项。
- `Computed<T>` — 一个**派生节点**。其主体是一个没有显式依赖列表的普通 lambda；其中读取的每个 Property 都会自动跟踪。值在 `get()` 时按需重新计算，缓存直到实际值变化才失效。
- `Effect` — 一个 **自动运行的观察者**。每当它上次读取的任何 Property/Computed 发生变化时重新运行。返回一个 `Subscription` 以控制生命周期。
- `Command<Args...>` — 一个可调用对象，具有 `CanExecute` 预测条件，自身可插入到反应图中，因此 `enabled` 绑定会随着其依赖项的变化自动更新。
- `ObservableList<T>` — 粗粒度列表变更流（`Insert`/`Remove`/`ItemChanged`/`Reset`）。
- `Subscription` — 每个观察者添加 API 返回的 RAII 句柄（内部为带有自定义删除器的 `shared_ptr<void>`）。
- `Validator<T>` — 声明式规则链，可复用同一引擎。

引擎支持 `reactive::batch([&]{ ... })` 用于将写操作分组到一次通知扫描中，并支持 `reactive::untracked([&]{ ... })` 用于不应注册依赖边的读操作。

### `aria-async`

C++ 协程支持，以 C++23 为框架最低版本。构建于一个最小化的 `Task<T>`（惰性、单次、异常安全）、一个 `IExecutor` 接口和一个 `ThreadPoolExecutor` 之上。`schedule_on(executor)` awaitable 允许你通过 `co_await` 在线程间切换。

### `aria-runtime`

进程级服务编译进 **一个** 共享库：
- `EventBus` — 类型擦除的发布/订阅模式（视图模型间松耦合）
- `Container` — IoC 单例/瞬态/工厂
- `Dispatcher` — 抽象主线程运行器（包含可移植的 `SimpleDispatcher` 用于测试和控制台应用）
- `Logger` — 分级日志记录，支持可插拔的接收器

将这些放入共享库中可确保每个进程仅有一个实例，即使进程加载了多个插件。

### `aria-binding`

通过 `IViewAdapter` 在 view-model（Property/Command）和平台控件之间进行转换。每个适配器实现一组有限的读/写/观察操作；`BindingEngine` 将它们连接起来，实现单向和双向绑定。

#### 适配器一致性与应用装配

Qt6、AppKit 和 UIKit 都是 **生产级适配器**：

* 三者共享相同的内部结构——一个 `pimpl` `Impl` 结构体，一个针对每个视图类型的 `Bridge` 缓存（每个 `IView` 对应的原生 ObjC 委托 / 目标-动作包装器的映射），以及 `aria::abi::SignalErased` 分发机制，允许每个观察者订阅通过 `disconnect_via_weak` 解除绑定。ARC 对桥接对象的保留是通过 `objc_setAssociatedObject` 锚定在 `NSView*` / `UIView*` 自身上的，因此适配器端的状态生命周期与原生控件完全一致。
* `IView::~IView` 在原生句柄仍处于活动状态时调用 `fire_destroy_()`，这为 `BindingEngine` 提供了一个确定性的时刻，在存储被回收之前丢弃每个视图的订阅桶。
* `modules/binding/include/aria/binding/testing/adapter_conformance.hpp` 中的 `adapter_conformance` 测试套件是唯一一个约束所有三个适配器的契约：涵盖文本、布尔、整数、双精度浮点数双向绑定、点击、命令 + can_execute → 启用状态、视图销毁安全性和基于转换器绑定的反馈循环抑制的 12 个案例 / 25 个断言。平台兼容性覆盖应放在测试中，而非应用演示中。
* [AriaTools](https://github.com/dqsjqian/AriaTools) 是 Qt、iOS 和 Android（Web 支持正在进行中）的旗舰跨平台应用，它拥有端到端的应用连接，而此仓库则保留适配器契约和最小化的聚焦代码片段。
* NSStepper、UIStepper、QSpinBox 等原生控件只接受 `int`。三个适配器共用 `modules/binding/include/aria/binding/detail/numeric_saturate.hpp`，将 int64/uint64 饱和转换为 int。越界时将值限制在 `[INT_MIN, INT_MAX]` 内，每个进程的每个 `(op_label, direction)` 组合**最多记录一次** `runtime::Logger::warn`。共享构建按动态库计数，标签分别以 `qt::*`、`appkit::*`、`uikit::*` 为前缀，跨库去重不会冲突。方向为 `over` 或 `under`，同一标签的上溢和下溢独立计数。不同键的数量上限为 256，防止异常生成大量标签。测试可调用 `aria::binding::detail::reset_saturate_warning_dedup_for_testing()` 重置计数，生产代码禁止调用。

#### HTTP 适配器（`modules/adapters/http`）

HTTP 适配器（`aria::adapters::http::HttpAdapter`）在结构上与Qt/AppKit/UIKit相同——相同的`IView`和`IViewAdapter`契约——但其封装的“原生句柄”是一个逻辑字符串ID，而非窗口小部件指针。通过`IViewAdapter`设置器API推送的状态会通过服务器发送事件（Server-Sent Events）广播到每个已连接的浏览器；进入的REST请求会以与Qt的`editingFinished`相同的方式分发到已注册的观察者回调。

实现有意保持简洁：HTTP/1.1 + SSE 服务器由嵌入的单头文件 [cpp-httplib]（`third_party/cpp-httplib/httplib.h`，MIT）提供，所有 JSON 编码/解码由嵌入的单头文件 [nlohmann::json]（`third_party/nlohmann_json/`，MIT）完成。两者均为头文件仅模式，并已提交至仓库，因此启用适配器不会引入除 `third_party/` 中已存在的依赖之外的**新的外部构建系统依赖**（HTTPS 在 `ARIA_HTTP_ENABLE_TLS=ON` 时还会构建嵌入的 OpenSSL）。aria *拥有的* 逻辑位于单一 `http_adapter.cpp` 中：包括网络协议、视图注册表 + 阴影状态、订阅分发以及 SSE 跨连接客户端的广播。浏览器端是一个标准 ESM SDK（`modules/adapters/http/web-sdk/aria_client.js`），可在任何现代浏览器中运行，无需构建步骤。

此适配器是 **"C++ 保留在服务器端，浏览器作为瘦客户端"** 的理想选择 —— 适用于带有网络管理面板的桌面应用、带有调试用户界面的无头服务、本地调试仪表盘。Aria 不提供浏览器端的 C++ 运行时。参见 [HTTP 和 SSE](guide/adapters/http.md) 以获取当前协议和一个编译示例。

## 订阅安全

观察者框架中常见的错误是在发布者被销毁后调用 `unsubscribe()`。aria 通过设计防止了这种情况的发生：

```
Subscription  =  std::shared_ptr<void>   (with custom deleter)
```

共享句柄**拥有其断开连接的操作**。丢弃句柄会调用删除器，而删除器仅通过一个 `std::weak_ptr` 来接触发布者——因此如果发布者已经不存在，断开连接操作将无效果。没有类型擦除的指针追逐，也没有使用后释放的风险。

此由单元测试 `Property: subscription survives Property destruction` 验证。

## 线程模型

Aria 在并发处理上并非一统而治 —— 不同子系统采取了不同的权衡策略，这种划分是有意为之的：

### 响应式图（`Property` / `Computed` / `Effect`） — 单线程

响应式引擎运行在**恰好一个**“graph thread”上，通常是你的应用程序的UI线程。

- `get()` / `set()` / `mutate()` 断言它们在图线程上；调试构建在违反时触发断言。
- 热路径上不加锁：读写直接作用于 graph，且 `reactive::batch([&]{ ... })` 将嵌套写入合并为一次在最外层边界刷新。
- `reactive::untracked([&]{ ... })` 读取一个值而不注册依赖边。

从后台线程更新一个 Property 时，需通过运行时的 `Dispatcher` 进行 marshal。

```cpp
pool.submit([dispatcher]{
    auto result = do_slow_work();
    dispatcher->post([result]{
        my_property = result;   // now on the graph thread
    });
});
```

`aria-async` 协程辅助工具使这一过程更加简洁：

```cpp
co_await schedule_on(pool);               // background work
auto r = compute_heavy();
co_await schedule_on(main_dispatcher);    // hop to UI / graph thread
my_property = r;
```

### 无需等待返回的信号 — 线程安全

(`ObservableList`, `EventBus`, Command 的 `CanExecuteSignal`。)

这些位于反应图之外，始终可以跨线程使用。它们内部的 `abi::SignalErased` 在发出、连接或断开时会短暂独占锁，但 **观察者回调在不持有发布者锁的情况下被调用**，因此处理程序可以安全地访问发布者（或任何其他信号）而不会发生死锁。

> **命令谓词仍然在图线程上运行。** The `CanExecuteSignal` 本身是线程安全的，可以从任何地方观察到，但是安装在 `Command<>` 中的谓词读取 `Property` / `Computed` 值，因此必须在图线程上触发内部的 `Effect` 自动跟踪。实际上这是自动完成的：响应式图是单线程的，因此 Effect 的运行位置与写入其上游 Properties 的位置相同 —— 这正是文档要求它们发生的位置。

`ObservableList<T>` 特别使用 `std::shared_mutex` 内部实现，因此快照、查找和修改操作在任何线程上都是安全的。它有意**不是**一个反应图节点：集合级别的变更通知比图所使用的每个值的版本控制要粗略，且基于锁的模型能自然地与异步运行时组合。

## ABI 稳定性范围

README 中的 "ABI stable" 承诺适用于特定的一组边界，而非仓库中的每个类型：

| 层 / 符号 | ABI 状态 |
| ------------------------------------------------ | ----------- |
| `aria-abi` (`SignalErased`, 版本元数据) | 在同一个主版本内保持稳定 |
| `aria-runtime` 非模板导出（`EventBus`，`Container`，`Dispatcher`，`Logger`） | 在同一个主版本内保持稳定 |
| `aria-binding` 非模板导出（`BindingEngine` 类型擦除部分，`IViewAdapter` 虚函数表） | 在同一个主版本内保持稳定 |
| `aria-core` 模板（`Property<T>`，`Computed<T>`，`Command<...>`，`ObservableList<T>`） | **源码兼容**，不保证二进制稳定，因为模板在使用方的翻译单元中实例化 |
| `IView` 基类（数据成员 `destroy_signal_`，`fired_`） | 绑定至 `aria-binding`；使用新绑定版本重新编译的适配器预期被接受 |

换句话说：如果你发布一个插件，它仅通过 `aria-runtime` / `aria-binding` 的 **vtables** 和 ABI 句柄进行通信，那么它可以在小版本升级后继续工作。如果你发布的插件在其自己的 DLL 中内联 `Property<T>` 或继承自 `IView`，则应将每个小版本发布视为一次重建边界。

## 内存所有权

所有权规则的划分方式与线程模型相同。

### 响应式图（`Property`，`Computed`，`Effect`）

节点之间的依赖关系通过**侵入式双向链表边**(`reactive::Edge`)来维护，而不是通过引用计数句柄。由`Property::on_changed` / `Effect::into_subscription` / `Computed::bind`返回的`Subscription`是一个指向Reaction节点的`shared_ptr`；当句柄被丢弃时，节点会被销毁，从而以O(deps)的时间复杂度断开所有边。由于边是侵入式的，发布者永远不会拥有订阅者，反之亦然——因此不会出现内存泄漏的引用环。

### 基于信号的事件（`ObservableList`，`EventBus`，`Command::CanExecuteSignal`）

这些使用 ABI 稳定的 `abi::SignalErased`，其控制块是一个 `shared_ptr`。一个 `Subscription` 仅保留对该控制块的 `weak_ptr`：

- 如果发布者在订阅被丢弃时仍然存活，该槽函数将从信号中移除。
- 如果发布者已经不存在，弱锁将失败，断开连接是一个静默无操作——不会出现使用后释放的错误。

`ObservableList<T>` 特别地为它的元素持有 `shared_ptr<T>`，并且为每个元素创建订阅，其处理程序也通过相同的弱句柄机制，因此一个被销毁的列表永远不会在它的元素上泄露悬空的槽。

综合以上规则，可以保证：

- **无循环** — 订阅者永远不会拥有发布者。
- **无使用后释放** — 断开连接始终由弱防护机制保护。
- **控制块无竞态** — 引用计数本质上是线程安全的。

### 绑定引擎的生命周期

`BindingEngine` 位于功能侧（`Property`，`Command`）和平台视图侧（`IView`）之间。它仅负责这两个侧之一的责任：

- **视图的生命周期由引擎管理。** 每个 `bind_*` 调用会将其订阅通过每个视图的桶进行路由；当 `IView::on_destroy` 触发时，该桶会被清空且映射条目被删除，因此之后的 `prop.on_changed` 回调不会再引用已销毁的视图。销毁引擎会一次性释放所有桶。
- **源生命周期由调用者管理。** 引擎通过引用捕获 `Property` 和 `Command`。在宿主调用 `engine.clear()` 或销毁其引擎之前，保持特性存活。在它的源之后声明引擎，以便反向成员销毁会先断开连接。绝不应仅仅为了执行命令而要求引擎。

## 维护范围

扩展遵循 [维护策略](ROADMAP.md) 中的具体消费者触发器：

- Swift/SwiftUI 集成当消费者需要将 C++ 互操作或 Objective-C++ 桥接验证对抗 Aria 的模板、回调和协程时。
- 基于反射的自动绑定，当标准 C++ 反射在支持的工具链中可用且具体消费者需要时。

## ABI 稳定性策略

Aria 被拆分为具有故意不同稳定性契约的模块。简而言之：

| Module | Surface | Stability |
| --- | --- | --- |
| `aria-abi` | C风格头文件（`aria/abi/*.hpp`），不使用模板 | **真ABI**：在小版本间保持稳定，仅在主版本升级时发生更改。宏 `ARIA_ABI_VERSION` 是权威来源。 |
| `aria-runtime` | 非模板运行时服务（Container，Dispatcher，Logger，EventBus 粘合代码） | **True ABI**: 稳定如 `aria-abi`。动态库可以在消费者安装时被替换。 |
| `aria-binding` | `BindingEngine`，`IViewAdapter`，`IView`（非模板） | **True ABI**: 稳定如 `aria-abi` / `aria-runtime`。 |
| `aria-core` | `Property<T>`，`Computed<T>`，`Command<...>`，`ObservableList<T>`，`FilteredList<T>`，`SortedList<T>`，`MappedList<S,T>`，reactive graph 内部实现 | **仅源码提供**：每个头文件被编译到消费者翻译单元中；发出的符号被 `T` 拓展并存在于消费者二进制文件中。*不* 提供或要求不同构建之间的二进制兼容性。 |
| `aria-async` | `Task<T>`, `AsyncCommand<R, Args...>`, `with_timeout`, `retry*`, `CancellationToken` | **源码仅提供**，相同推理。 |
| `aria-adapters-*` | Qt 6、AppKit 和 UIKit 的接入代码 | 目前**仅提供源码**。AppKit 和 UIKit 模块以 INTERFACE / OBJECT 目标分发，由使用方的 Xcode 应用编译。三个适配器均可用于生产，并接受同一套 `adapter_conformance` 测试。以后若需与 Windows DLL 保持一致，可以调整打包方式，将它们纳入 `aria-binding` 的 ABI 范围。 |

### ABI 稳定的具体条件

使用 `libaria_runtime.X.dylib` 链接的消费者可以升级到 `libaria_runtime.Y.dylib`（其中 `X` 和 `Y` 具有相同的主版本号），无需重新编译，前提是：

* 导出类中的虚函数没有改变签名或顺序。
* 没有由 `aria-abi` / `aria-runtime` / `aria-binding` 头文件导出的结构体的布局发生改变。
* 没有先前导出的符号被移除。

如何验证兼容性
------------------------

macOS CI 使用相同的编译器和 Qt 安装，分别构建基线版本 `v3.4.2` 和候选版本。检查脚本 `.github/scripts/check-exports.py` 允许新增符号；如果缺少库、符号表为空，或 `abi`、`runtime`、`binding`、`i18n`、`qt6` 中有已导出的符号被移除，检查就会失败。

`abi-smoke` 任务单独测试 `IProperty<T>` 和反应图的真实共享库边界。已安装的消费者使用 `aria::abi::abi_matches_headers()` 和 `runtime_version_string()` 检查加载的库。符号保留是必要的，但不充分：对虚函数槽顺序、对象布局和调用约定的更改仍需显式审查。

布局保证还假设消费者是使用与库本身相同的编译器和标准库构建的 —— `IViewAdapter` 的虚函数签名将 `std::string` 和 `std::function` 以值传递，因此无论 ABI 版本如何，混合标准库链接都超出了保证范围。

仅包含源代码的模块（`aria-core`，`aria-async`，`aria-adapters-*`）除外——它们的符号会在每个消费者中重新编译。

### 何时需要关心 ABI

* 将 Aria 构建为共享库，并将 .dylib / .so / .dll 与应用程序二进制文件分开分发。
* 插件通过 `dlopen` 在运行时加载适配器实现。（插件接口 = `IViewAdapter` + 运行时 / ABI 模块。插件自身可以在其自身的翻译单元内自由使用 `aria-core`，这并不跨越 ABI 边界。）

### 何时不必关心 ABI

* 静态链接整个框架到一个单独的可执行文件中。
* 静态链接 `aria-core` 用于 `Property<MyDomainType>` — 编译器会将你 TU 中的所有内容内联并模板实例化；"ABI" 是无关的。

### IProperty

一种类型擦除的 `IProperty` 虚拟接口（`get_any` / `set_any` / `subscribe_any` / `type`）允许插件观察和修改 `Property<T>` 实例，而无需共享具体的 `T` 类型。`aria::Property<T>` 继承自 `aria::IProperty` 并实现了所有四个虚函数；每次访问的代价是一个虚函数调用和一次 `std::any` 的转换。

成本数值（Apple Silicon，-O3，单线程 `bench_iproperty`）：

| 操作 | ns/op |
| ---------------------------------------- | ------- |
| `Property<int>::peek()` | ~0.3 |
| `Property<int>::get()` | ~1.4 |
| `IProperty::get_any() + any_cast<int>` | ~6.0 |
| `Property<int>::set(i)` | ~180 |
| `IProperty::set_any(any{i})` | ~187 |

类型擦除在获取/设置可复制的负载时，相比模板路径会增加约5-7纳秒（对于可复制的负载，如int类型，可放入`std::any`的栈缓冲区SBO中）。较大的负载类型在`std::any`超出其SBO时需要额外的堆分配。无论如何，在宿主模块内部的热点路径中，仍应优先使用模板直接方式；插件/远程过程调用/实时绑定的边界才是支付类型擦除代价的合适位置。

一个跨动态库的烟雾测试（加载一个插件并在主机上对其 `IProperty*` 进行操作）**并未**随今天一同发布。它依赖于一个真实的插件驱动程序出现 —— 没有这个，构建必要的 CI 矩阵以验证 libc++ ↔ libstdc++ ABI 一致性将只是成本而无收益。目前该接口在单个二进制文件中已完全可用；跨动态库功能将在有真实需求时推出。

头文件位于 `modules/core/include/aria/i_property.hpp`；实现内联在 `modules/core/include/aria/reactive/property.hpp`；基准测试为 `benchmark/bench_iproperty.cpp`；测试文件为 `modules/core/tests/test_i_property.cpp`。

## 协程竞速模型

`aria-async` 提供了多个可等待的组合器，用于从多个信号发送路径中解析父协程：

| Combinator | Signallers |
| --- | --- |
| `with_timeout(..., OnTimeout::Cancel)` | 内协程（协作式；期限仅翻转令牌） |
| `with_timeout(..., OnTimeout::Fail)` | 内协程 **vs** 截止时间定时器 |
| `when_any(...)` | N个输入任务，先到先得 |
| `when_any_cancellable(...)` | N个工厂接收令牌；胜者取消失败者 |

所有竞态风格的组合子共享一个基本原语 —— `detail::RaceSlot<R>` 在 `modules/async/include/aria/async/detail/race_slot.hpp` 中定义 —— 以及一个 **两阶段发布协议**（在同行评审发现原始单原子设计中存在发布竞态后进行了强化）：

1. **第一阶段 —— 声明（写入者-资源CAS）。** 每个通知者调用 `slot.try_claim(code)`；CAS的目标是一个私有的 `claimed_` 原子变量，父线程从未观察过。只有第一个翻转该变量的通知者获得写入权限。后续的通知者将静默丢弃。
2. **第二阶段 —— 写入然后发布（仅胜者，有序）。** 胜者填充 `slot.result`（一个 `std::variant<monostate, value, exception_ptr>`）和 `slot.winner_index`，**然后** 调用 `slot.publish(code)`，该函数将相同的 code 以释放存储的方式写入父线程观察的 `winner_` 原子变量。父线程的 `await_ready` / `await_suspend` 以获取加载的方式读取 `winner_`；观察到非零值会与释放存储同步，并保证 `result` 已完全写入。
3. **第三阶段 — 恢复（mu_-序列化句柄传递）。** 获胜者最终调用 `notify_winner_resume()`，在 `mu_` 下读取 `parent_handle` 并恢复（如果父节点尚未存储其句柄则不执行任何操作——父节点的 `await_suspend` 尾部会在 `mu_` 下重新检查 `winner_` 并跳过挂起）。

为什么需要两个原子变量？旧协议先记录胜出者，再写入 `result`。父协程通过不获取 `mu_` 的 `await_ready()` 看到 `winner_ != 0` 后，可能立刻进入 `await_resume()`，读取尚未发布的 `result`，导致未定义行为。现在分为两步：先在内部争取唯一写入权；写完结果后再以 release 语义发布胜出者，由父协程以 acquire 语义读取。这样既消除了竞态窗口，也不改变公开的等待器接口。

`mu_` 不对结果发布进行序列化 —— 这由 `winner_` 上的 acquire/release 处理。`mu_` 序列化了相互独立的句柄交接竞态，因此恰好有一个 {publisher.resume, parent.skip-suspend} 会被触发。

`await_suspend` 在重新检查 `winner_` 下的 `mu_` 并发现槽位已被发布时返回 `false`（跳过挂起）。这是标准 C++ 协程协议中用于“工作已完成；不要挂起我”的退出机制。

### `when_all` 不是竞速类

`when_all` 等待所有输入完成且不包含胜者 CAS。其 `await_suspend` 通过一个原子操作（`detail::WhenAllParentHandle`，一个 `std::atomic<void*>`，使用 release-store / acquire-load）发布父句柄，该操作在启动任何驱动之前执行。驱动仅在 `remaining_` 原子计数器减至零后才加载该句柄，因此即使是一个同步完成的单任务 `when_all(...)` 也会观察到已发布的句柄。由于句柄现在存在于原子变量中，该传递过程在 TSan 下是干净的，其正确性不再依赖于 `await_suspend` 两个部分的顺序——store-before-spawn 的顺序仅作为优化保留。

### 这个基本操作并未解决的问题

* **非协作的内部工作在 `OnTimeout::Fail` 中**。定时器获胜后，内部协程会继续在分离状态下运行。RaceSlot 保证父协程被及时解除阻塞且延迟的内部结果不会被传递，但它无法终止一个不合作的内部协程——这是内部工作的根本协作属性。
* **`OnTimeout::Cancel` + 无令牌工厂是只读观察模式。** 当工厂不接受 `CancellationToken` 时，定时器没有通道可以要求内部工作停止。结合默认的 `OnTimeout::Cancel`，截止时间只能在内部工作自然完成后观察其结果，并将其重新标记为 `TimeoutError` —— 调用者无法获得超时提示。对于真正的快速失败截止时间，要么传递一个接受令牌的工厂（以便内部工作可以协作地展开），要么使用 `OnTimeout::Fail`。这种组合作为有意的“尽力观察”模式保留，并在 `aria/async/timeout.hpp` 顶部有文档说明。
* **`when_all` 父句柄传递** 现在是原子操作（使用 `detail::WhenAllParentHandle` 中的 `std::atomic<void*>`，采用释放存储/获取加载），因此 `when_all` 是 TSan 清洁的，并且是 TSan 压力测试的候选者。原子操作强制执行了排序不变量，而非通过程序逻辑语句顺序。

### 依赖跟踪

竞态模型通过一个共享的 `RaceSlot<R>` 原子操作以及上述描述的两阶段发布协议实现。所有竞态风格的 awaiter `await_suspend` 路径均被检查以避免发布窗口危险，并通过 `test_race_slot_publish` 和 TSan 压力测试框架进行覆盖。
