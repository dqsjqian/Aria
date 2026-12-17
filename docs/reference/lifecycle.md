# 生命周期与线程模型

> 本文件是框架关于**生命周期和线程**的权威参考文档。当任何 API 注释中提到 "see the lifecycle doc" 时，均指本文件。该文档沿两个维度进行划分：
> - **线程契约**：哪些线程可以调用哪些函数，哪些操作跨线程，以及合法的跨线程路径。
> - **生命周期契约**：对象构造/销毁顺序、订阅解除时机以及回调可见性边界。
>
> 每个契约项都有一个**唯一编号**（`L-N`），用于在代码、测试和CHANGELOG中引用。 "MUST / MUST NOT / MAY" 的表述遵循 RFC 2119 的惯例。

---

## 0. 概述

Aria 的并发模型只有一个承重轴：**反应图被绑定到一个单独的线程**；其他所有子系统都通过显式的协议与图线程进行交互。

```
                ┌──────────────────────────────┐
worker thread   │   ThreadPool / IO / etc.     │
                └────────────┬─────────────────┘
                             │ co_await schedule_on(ui)
                             ▼
                ┌──────────────────────────────┐
graph thread    │   reactive::Graph (single)   │
(= UI thread)   │   Property / Computed /      │
                │   Effect / Binding / feature      │
                │   ObservableList writes      │  <- core converges here
                │   AsyncCommand Property write │
                └────────────┬─────────────────┘
                             │ post / post_after
                             ▼
                ┌──────────────────────────────┐
delayed timer   │   IDelayedScheduler (UI/VT)  │
                └──────────────────────────────┘
```

任何违反此模型的情况均列于 "Anti-patterns" 部分。任何用户代码若发现自己处于 anti-pattern 的位置，则 **违反了契约**；框架不保证其行为是明确的。

---

## 1. 线程契约

### L-1: 图形线程亲和性

`reactive::Graph` 是进程范围内的单例。**`Graph` 实例上的每个公开方法都必须在同一个线程中调用。** 该线程称为 **graph thread**，由第一个调用公开方法的线程隐式选择，之后的所有调用都必须来自同一个线程。

`Graph::assert_on_graph_thread()` 在调试构建中通过 `assert` 检查；发布构建无额外开销。

**作用域**：下面的所有操作都是图线程操作：
- `Property<T>::set / operator= / mutate`
- `Property<T>::get / peek`（读取操作不会失败，但 `tracker` 是图线程绑定的）
- `Property<T>::on_changed / bind / observe`
- `Computed<T>` 的构造、读取和订阅操作。
- `Effect` 的构造和析构
- `reactive::batch / untracked / BatchScope / UntrackedScope`
- `Subscription` 句柄的销毁，其背后由 Reaction 节点支持（通过 Property/Computed 返回的订阅；其销毁会影响图结构，因此被视为图线程操作）

**反例**：从工作线程调用 `prop.set(x)`。**合法路径**：在工作线程准备数据，然后通过 `co_await schedule_on(ui_executor)` 跳转到依赖图线程，并在该线程上写入 Property。

### L-2: 唯一合法的跨线程路径

从另一个线程触发图变异的唯一合法路径是：**通过任何 `aria::IScheduler::schedule`**（包括 `IDispatcher::post` / `IExecutor::post` 的别名）向图线程发布回调，并在该回调在图线程上恢复执行时调用图 API。

`AsyncCommand` 和 `BindingEngine`（`SmartMarshal` / `AlwaysPost` 策略）内部处理了此路径 —— 在协程中 `prop = result;` 可在无需手动 `post` 的情况下工作，前提是之前的 `co_await schedule_on(ui)` 已完成。

### L-3: reactive Graph 和 `abi::Signal` 使用不同的线程模型

| Subsystem | 线程模型 | Lock |
| --- | --- | --- |
| `reactive::Graph`（属性 / 计算值 / 副作用） | 单线程（图线程） | 无 |
| `abi::SignalErased`（ObservableList、Command::can_execute、EventBus、IView::on_destroy） | 多线程安全 | `std::mutex`（快照后在发出时释放） |
| `ObservableList<T>` 的结构性突变 | 多线程安全 | `std::shared_mutex` |
| `IDispatcher` / `IExecutor` / `IDelayedScheduler`（所有均为 `IScheduler`） | 多线程安全 | 内部实现 |

**影响**：
- 响应式子系统不需要用户侧的锁，但用户 **MUST** 确保所有调用都在 graph 线程上进行。
- `Signal` / `ObservableList` / `EventBus` 可跨线程调用，但 **最终将值写入 Property 的操作必须在 graph 线程上执行**（参见 L-1）。

### L-4: BindingEngine 有三种分发策略

`BindingEngine` 提供三种 Feature→View 路由策略。**默认为 `Direct`**（内联，假设 graph 和 UI 共享一个线程）。生产环境推荐使用 `SmartMarshal`：

| 策略 | 行为 | 使用场景 |
| --- | --- | --- |
| `Direct` | 内联调用，假设 emit 已在 UI 线程上执行 | 纯单线程；测试 |
| `SmartMarshal` | 如果 `dispatcher.is_main_thread()` 为 true，则内联 if，否则将 `post` 到主线程。 | 生产环境；与一个工作线程池共存 |
| `AlwaysPost` | 始终将任务 `post` 到调度器。 | 测试需要确定性的“emit→post→update”顺序 |

**View→feature 使用相同的策略**，包括标量、转换文本和命令回调。HTTP回调起源于工作线程，因此请使用 `SmartMarshal` 或 `AlwaysPost` 配置一个真实的图线程分发器。借用的文本在发布前会被复制。每个视图的弱令牌在清除、视图替换/销毁或引擎销毁后会丢弃队列中的工作。绑定的设置和销毁仍属于图所属线程；令牌并不拥有模型/视图。

### L-5: 异步命令写回线程契约

`AsyncCommand` 必须将其 `ui` 参数设为一个图安全的执行器（`is_safe_graph_executor_v` 在编译时进行检查）；其内部 coroutine 模板如下：

```
schedule_on(ui)  ->  schedule_on(worker)  ->  user action  ->  schedule_on(ui)  ->  write Property
```

**最终的 `schedule_on(ui)` 是命令属性写回的契约保证。** 如果用户在工作者线程不是内联时传递 `InlineExecutor` 作为 `ui`，编译时的 `static_assert` 和运行时的 `check_executor_safety_runtime` 都会拒绝该操作。

### L-5b: 启动顺序 — 执行器和定时器在视图模型之前启动

**平台执行器和延迟调度器必须在任何拥有 `AsyncCommand` 的视图模型被构造之前安装。**

`AsyncCommand` 在其构造函数中验证其执行器，而不是在首次执行时。在真实主线程 `IExecutor` 存在之前构造拥有一个的视图模型因此在构造时抛出 `std::invalid_argument` 异常：

> `AsyncCommand: cannot use InlineExecutor as the graph-thread executor when worker runs on a different thread. Remedy: install a real main-thread executor BEFORE constructing this view model …`

正确的宿主启动顺序：

1. 创建平台调度器（`QtDispatcher`, `SimpleDispatcher`, …）。
2. 为异步层包装它 — `aria::runtime::DispatcherExecutor` 实现 `IExecutor`，`aria::runtime::DispatcherScheduler` 实现 `IDelayedScheduler`（两者均在 `aria/runtime/dispatcher_executor.hpp` 中）；
3. 构造视图模型，并传入这些执行器。
4. 构建视图并进行绑定。

```cpp
// Order of member declaration = order of construction in the host shell.
std::shared_ptr<QtDispatcher> dispatcher;   // 1  platform dispatcher
runtime::DispatcherExecutor   ui_exec;      // 2  IExecutor  view of it
runtime::DispatcherScheduler  delay;        // 2  IDelayedScheduler view of it
async::ThreadPoolExecutor     worker;

// 3  view models — constructed only after the executors above exist
vm_login  = std::make_shared<LoginVm>(ui_exec, worker);   // owns AsyncCommand
vm_search = std::make_shared<SearchVm>(delay);            // owns debounce

// 4  views + bindings
auto* view = build_view(*vm_login, engine);
```

在测试和控制台应用程序中，`MainThreadExecutor` 扮演步骤 2 的角色 —— 它已经是 `GraphSafe | MainThread | Pumpable`。

Aria 声明了此顺序契约；宿主负责强制执行。故意不提供引导/协调器类：真实应用的启动序列还需涵盖模块加载和视图注册，而这些Aria并不拥有。

### L-6: IScheduler / IDelayedScheduler 时间契约

框架中的每个调度器抽象都虚继承自 `aria::IScheduler`。

```
IScheduler
  ├─ caps()              -> SchedulerCaps                  // capability bitmask
  ├─ schedule(fn)        -> void                            // Caps::Post
  ├─ schedule_after(...) -> void  (default throws)            // Caps::Delay
  └─ is_main_thread()    -> bool  (default false)             // Caps::MainThread
```

调用者在一行中检查能力：`if (has_caps(s, SchedulerCaps::Delay)) ...`。当降级不可接受时，`require_caps(s, ..., "context")` 抛出 `unsupported_capability`。具体能力集：

| Concrete | caps() |
| --- | --- |
| `InlineExecutor` | `Post \| GraphSafe \| WorkerSafe` |
| `ThreadPoolExecutor` | `Post \| WorkerSafe \| Autonomous` |
| `MainThreadExecutor` | `Post \| GraphSafe \| WorkerSafe \| MainThread \| Pumpable` |
| `VirtualTimeExecutor` | `Post \| Delay \| GraphSafe \| WorkerSafe \| Pumpable` |
| `SimpleDispatcher` | `Post \| Delay \| MainThread \| Pumpable` |
| `QtDispatcher` | `Post \| Delay \| MainThread \| Autonomous` |

`IDelayedScheduler::post_after(delay, fn)`（`schedule_after` 的别名）保证：
- `fn` 在 `now < dispatch_time + delay` 期间不会被调用。
- `fn` 在 `delay` 超时后 **尽可能快地** 被调用，但 **不一定是立即** —— 实现可以合并相邻的定时器。
- 在 `SimpleDispatcher` 下，`fn` 在拥有该分发器的线程上运行；调用者必须确保该线程是图线程（或在 `fn` 内部将任务 `post` 到图线程）。
- 在 `VirtualTimeExecutor` 中，时间通过 `advance_by` / `run_until_idle` 显式推进；`fn` 在调用 `advance_by` 的线程上同步执行。

---

## 2. 生命周期契约

### L-10: 订阅销毁语义

`aria::Subscription` 是统一的 RAII 解除绑定句柄：**不可复制，仅可移动**。

- 销毁（或 `release()`）会**恰好一次**触发分离。
- "Detach" 在两个后端中有不同的含义：
  - **Reactive-backed**（来自 `Property::on_changed` / `Computed::bind` / `Effect`）：销毁会释放 `ReactionNode`；该节点的析构函数调用 `clear_sources()` 来断开上游边。
  - **Signal-backed**（来自 `TypedSignal::connect` / `IView::on_destroy` / `ObservableList::observe`）：销毁时会调用一个 `disconnect-via-weak` 回调，将槽函数从信号的条目列表中移除。

### L-11: reactive-backed Subscription 销毁 MUST 在 graph 线程上执行

一个反应支持的 `Subscription` 拥有 `std::shared_ptr<ReactionNode>`。释放该节点会触发 `Node::~Node` → `clear_sources()` → `detach_edge`，这些操作均为图操作（L-1 适用）。

因此：由反应性子系统返回的订阅（包括通过 `Effect::into_subscription()` 移动出的订阅）**必须**在 graph 线程上销毁。

调试构建会在反应构造时检查图所属者，并在销毁前断开边。工作线程可通过向所属者发送释放请求来请求取消；它自身不得执行最终释放。`fuzz_reactive_reentrant_set.cpp`中的L-11压力用例验证了属性、计算和效果订阅的交接过程。发布构建不会自动整理清理。

信号支持的 `Subscription` 销毁操作受到锁保护且多线程安全。

### L-12: SubscriptionBag 销毁顺序

`SubscriptionBag` 明确按插入逆序断开句柄连接；这不依赖标准库 vector 的销毁顺序。影响：
- 后来添加的 Subscription 会先解除绑定。
- 如果用户需要“在分离 B 之前分离 A”，则通过 `+=` 的顺序来表达。

### L-13: 在发出（emit）期间取消订阅（unsubscribing）是允许的。

每个由 `abi::SignalErased` 支持的 emit（`ObservableList`、`EventBus`、`Command::can_execute_changed`、`IView::on_destroy`、`TypedSignal`）均使用 **snapshot-then-invoke**。

```
emit:
  snapshot = entries.copy()    // under mutex
  release mutex
  for slot in snapshot:
    if slot.active: slot.invoke(args)
```

注意事项：
- 如果一个断开的槽尚未开始其回调，则会被跳过。另一个线程上正在执行的回调可能会完成。
- 在本次发送**期间**新注册的槽**不会**被本次发送调用。
- 在槽回调中 `release()` 自己的 Subscription 是 **安全且常见的**。
- 在槽回调中**安全**地 `release()` 其他人的 Subscription 是允许的（同时也会跳过当前 emit 中后续的回调）。

**响应式后端有所不同**：图通过 `pending_` 按拓扑顺序进行处理。参见 L-20。

### L-14: 在 emit 内部递归发出同一信号

允许，但用户必须避免无限递归。`emit` 不持有锁；递归发射只是另一种快照后再调用。

### L-15: 在发出信号期间销毁该信号本身

`abi::SignalErased` 通过 `shared_ptr` 保存其控制块；在发出信号时，快照保持对条目引用的所有权。销毁信号会使得所有连接失效，因此后续回调会被跳过，而正在执行的回调则会保留其存储，直到返回。捕获的析构函数在信号锁之外运行。

当控制块已消失时，`disconnect_via_weak` 是一个无操作。

### L-16：一个响应式节点的析构函数必须断开每条边的连接。

内置节点析构函数在销毁其成员之前调用 `retire_()`。退休操作会失效已排队/工作/跟踪句柄，并在后备存储仍有效时断开所有输入和输出边。基类 `Node` 析构函数安全地重复退休操作作为后备方案。自定义子类（包含边存储或用户拥有的捕获）必须在析构函数入口处进行退休操作。

### L-17: 当一个 Computed 释放动态依赖时

`AutoComputed` / `AutoReactionNode` 在保留原有依赖集的同时，使用一个新的 TrackerScope 收集读取操作。在用户回调成功后，它们将旧的边替换为新的依赖。因此，抛出异常的回调会保留之前的边，并可在下次源变化时重试。

注意事项：
- "幽灵订阅"无法存在 —— 任何在最近一次重新计算中未被读取的上游节点将不再被视为上游。
- "动态依赖"（条件读取）正常工作：在分支翻转后，旧分支的源会自动断开连接。
- 未被 `dep` 在重新计算过程中触及的源文件不再被视为上游，即使它们之前是。

**反例**：在 recompute 体内捕获一个源的引用，并在 recompute 返回后读取它——这种读取会注册到外层跟踪器（如果存在的话），而不是当前的 Computed。

### L-18: 效果在构造时立即 eager 运行一次

`Effect::Effect(Fn)` 会立即调用 `fn` 一次以收集初始依赖集（与 MobX `autorun` 和 SolidJS `createEffect` 一致）。如果 `fn` 在第一次运行时抛出，`Effect` 的构造函数会抛出异常 —— 节点已构造但未赋值给 `Effect::node_`，因此不会留下孤立节点。

### L-19：Property::on_changed 不通知初始值，Property::bind 会通知

| API | 首次触发行为 | Subsequent |
| --- | --- | --- |
| `prop.on_changed(fn)` | 不调用 `fn` | 在每次实际变化时调用 `fn` |
| `prop.bind(fn)` | 同步调用一次 `fn(value)` | 与 on_changed 相同 |
| `prop.observe(fn)` | 不调用 | 在每次变化时调用 `fn(old, new)` |
| `Computed::on_changed(fn)` | 不调用（通过一个“已初始化”标志抑制调用） | 在计算值实际发生变化时调用 `fn` |
| `Computed::bind(fn)` | 同步调用 `fn(get())` 一次（在依赖图内部） | 与 on_changed 相同 |

**注意**：`Computed::bind` 的初始调用发生在图内部，但**不会自动封装在批次中** —— 如果用户在初始绑定内触发 `prop.set` 链，他们必须自行使用 `batch` 包裹。

### L-20: 订阅在响应式刷新期间的时机

`Graph::flush` 是非重入的：一旦开始刷新，`flushing_ = true`。在刷新过程中，`Property::set` 不会触发另一次刷新；更改会被放入当前刷新的下一轮 `pending_` 中。

注意事项：
- 在 `Effect` 体或 `Computed::recompute` 体中使用 `prop.set` 是 **允许的** —— 它会在下一轮被处理。
- 对一个 Effect 自己的 source 的写入不会递归地调用正在运行的 Effect。其 `Computing` 状态防止重新着色，并且其依赖项会被 reconcile 到 body 执行完毕时看到的版本。之前的边直到一个成功的 body 完成前仍会保持连接，因此抛出的回调不会使它们的订阅失效。
- 长的前向级联可能超过100轮。在前100轮之后，若出现100轮连续没有新节点身份，或者达到绝对上限4,096轮，则会引发一个`CircularDependencyError`，包含仍待处理的节点名称（最多16个）。此安全机制针对**真实的多节点循环**（A写B，B写C，C写A）——而非自设循环。
- 在批处理或刷新期间释放一个响应式订阅，会使其排队的引用失效。该退休节点之后的回调将被跳过。正在执行的反应可以释放自身，Effect 可以在其主体中调用 `stop()`：活跃的调用保留其节点并完成捕获，随后在后续调用前断开连接。
- 队列项、拉取工作列表和跟踪读取使用非拥有生命周期句柄。节点在其派生成员被销毁之前会使其失效；这不会延长调用者拥有的 Properties 或 Computeds 的生命周期。如同普通的 C++ 值对象一样，调用者在直接调用其自身成员函数时必须保持 Property 或 Computed 的存活。
- 在迭代祖先遍历和递归计算过程中检测到未解析的依赖环。一个环无法无限扩展工作列表。

### L-21: 属性写入操作受等值门控（equality-gated）约束

`Property<T>::set(v)` 在 `value_ == v` 时是无操作的：无版本更新，无颜色推送，无通知。后果包括：
- Idempotent writes 是零成本的。
- 当用户的`T`没有定义严格的`operator==`时，才会出现“看起来未改变但仍然触发”的问题。P0-δ将“PropertyValue必须是EqualityComparable”编码到概念中。

`mutate(fn)` 不执行相等性检查 —— 它始终触发。专为容器类型 Properties 设计。

### L-22: 计算缓存与基于版本的跳过

`Computed<T>::recompute()` 在新值等于缓存值时不增加 `version_`，下游观察者不会被通知。`Graph::pull` 的 MaybeDirty 快速路径：当“每个上游的 `observed_version == source.version()`”时，标记为 Clean 而不调用 recompute。这是实现无故障图的关键。

---

## 3. 子系统契约

### L-30: 属性 → 可观察列表嵌套订阅

`ObservableList<T>` 会在 `T` 满足 `t.on_changed(fn)` 时自动为每个元素安装订阅。**安装步骤发生在写锁释放之后** —— 因此如果 `T` 是一个 `Property`（其 `bind` 风格语义在订阅时同步触发一次），那么调用 `index_of_raw_`（该函数需要 `shared_lock`）的回调将**不会与刚刚释放的写锁死锁**。

**这是列表响应式互操作的承重不变量。** 任何对 `ObservableList` 的未来更改都必须保持 "在写锁之外安装订阅" 的规则。

### L-30.1: 列出选择器和依赖图线程

删除谓词和协调键回调在写入器序列化下运行，但不持有结构互斥锁。它们可以调用 `at`、`size` 或 `index_of`。它们不得对同一列表进行结构性编辑；此类调用会抛出 `std::logic_error`。观察者回调仍支持递归编辑。普通值的结构性编辑是线程安全的；项订阅和观察者代码在调用线程上运行。如果它们与反应图交互，请使用其所属线程。

### L-31: ObservableList 发出排序顺序

`Insert` / `Remove` / `Replace` / `Move` / `Reset` / `ItemChanged` 使用拥有事件协议，在 [list-diff-contract.md](list-diff-contract.md) 中定义。列表扇出是串行化的：嵌套的修改遵循当前批次和扇出，使用增量镜像坐标并保留项/快照负载。订阅取消遵循 L-13。对于批量操作如 `insert_range` / `remove_range` / `remove_all`，会发出多个单元素事件；每个索引属于接收者的增量重放镜像。生产者可能已经包含批次的最终状态。

**反例模式**：观察者在接收到 `Insert(idx=2)` 时假设 "列表大小 = idx + 1" — 错误，列表可能已经更大。

### L-31.5: 所有回调的拥有者列表必须为零分配

五种派生列表拥有的回调类型（`FilteredList<T>::Predicate` / `SortedList<T>::Comparator` / `MappedList<S,T>::Mapper` / `DistinctList<T,K>::KeyOf` / `GroupedList<T,K>::KeyOf`）均使用 `aria::inplace_function<…, 32>`；**容量溢出是编译时 `static_assert`**。"派生列表热路径回调从不触发 malloc" 的性质是类型系统强制保证的，而非文档承诺。

**契约**：
1. 这些回调的 lambda 捕获总大小必须 ≤ 32 字节，对齐度 ≤ `alignof(max_align_t)`。常见的捕获形式（如 `[this]` / `[a,b,c]` / `[&,n]`）均可满足。如果工作负载需要更多捕获，可以采用以下方式：(a) 将状态封装在 `shared_ptr` 中并捕获该指针，或 (b) 在业务端定义一个使用更大 `inplace_function<…, M>` 的自定义衍生列表。
2. 此处的 `static_assert` 失败是契约违反，而非错误。我们不会通过 `std::function` 绕过它，也不会通过“提升默认 32”来掩盖个别违规行为。
3. `inplace_function` 要求在构造时目标是可复制构造的。其复制和移动操作会传播目标异常。仅可移动的目标会在构造时立即被拒绝，而不是在后续复制时失败。
4. `function_ref` 不适用于所属线程。如果有人不小心将 `function_ref` 用作派生列表的存储字段，请参阅 [api-style.md](api-style.md) 中的“热路径可调用契约”部分，并切换回 `inplace_function`。

### L-31.6: 统一的回调失败报告（回调边界）

每个框架内部的“必须保持 `noexcept` 但调用用户回调”的边界（`ThreadPoolExecutor::worker_loop_` / `MainThreadExecutor::drain` / `MainThreadExecutor::run_one` / `SimpleDispatcher::pump` / `SimpleDispatcher::run_one` / `VirtualTimeExecutor::advance` / `VirtualTimeExecutor::run_until_idle` / `aria::abi::SlotErased::invoke` 的 trampoline / async detached path）均通过 `aria::report_callback_failure(category, std::current_exception())` 进行处理 — **不再使用裸 `catch (...) { /* swallow */ }`**。

**契约**：
1. **不会抛出异常**：`report_callback_failure` 本身是 `noexcept`；如果接收器抛出异常，框架将回退到 stderr。"框架内部 `noexcept` 边界永远不会调用 `std::terminate`" 的承诺在此得到保障。
2. **一个物理槽位贯穿 SHARED 模块**：接收器的存储和 abi 槽位钩子位于 `libaria_abi`（单个 TU，强定义），通过 `ARIA_ABI_API` 导出；可执行文件和每个 SHARED 库（`libaria_runtime.dylib` / `libaria_binding.dylib` / `libaria_qt6.dylib` / ...）共享同一个物理槽位。无法出现“每个 DSO 一个内联静态”的重复问题。
3. **分层**：ABI 层不能反向依赖于 `core`。`SlotInvokeFailureHook`（`<aria/abi/slot_factory.hpp>`）是 ABI 提供的注入点，通过 `aria::runtime::install_default_diagnostics()` 在启动时桥接到 `aria::report_callback_failure("abi.slot.invoke", …)`。分层和跨动态库一致性均成立。
4. **启动幂等性**：第二次调用 `install_default_diagnostics()` 返回 `false`（已安装；无操作）。`uninstall_default_diagnostics()` 恢复首次安装前的 sink/hook 配置（通常为 `nullptr`，stderr 回退）。
5. **异步双播发**：遗留的 `aria::async::set_error_sink` / `report_async_error` API 保留，但通过 `report_callback_failure(category="async", message)` 进行路由。因此：仅安装核心接收器的宿主也会观察到异步错误；仅安装异步接收器的宿主保持历史行为；同时安装两者时，两个接口都会接收到事件。
6. **命名规范**: 使用点分形式 `module.subsystem.action`（如 `executor.thread_pool.worker` / `runtime.simple_dispatcher.pump` / `abi.slot.invoke` / `async`）。新边界必须遵循此约定，否则主机端基于前缀的日志路由将失效。

**反模式**：
- 添加一个新的内部 `try { fn(); } catch (...) {}` 且不报告 —— 会破坏可观测性，且 CI 会通过 grep 搜索此类代码（参见 `lints/`）。
- 包含来自 abi 层的核心头文件以直接调用 `report_callback_failure` —— 破坏了分层结构；构建失败。

> **Future**: 如果宿主希望在接收器中增加源代码行 / 线程 ID / 堆栈捕获信息，它可以无需触碰任何边界就替换接收器。这就是统一通道的实际价值 —— **所有报告路径都收敛到一个接收器**。

### L-32: BindingEngine 视图销毁路径

当视图被销毁时：`IView::~IView` → `fire_destroy_()` → `destroy_signal_.emit()`。信号在 `IView` 基类析构函数开始时触发；处理程序不得访问派生类的状态（派生部分已经析构完毕）。

`BindingEngine` 订阅了 `bucket_for_(view)` 的 `on_destroy` 事件。
1. 清除 `per_view_[view]` 桶（释放与该视图绑定的所有订阅）。
2. `view_alive_.erase(view_ptr)` 使 alive-sentinel 引用计数降至零，因此 `AliveToken::expired() == true`。
3. `per_view_.erase(view_ptr)`.

**含义**：在 `dispatcher.post(fn)` 和 `fn` 实际执行之间，视图可能会死亡。`fn` 检查 `alive_token.expired()` 并静默地被丢弃。

**强烈推荐（非强制）**：原生适配器应在原生句柄释放时**主动调用** `fire_destroy_()`。`IView::~IView` 的备用触发机制太晚了——派生状态已经不存在了。

### L-33: 绑定引擎与视图销毁顺序

- 引擎先销毁：`engine_holders_` 的销毁 → 所有 `on_destroy` 订阅释放 → 即使视图之后销毁，我们的处理程序也不会触发。`per_view_` 的销毁会释放每个桶。
- 视图先销毁：见 L-32。
- 并发销毁跨线程：**不允许**。Aria UI 子系统是单线程的；引擎和视图在同一个 UI 线程上销毁。

### L-32.5: 转换器失败语义（不再静默零值）

`aria::binding::Converter<T,U>` 的 View → Model 通道过去使用的是 "`std::stoi/stod` 抛出异常 → `catch(...)` → 返回 `T{}`"，这会在输入无效时静默地将 `0` / `0.0` 写入特性，业务代码无法区分 "用户输入了 0" 和 "输入无效"。Sprint4-#1 将其升级为一个可观测的、不破坏数据的契约：

1. **新增非抛出通道 `try_to_model`**：字段类型为 `std::function<std::optional<T>(const U&)>`；`std::nullopt` 表示“无法解析”。内置转换器（`int_to_string` / `double_to_string` / `bool_to_yes_no` / `identity_string`）均填充此字段。
2. **严格 `to_model`**: `std::stoi(s, &consumed)` / `std::stod(s, &consumed)` 后接断言 `consumed == s.size()` — `"12abc"` 现在被视为无效输入而非 `12`。失败时将 **抛出 `aria::binding::ConversionError`**（继承自 `std::runtime_error`）；不再返回 0。
3. **宿主端契约**：适配器的 `on_text_changed` 回调内部的 `BindingEngine::bind_text_converted`：
   - 若 `try_to_model` 返回 `nullopt`，**完全跳过 `prop.set(...)`** 并通过 `aria::report_callback_failure("binding.converter", nullptr, "converter.try_to_model rejected input")` 报告。
   - 如果 `try_to_model` 为空，则回退到将 `to_model` 包裹在 `try { … } catch (...) { aria::report_callback_failure( "binding.converter", std::current_exception()); }` 中。无论用户转换器抛出什么异常都会被吞掉但**会被记录**。
4. **不变量**：
   - **模型永远不会被错误的默认值污染**：在输入无效时，该特性会保持之前的值；用户界面会继续显示用户输入的无效文本，直到适配器将其覆盖（或特性逻辑触发一次新的 `to_view` 推送）。
   - **绝不沉默**：每个不良输入事件都会在宿主的接收器中留下一个 `binding.converter` 记录。测试和生产环境的诊断信息使用同一种语言。
   - **向后兼容**：旧版 `c.to_view(x)` / `c.to_model(s)` 调用者继续正常工作；`to_model` 仅将 "无效输入返回 0" 升级为 "抛出 `ConversionError`"，且该异常不会逃逸出引擎。
5. **物理证据**：在 `modules/binding/include/aria/binding/converter.hpp` 中使用 `grep -E "return 0;|return 0\.0;|catch \(\.\.\.\) \{ return"` 必须没有匹配项 —— 这是一个硬性 CI 检查。

### L-34: 特性销毁顺序

`Feature` 保持原始 3.x 类型标识。在基础析构函数中：
1. **销毁钩子按后进先出顺序触发**（最近添加的最先触发）；抛出异常的钩子通过回调失败接收器报告。
2. 实现释放其子节点，然后释放订阅集合。

两者在钩子期间都处于活动状态，但派生成员已经不存在。在基类销毁钩子中，绝不要通过引用捕获这些成员。在销毁该状态之前，取消并等待那些涉及派生状态的工作。

### L-35: 特性作用域取消时机

`FeatureScope::attach(feature)` 注册一个基类销毁钩子，保留作用域状态，而非派生特性。作用域析构函数和钩子共享一个一次性关闭路径。第一个运行的会请求取消并等待最多五秒直到飞行计数达到零，另一个则不重复等待。取消回调在取消线程上同步运行；超时信息报告至异步错误接收器。

注意事项：
- 一个基础的销毁钩子仍可以使用其捕获的作用域状态，而不是已销毁的派生特性成员（L-34）。在释放该状态之前，取消借用派生状态的工作。
- 一个在工作线程上取消的分离协程会看到其包装器运行最终的`inflight--`，唤醒条件变量，并解除销毁线程的`cancel_and_join()`阻塞。当特性析构函数返回时，该作用域下创建的每个协程要么已经退出，要么通过异步错误接收器记录为泄漏——没有协程会静默地超出特性的生命周期。
- 一个在执行器队列中停放的协程（`co_await schedule_on(ui)`）在UI线程上销毁该特性时不需要该队列来运行：在该线程上进行取消（或`cancel_and_join`）会立即恢复该协程，并抛出`OperationCancelled`异常。因此，一个在UI线程上销毁的特性既不会阻塞在其自身的UI队列上，也不会在销毁后被恢复。跳转的延续始终在其目标执行器线程上运行：来自其他线程的取消会使跳转保持排队状态，直到UI线程完成或处理完毕。
- 5秒超时仅在用户未能通过 `throw_if_cancelled` / `co_await tok` 探测且使用不可取消的 await 时触发。这是用户契约的违反；框架的安全机制是“报告并不要阻塞进程退出”。

### L-36: 协程作用域结构化并发契约

`CoroutineScope` 现在是一个 **真正的结构化并发原语**，不再是它以前作为的轻量级“启动即忘”包装器。契约：

1. **Accounting**: `launch(factory)` / `launch_simple(task)` 包裹每个协程；包装器在进入时执行 `inflight++`，在退出时执行 `inflight--`，并通过条件变量通知等待者。`inflight_count()` 可从任意线程观察。
2. **三种等待路径**：
   - `cancel()`: 非阻塞，仅发送信号。
   - `cancel_and_join(timeout = 5s)`: 同步等待每个包装器退出；超时后调用 `report_async_error("CoroutineScope: dtor leaked N task(s) ...")`。
   - `co_await scope.join()` / `co_await scope.join_existing()`: 从另一个协程中协作等待，无超时（前者会先取消；后者不会）。
3. **错误汇流边界**：在包装器内部，`try { co_await body; } catch (OperationCancelled&) { /* expected, swallow */ } catch (std::exception& e) { report_async_error(...); } catch (...) { report_async_error(...); }`。`OperationCancelled` 是预期的路径，不会影响汇流；所有其他内容都会被汇流，而不是消失。
4. **强 join 在析构函数中**: `~CoroutineScope` 会自动调用 `cancel_and_join(5s)` —— 这是结构化并发“协程不能超出其作用域”的不变量的 C++ 实现。即使用户忘记调用 join，也不会有脱离作用域的协程溜走。
5. **父-子级联**：`CoroutineScope child{parent.token()};` — 当父作用域取消时，一个持有对子作用域状态的弱引用的回调会取消子作用域。如果子作用域先结束，该回调将安全地无操作（内部的 `CancellationSourceProxy` + `ProxyDetacher` 确保在父作用域取消到达时，子作用域的源要么存活，要么已被显式分离）。

6. **提示跳跃**：在作用域内等待的任务继承其令牌；`schedule_on` 在目标执行器线程上观察该令牌（参见 L-37 和异步指南）。若需在取消后进行清理跳跃，请传递 `CancellationToken::none()`，或使用 `try_schedule_on` 以获取 `false` 而不是异常。

`CancellationSource::cancel()` 自身的语义：
1. 将 CAS `cancelled_` 设置为 true；在竞态中，仅有一个胜者运行回调。
2. 在锁外按注册顺序串行调用回调。轮到某个 `CancellationCallback` 之前撤销它，就会跳过它；如果它正在另一线程运行，撤销操作会等它返回。通过 `on_cancel` 注册的回调无法撤销，会一直保留到取消，因此有期限的等待（超时、重试、子作用域和 `co_await tok`）使用 `CancellationCallback`。
3. `~CancellationSource` 会自动取消。移动赋值会在转移所有权前取消目标的先前状态，因此未完成的令牌和等待者不会被遗弃。自移动操作是无操作的。

> **`on_cancel` 在取消已发生时立即触发**：实现首先执行无锁的 `is_cancelled()` 检查，并在已取消时同步触发；即使取消发生在持有锁期间，重新检查并触发的路径也会捕获到。参见 `CancellationToken::on_cancel` 在 `cancellation.hpp` 中。这对于父子级联至关重要 —— 如果父级在子级注册前取消，子级会立即触发自身的取消，而不会错过。

### L-37: 异步命令取消传播

每次调用 `execute()` 都会创建一个用于本次调用的 `CancellationSource`，并将其注册到状态的 `invocation_sources` 列表中。
- AsyncCommand 销毁 → `state->cancel.cancel()` → 每个调用的协程令牌都会翻转。
- 在 `LatestOnly` 策略下，一个新的 `execute` 会触发 `cancel_all_in_flight()` 来取消所有待处理的调用。
- 协程在两个安全点调用 `throw_if_cancelled`（在 `schedule_on(ui)` 之后和 `schedule_on(worker)` 之后）。
- 在操作返回且调用重新回到UI执行器后，一个被取消或被取代的调用会报告Cancelled，并且不会写入`last_result`或`last_error`：在`LatestOnly`模式下，较早完成但较晚结束的搜索无法覆盖较新的结果。取消等待`co_execute`的作用域也会以相同方式报告，仍是在UI执行器上；`co_execute`永远不会抛出异常。

注意事项：
- 在 `AsyncCommand` 被销毁后，正在进行中的协程可能会继续运行一段时间 —— 它们持有对 `state` 的 `shared_ptr`，因此当 `AsyncCommand` 被销毁时，`state` 并不会被释放。
- 属性写入操作在协程销毁后**仍可能发生** —— 但属性是 `state` 的成员，因此不会出现使用已释放对象（UAF）的情况。然而：典型的设置是 "特性拥有 AsyncCommand"；当特性被销毁时，`state` 上的属性（`is_executing` / `last_error` / `last_result`）仍然存在；最终的 `co_await schedule_on(ui)` 仍尝试向原始 UI 执行器发送消息。一个已关闭的执行器若丢弃恢复操作，会使恢复过程以取消状态完成，而非泄露帧；但向已销毁的执行器对象发送消息仍然是未定义行为。
  > **强契约**：**AsyncCommand 必须在其依赖的 ui executor 之前销毁**。通常的模式是 "ui executor 作为应用单例，AsyncCommand 作为功能成员"。

每个命令拥有一个动作目标。调用帧在动作完成前保持对该目标及其参数元组的共享所有权，包括在命令销毁之后。连续调用会保留可变动作的状态；启动调用不会复制用户可调用对象。帧的擦除包装器仍可能根据标准库分配或复制共享句柄。

`Parallel` 调用和在 `LatestOnly` 下的重叠工作可能由不同工作线程访问同一个目标。调用者必须同步可变捕获或确保所有访问都在同一个单线程执行器上进行，包括执行器切换后；取消操作不会序列化该动作。这些所有权保证覆盖命令的直接作用目标。超时/重试包装器在绑定调用时可能分别复制其内部工厂。

### L-38: 异步资源生命周期

`AsyncResource<T, Key>` 维护缓存 + 去重，并与 `AsyncCommand`（L-37）共享相同的双执行器模型。其公共可观测接口包括四个等值门控的 Properties（`is_loading` / `error` / `error_message` / `data`）以及一个始终与它们一致的合成 `Property<Loadable<T>>`（LO-1）。

**生成 / 过期状态 (R-1)**：每次 `fetch()` / `refresh()` 都会增加一个原子的 `gen`。一个运行在启动时读取其 `my_gen`，并在最终 `schedule_on(ui)` 跳转后，将其与当前的 `gen` 进行比较。只有最新的运行获胜；过期的运行会丢弃其结果，并且 **不得清除 `in_flight`** —— 新的运行拥有该标志并在自身完成时自行清除。这使得 `is_loading` 在快速键变化时始终保持为 true，而不是闪烁。

**取消轴**：`AsyncResource` 参与所有三个生命周期轴（见下文“三轴取消”）：
- **所属对象销毁**：`~AsyncResource` 调用 `state_->cancel.cancel()`。`state_` 是一个 `shared_ptr`，因此任何正在进行的协程都会保持其存活，并在其下一个 `throw_if_cancelled` 检查时干净地展开；后期运行的属性写入作用于仍存活的 `state_`（无未初始化的指针访问），等值门使它们无害。
- **视图销毁**：`cancel()`（公共）翻转正在处理的令牌，重新初始化一个新鲜的 `CancellationSource`（已取消的源将永远保持取消状态），增加 `gen` 使得任何迟到的运行都被丢弃，并在 **保留 `data`** 的同时清除 `is_loading`（SWR — 重新挂载的视图仍会渲染最后一个值）。资源仍可完全使用。通过 `BindingEngine::bind_view_lifetime(view, [&]{ resource.cancel(); })` 进行绑定。
- **作用域取消**：如果资源的 `ui`/`worker` 执行器由一个 `FeatureScope` 所有，则作用域销毁（L-35）会将它们排空。

> **强契约（同 L-37 A5）**：`AsyncResource` 必须在其依赖的 `ui` 执行器之前销毁。通常模式是 "ui 执行器作为应用单例，资源作为特性成员"。

### L-38.1: 三轴消噪模型

飞行中的异步工作沿恰好三个独立的生命周期轴被取消。每个轴都有一个不同的所属者和触发器；它们之间没有重叠。

| Axis | Owner | 触发条件 | Mechanism |
| --- | --- | --- | --- |
| **feature scope** | `FeatureScope` | 特性：销毁钩子（L-34/L-35） | `CoroutineScope::cancel_and_join()` |
| **导航条目** | `Navigator` entry | 条目出栈 | 该条目 的 `CancellationSource` |
| **视图销毁** | `IView` | 原生句柄释放 → `IView::on_destroy` | `BindingEngine::bind_view_lifetime(view, cb)` 会在一次运行 `cb`。 |

子视图可能在它的功能和导航条目仍处于活动状态时消失。对于专门针对该视图的命令，让所属线程保留该命令，并在清理回调中仅捕获一个弱指针：

```cpp
engine.bind_view_lifetime(view, [weak = std::weak_ptr{load}] {
    if (auto action = weak.lock()) action->cancel_all_in_flight();
});
```

`load` 是一个指向 `AsyncCommand` 的共享指针。钩子在视图销毁或绑定清理时触发，以先到达者为准。它请求取消已启动的调用，而非永久关闭。不要在共享命令上取消其他视图的工作。相同的弱所属模式适用于 `AsyncResource::cancel()`。绑定本身仅接受一个回调（L-37）。

### L-39: 适配器 platform_name 和不支持的 widget 诊断信息

**L-39.1 — 平台标识。** `platform_name()` 必须返回一个稳定的 lowercase ID，与 `IView::kind()` 匹配。跟踪过滤器依赖于这个确切字符串：`qt6`、`appkit`、`uikit`、`android`、`http` 或 `fake`。测试适配器遵循与原生适配器相同的规则。

**L-39.2 — 不支持的控件。** 对于不支持的控件，获取器、设置器和事件绑定在每次尝试时都必须发出警告，并返回一个安全的默认值、无操作或空订阅。支持的操作则绕过此路径。`ViewAdapterBase` 提供 `report_unsupported`。Qt、AppKit 和 UIKit 使用 `warn_unsupported_`，并使用对应的 `<platform>_adapter` 日志类别。保持消息格式 `<op>: no binding path for widget|view class '<cls>'`。在 Qt 上使用 `metaObject()->className()`，在 Apple 平台上使用 `object_getClassName(o)`。静默返回会隐藏绑定错误。

---

### L-40: 容器销毁是逆注册顺序

`runtime::Container` 在 `clear()` 和 `~Container()` 中按 **反向注册顺序** 释放其注册项。因此，一个服务在其依赖项之后注册，则会在依赖项之前被销毁。所以宿主的规则是一句话：**先注册提供者，再注册消费者。**

销毁过程中还保证以下两点：

1. **每个值在容器互斥锁释放后被销毁。** 一个服务析构函数可能会在不发生自死锁的情况下回调到容器（`resolve` / `has` / `register_*`）。这与 A11 的危险情况相同 —— 拥有者在持有自己的锁时销毁其值，而该值的析构函数重新进入该拥有者。
2. **未到达的条目仍可解析。** 当条目 *N* 正在被销毁时，条目 *1..N-1* 仍保持注册状态，因此消费者析构函数仍可以访问在其之前注册的提供者。

单例注册和工厂注册共享**一个**销毁顺序；它们不是两个独立清除的表。重新注册一个类型会替换值并立即销毁之前的实例（也位于锁之外），但**保持类型的原始位置**——类型实例发生了变化，依赖顺序未变。

**作用域限制 —— 这是注册顺序，不是解析图。** Aria 不记录构造过程中谁解析了谁，因此一个在其提供者之前注册的消费者在销毁时仍会以错误的顺序进行销毁。这是调用方的错误，容器无法检测到。完整的依赖图顺序销毁被有意排除在作用域之外（参见 `docs/ROADMAP.md` → *Evaluated and declined*）。

`Container` 没有 `global()` 访问器 — 每个实例都明确由调用者拥有 — 因此该契约是每个实例独立的，不会引入进程范围的状态。

由 `test_container.cpp` 固定；将销毁操作 revert 到前向顺序（或 `unordered_map::clear()`）会失败其中五个用例，包括重入析构用例，该用例导致死锁而非仅顺序错误。

---

## 4. 反模式

| # | 反例 | 后果 | 正确的做法是确保所有线程在访问共享数据时都进行适当的同步，以避免数据竞争和未定义行为。 |
| --- | --- | --- | --- |
| A1 | `prop.set(x)` 从工作线程调用 | 调试时触发了断言 `assert_on_graph_thread`；发布版本未定义。 | 首先，`co_await schedule_on(ui)` |
| A2 | Reactive `Subscription` 在图线程外被销毁 | 节点分离发生在错误的线程上，可能导致图内部结构的竞态条件 | 在依赖图线程上进行销毁（例如在该线程上销毁该特性） |
| A3 | 多节点循环：效果/计算值相互写入对方的读取源（A→B→C→A） | 多次轮询后仍未发现新节点：`CircularDependencyError` | 重新设计依赖方向；使用 `peek` 读取前一帧 |
| A3b | 一个 Effect 体执行 `prop.set(prop.get()+condition)`，其读取源是自身。 | 不会触发循环（clear_sources 模式避开了这种情况），但每个外部写入会使 `fn` 运行两次——一次来自外部写入，一次来自 Effect 在下一轮的自身设置。可能违反用户预期 | 使用 `peek()`，或显式的幂等性保护，或重新设计 |
| A4 | 在 `IView::~IView` 处理器中触及派生类成员可能导致未定义行为，因为基类析构函数无法保证派生类成员的生命周期。 | Derived 已经被销毁 → UAF | 在原生析构函数早期调用 `fire_destroy_()` |
| A5 | ui 执行器在 AsyncCommand 之后立即终止 | 写回操作失败或发生泄漏 | AsyncCommand 必须先于 UI 执行器销毁（见 L-37） |
| A6 | 在 `Computed` 体内循环依赖图时使用 `prop.set` | Same as A3 | 请将内容批量封装或重新设计。 |
| A7 | `Direct` 绑定引擎 + 多线程 emit | 一个工作线程可能触碰一个原生控件 —— 未定义行为 | 使用 `SmartMarshal` 或保证在 UI 线程上 emit |
| A8 | `ObservableList` 中的 slots 存在循环（slot.item 指向自身或彼此） | 未释放，泄漏 | 避免在业务层面进行；框架不会对此进行管控。 |
| A9 | 同一个 `Subscription` 被多次移动 / 在不同线程上被销毁 | move-only 禁止复制，但跨线程移动仍可能导致 UAF（reactive backend） | 暂停图线程；如果需要，通过调度器发布一个重置任务 |
| A10 | 销毁一个当前正在响应式刷新中被安排的 Reaction 节点 | 圆向量持有原始指针 —— 潜在的UAF | 不要在 Effect 的体内调用 `bag.clear()` 来清除自己的 Effect。 |
| A11 | 适配器在其自身互斥锁保护下销毁其缓存的 `IView` 包装器 | `~IView` 发出 `on_destroy`，其处理程序包括适配器自身的桥接清理 —— 该操作重新锁定了该互斥锁并导致自身死锁 | 将缓存移出锁作用域，然后在锁释放后销毁它（参见 `QtAdapter` / `AppKitAdapter` / `UIKitAdapter` 的 teardown，以及 `test_appkit_view_for.mm`） |

---

## 5. 可靠性压力测试套件

`aria_fuzz` 可执行文件从 `modules/core/fuzz/` 构建这些源代码。夜间构建设置 `ARIA_FUZZ_ITERS=1000000` 用于主循环。代价高昂的辅助调度有显式的上限；预算不是真实线程的数量。

| 不变量 | 来源 | Check |
| --- | --- | --- |
| L-13 在 emit 期间取消订阅 | `fuzz_signal_unsubscribe_during_emit.cpp` | 无遗漏断开连接或使用后释放的情况 |
| L-17 动态依赖关系 | `fuzz_computed_dynamic_dep.cpp` | 在分支切换后不应存在幽灵订阅。 |
| L-20 响应式刷新 | `fuzz_reactive_reentrant_set.cpp` | 稳定化或抛出 `CircularDependencyError` |
| L-32 视图销毁 | `fuzz_binding_view_destroy_race.cpp` | 不允许向已失效的视图写入数据。 |
| L-31 列表变异 | `fuzz_observable_list_mutation_storm.cpp` | 事件驱动的镜像匹配源 |
| L-36 结构化并发 | `fuzz_coroutine_scope_drain.cpp` | 启动、取消和等待操作会将处于就绪状态的任务数量收敛至零。 |
| L-37 命令销毁 | `fuzz_async_command_dtor.cpp` | 同步记账加上 5,000 个排队并挂起的计划任务每个 |

任何此处的失败 = **契约断裂**。修复代码，而非测试。

---

## 6. 文档治理

本文件属于 P0-β 交付物。任何未来与生命周期相关的变更 MUST 按照 **文档变更 → 代码变更 → 测试变更** 的流程进行；反向操作被禁止（以防止“代码先变更，文档后跟进”导致契约衰减）。
