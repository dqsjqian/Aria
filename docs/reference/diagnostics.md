# Aria 诊断

对于初步调查，请在一次失败的交互周围安装一个`ScopedTraceSink`。选择一个类别，检查`event.payload`中的匹配变体，并查看`event.error`以获取失败事件。使用`GraphInspector`在图所属线程上检查反应性依赖关系。保持接收器线程安全，避免记录用户内容，并在完成后恢复之前的接收器。参见[反应性指南](../guide/reactive-core.md)和[性能说明](performance.md)。

> 本文件是框架对**统一诊断协议**的权威参考文档。每个可观测子系统必须按照以下契约发出 `aria::TraceEvent`。结合 [`lifecycle.md`](./lifecycle.md)、[`api-style.md`](./api-style.md) 和 [`error-model.md`](./error-model.md)，本文件构成了框架的四大支柱契约文档系列。每个契约项以 `D-N` 编号，以便在代码和提交信息中引用。

当应用程序行为异常时，开发者需要一种方法来追踪跨模块的变化：

1. **统一**：所有子系统通过一个 `TraceEvent` 类型进行发布；工具消费统一的结构。
2. **零开销**：当未安装接收器时，代价仅为一次 `shared_ptr` 加载和空检查——在热点路径上可以忽略不计。
3. **非阻塞**：接收器抛出的异常永远不会向上传播到调用栈；诊断路径必须永远不污染业务路径。
4. **可选**：接收器可以在任何线程上并发安装和卸载。

---

## 1. 跟踪类别

### D-1: 六值枚举，永不重排，追加只读

| Category | 当它触发时 | Primary publishers 是指直接负责发布事件或消息的源头，通常在事件驱动架构中扮演核心角色。 |
| --- | --- | --- |
| `Reactive` | 图刷新/拉取/重新计算/跳过清理/轮次边界 | `Graph::flush` |
| `Async` | AsyncCommand / AsyncResource 生命周期，异步竞态仲裁 | `classify_async_exception` / 调用构造函数/析构函数 / 异步资源获取 / `with_timeout` / `when_any` / `when_all` |
| `Binding` | 绑定引擎在 VM 与 View 之间进行 dispatch。 | `BindingEngine::dispatch_to_view_` / `view.on_destroy` 回调 |
| `Command` | 同步执行 `Command<Args...>` 和 `Command<>` 命令。 | `Command::execute` / `notify_can_execute_changed` |
| `Validation` | 验证规则评估和待处理状态转换 | `Validator::run_` / `begin_pending` / `finish_pending_` |
| `List` | 可观察列表的结构变更 | `ObservableList::emit_` |

数值顺序是稳定的 — **从未重排**，追加只读。

---

## 2. `aria::TraceEvent` 值类型

```cpp
struct TraceEvent {
    TraceCategory                          category;
    TracePayload                           payload;        // std::variant
    std::chrono::steady_clock::time_point  time;
    std::optional<aria::Error>             error;          // populated only by *_fail / *_error events
};
```

### D-10: payload 是一个 `std::variant`

`TracePayload = variant<Reactive, Async, Binding, Command, Validation, List>`，与 `TraceCategory` 顺序对齐。`std::get_if<X>(&ev.payload)` 是消费者获取强类型字段访问的标准入口。

### D-11: 反射结构体的负载字段是只追加的

向 `trace::Reactive` / `trace::Async` / 等添加字段是**向前兼容**的 —— 旧消费者会忽略未知字段。删除字段是**破坏性变更**，必须在 CHANGELOG 中说明。

### D-12: `error` 字段在失败事件中

当事件表示“某事失败”时，`error` 字段 MUST 是一个有意义的 `aria::Error`：
- `Async{op="cancelled"}` → `error = Error::cancellation(...)`
- `Async{op="timeout"}` → `error = Error::timeout(...)`
- `Async{op="failure"}` → `error = Error::from_exception(...)`

成功事件将 `error` 留作 `nullopt`；消费者通过此来区分。

---

## 3. 接收器协议

### D-20: 一个接收器是 `std::function<void(const TraceEvent&)>`

`TraceSink` 没有丰富的 API：一个 sink 只能被调用，不能被查询。这防止了诊断协议泄露到业务协议中。

### D-21: 注册与发布操作的并发安全性

接收器的注册与移除（`install_trace_sink` / `clear_trace_sink` / `ScopedTraceSink`）通过全局互斥量串行执行。发布时，`publish_trace` 在一个 `lock_guard` 的作用域内复制接收器的 `shared_ptr`，然后**在锁外调用**接收器。

注意事项：

- 在发布过程中，其他线程可能并发地安装、替换或清除接收器；新的接收器仅从**下一次**发布开始生效——当前正在进行的发布仍保持对先前接收器的强引用，因此在调用过程中无法中途释放该引用。
- 如果接收器自身需要内部并发安全，它必须自行安排实现。

### D-22: sink 异常 **never** 传播

`publish_trace` / `publish_trace_unchecked` 在共享运行时回调边界内包装调用。接收器异常通过 `report_callback_failure` 报告；它们不会泄露到业务路径中。同一线程上由接收器产生的嵌套追踪会被抑制，以防止无限递归。

### D-23: `ScopedTraceSink` 是测试端的基础原语

测试应使用 `ScopedTraceSink`：它在构造时安装，并在析构时**恢复**之前的狀態（可能是无接收器或外层作用域接收器）。作用域可在同一线程中嵌套。由于接收器是进程范围的，独立的并行测试必须协调安装；作用域恢复不提供每个测试的隔离。

### D-24: 禁用路径成本

精确成本（根据调用点门控约定）：

| Path | 实际成本 |
| --- | --- |
| **Fast path** (无接收器) | 一个原子的 presence 加载和分支操作在 `has_trace_sink()`；没有互斥锁、共享所有权递增或负载构造。 |
| **慢路径**（接收器存在） | 在调用点进行一次原子存在性检查，然后在 `publish_trace_unchecked` 内部 sink 互斥锁下获取一个所属快照；调用发生在锁之外。 |

两个发布入口点被有意拆分（D-1 实现细节）：

- **`publish_trace_unchecked(...)`** 假设调用者已执行 `has_trace_sink()` 检查；它不会进行内部冗余检查。每个子系统均通过此路径进行挂钩，符合上述慢路径预算。
- **`publish_trace(...)`** 仍被提供，并在 `has_trace_sink()` 本身上进行短路处理，用于那些不进行门控的冷路径。

每个子系统在发布时均使用 `if (has_trace_sink()) { ... publish_trace_unchecked(...); }` — 当负载构造不平凡时为强制要求。

---

## 4. 每个子系统钩子点

### D-30: 响应式编程

`Graph::flush` 在每个阶段边界发出一个 `trace::Reactive`。

| 阶段 | 触发时机 | node_name | round | 已变更 |
| --- | --- | --- | --- | --- |
| `FlushBegin` | 刷新开始 | 空 | 0 | false |
| `RoundBegin` | 每轮开始 | 空 | 1..N | false |
| `Pull` | 在拉取每个脏节点之前 | 节点调试名 | 当前轮次 | false |
| `SkipClean` | 已清理的节点被跳过 | 节点调试名 | 当前轮次 | false |
| `Recomputed` | 在重新计算之后 | 节点调试名 | 当前轮次 | 是否该值实际上发生了变化 |
| `RoundEnd` | 每轮结束 | 空 | 当前轮次 | false |
| `FlushEnd` | 刷新结束 | 空 | 总轮数 | false |

注意：响应式子系统 **也** 保留了传统的 `GraphInspector::install_flush_tracer` 协议（FlushTracer + FlushEvent）。两者共存 —— 前者用于 "仅关注响应式内部" 的细粒度调试，后者是统一的诊断接口。两者均可独立控制。

### D-31: 异步操作

`AsyncCommand::Invocation` 在其构造函数 / 析构函数中触发 `execute_start` / `execute_finish`，此时 `generation` 设置为当前的 inflight 计数。`classify_async_exception` 为每个分支生成一个事件：

| op | 触发条件 | 错误字段 |
| --- | --- | --- |
| `cancelled` | `OperationCancelled` | `Error::cancellation(...)` |
| `timeout` | `TimeoutError` | `Error::timeout(...)` |
| `failure` | 其他 | `Error::from_exception(...)` |

`AsyncResource` 暴露了更细粒度的事件：`cache_hit` / `dedupe` / `fetch_start` / `fetch_finish` / `stale_drop` / `cancelled` / `timeout` / `failure`。`generation` 是该 fetch 的 `gen` 计数器。

### D-31.1: 异步竞态仲裁

`with_timeout`, `when_any`, `when_any_cancellable` 和 `when_all` 已经在内部仲裁了竞态；这些事件暴露了**谁赢了、谁输了以及原因**，因此异步调试的可观测性与响应式和绑定流相同。

`source` 标识的是组合器，而非用户的实际工作内容：

| source | 发布者 |
| --- | --- |
| `with_timeout` | 两种路径：协作的（`OnTimeout::Cancel`）和快速失败的（`OnTimeout::Fail`） |
| `when_any` | `when_any(std::vector<Task<T>>)` |
| `when_any_cancellable` | `when_any_cancellable(factories)` |
| `when_all` | `when_all(tasks...)` |

| op | 触发时机 | 生成（generation） | 错误字段 |
| --- | --- | --- | --- |
| `race_start` | 仲裁已就绪：参与者已生成，截止时间（如有）已安排。 | 参与者数量（`when_all` / `when_any`）；`0` 表示 `with_timeout`，它始终恰好包含一个内部任务加上一个截止时间 | — |
| `race_won` | 一名参与者声称赢得了比赛并发布了结果。 | `when_any` 家族的获胜索引（0 基础）；对于 `with_timeout`，`0` 表示内部任务是唯一参与者。 | — |
| `race_timeout` | 截止日期在内部任务之前就决定了比赛的胜负。 | `0` | `Error::timeout("with_timeout")` |
| `race_loser_cancel` | 输家在胜者出现后被要求取消。**每次比赛仅发出一次**，而非每次输家。 | 失败者数量 | — |
| `race_parent_cancel` | 一个处于活动状态的父令牌取消了竞态；击败了并发的截止时间。 | `0` | `Error::cancellation(...)` |
| `race_end` | 仲裁完成，等待的协程即将恢复执行。 | `0` | — |

顺序保证消费者可以依赖的：

- `race_start` 前置该竞态中的所有其他事件。
- 每个 race 中恰好 **一个** 会在 `race_won` / `race_timeout` / `race_parent_cancel` 中触发，它们是单个 CAS 的三种互斥结果。一个失败的参与者如果之后完成则不会发布任何内容。
- `race_loser_cancel`（当其触发时）遵循结果事件，因为失败者仅在胜者存在时才会被通知。
- `with_timeout` 在 `OnTimeout::Cancel` 模式下 **不会** 发布 `race_loser_cancel`：只有一个参与者，取消它 *就是* 超时。这种不对称性是故意为之 —— 详见 `timeout.hpp` 中的 "Footgun" 注释。
- `when_all` 在构造时没有失败者，因此仅发布 `race_start` / `race_won` / `race_end` 事件。其 `race_won` 在最后一个参与者完成时触发；参与者抛出异常不会改变触发的事件，因为 `when_all` 通过 `await_resume` 报告失败，而不是通过仲裁。

**为什么使用仲裁事件而不是每个参与者事件**：否则，一个包含 N 个参与者的竞态将会在热路径上发出 O(N) 个事件，而一个简单的问题（“谁赢了？”）实际上只有一个答案。发布站点位于已经成功的 CAS 分支内部，因此在无竞争的快速路径上不会发出事件。

事件由**赢得竞态的线程**发布——`race_timeout`由定时器线程发布，`race_won`由工作线程发布。接收器必须已假设这一点（AD5）。

### D-32: 绑定

`BindingEngine::dispatch_to_view_` 产生以下之一：

| op | 触发时机 |
| --- | --- |
| `vm_to_view` | 用户回调实际上已经执行。 |
| `view_destroyed_drop` | alive_token 过期，已发布的回调被丢弃。 |

`view.on_destroy` 触发一个 `view_destroyed` 事件。

### D-33: 命令

`Command::execute` 和 `Command<>::execute`:

| op | 触发时机 |
| --- | --- |
| `execute` | 谓词通过；操作即将运行。 |
| `rejected_can_execute` | 谓词被拒绝。 |
| `can_execute_changed` | `notify_can_execute_changed` 被调用。 |

### D-34: 验证

`Validator::run_` 为每个规则发出 `rule_pass` 或 `rule_fail`（警告则为 `warning_pass` / `warning_fail`）。`key` 为 `(field_path, rule_id)`；`*_fail` 也包含 `message`。`begin_pending` / `finish_pending_` 各触发一次。

### D-35：列表

`ObservableList::emit_` 模拟将每个广播到 `trace::List` 的结构性变更传递出去：

| op | 含义 | index | from_index | size_after |
| --- | --- | --- | --- | --- |
| `Insert` | 新增元素 | 插入索引 | 0 | 插入后的大小 |
| `Remove` | 元素被移除 | 移除索引 | 0 | 移除后的尺寸 |
| `Replace` | 元素被替换 | index | 0 | 未变更 |
| `ItemChanged` | T 的 own on_changed | index | 0 | 未变更 |
| `Move` | 元素被移动 | 目标索引 | 源索引 | 未变更 |
| `Reset` | Cleared | 0 | 0 | 0 |

### D-36: 子系统故意未挂钩

以下子系统有意不包含在统一接收器中：

- **Property::set / Computed::recompute**：纯响应式行为已由 `Reactive` 的 Pull / Recomputed 事件捕获；再次暴露会导致噪声。
- **效果**：与上述相同。
- **EventBus**: 当前没有可观测的故障面，且广播本身已经是一种用户定义的事件协议；在上面叠加更多诊断信息的价值有限。如果将来引入“慢处理程序检测”，再重新考虑。

---

## 5. 反模式

| # | 反例 | 后果 | 正确的做法是确保所有线程在访问共享数据时都进行适当的同步，以避免数据竞争和未定义行为。 |
| --- | --- | --- | --- |
| AD1 | Sink 抛出异常以中断业务流程 | 异常被静默吞没；业务正常继续执行 | 不要从接收器抛出异常。为了中断业务，通过真实的属性（例如 `last_error`）暴露状态。 |
| AD2 | 在检查 `has_trace_sink()` 之前构造一个重负载。 | 即使没有人监听，也要付出代价 | 始终使用 `if (has_trace_sink()) { ... publish_trace_unchecked(...); }` 进行门控 (D-24) |
| AD3 | Sink 执行繁重工作（文件 I/O、网络） | 减缓热路径（每个响应式刷新/列表变异都会触发它） | 接收器应轻量入队；重负载应卸载到后台线程 |
| AD4 | 测试调用 `install_trace_sink` 但忘记清除 | 后续测试拾取了陈旧的事件 | 使用 `ScopedTraceSink` 进行自动恢复 |
| AD5 | 跨线程调用 sink 时假设线程安全 | Sink 内部存在竞态条件。 | 假设接收器可能被任何线程调用；内部加锁 |

---

## 6. 跨文档引用

- [`lifecycle.md`](./lifecycle.md) 的 **L-13**「发送期间取消订阅」：诊断接收器和 ABI 信号都先取得快照，再调用回调。
- [`error-model.md`](./error-model.md) **E-12** 错误必须携带一个稳定的 `source`：`Async` 类别的 `source` 字段重用相同的稳定标签。
- [`api-style.md`](./api-style.md) **S-30** 模板诊断优先级：`publish_trace` 使用 `requires` 来约束负载类型 — 编译器在误用时发出一行诊断信息。

---

## 7. 验证目标

每个诊断协议不变量都有一个可执行的所属线程。以下四个目标均已实现并在普通套件中运行——模糊测试作为 `aria_fuzz`（ctest `fuzz_tests`）的一部分，基准测试作为 `scripts/bench.py check` 的一部分。

| 不变量 | Owner | Where |
| --- | --- | --- |
| D-21 安装或清除接收器时，发布操作不会访问已销毁的接收器 | `fuzz_trace_sink_install_race` | `modules/core/fuzz/fuzz_trace_sink_install_race.cpp` |
| D-22 接收器抛出异常时不传播 | `fuzz_trace_sink_throw_swallow` | `modules/core/fuzz/fuzz_trace_sink_throw_swallow.cpp` |
| D-23 嵌套的 `ScopedTraceSink` 按逆序恢复 | `fuzz_trace_sink_scoped_nesting` | `modules/core/fuzz/fuzz_trace_sink_scoped_nesting.cpp` |
| D-24 零开销快速路径 | `aria_bench_trace_sink` | `benchmark/bench_trace_sink.cpp` |

这些断言实际上断言了什么，因为每个的朴素版本都 vacuously 成立。

- **D-21** 运行一个发布线程针对一个安装线程。每个 sink 拥有一个堆守护器，在销毁时翻转，因此一个在其自身销毁后被调用的 sink 被视为计数失败，而非 ASan 可能察觉的已释放内存读取。该竞态需要一次交换操作发生在快照加载与调用之间，而单线程测试无法产生这种情况。
- **D-22** 依次让接收器在四个发布重载中抛出异常，包括**不**派生自 `std::exception` 的类型（契约要求 `catch (...)`），随后验证接收器仍已安装。处理异常不能顺带清除接收器。
- **D-23** 构建一个随机深度的作用域栈，并在每次展开步骤时断言哪个接收器处于暴露状态。一个裸 `install_trace_sink` 被注入到栈中间：它仅在某一作用域构造与下一个作用域构造之间有效，因此恰好有一个作用域保存了它，并且它恰好出现一次。每个层级的预期接收器是*计算得出的*，因为直觉猜测（“裸接收器对每个更深层次都可见”）仅在特殊情况下成立，即 `bare_at + 1 == depth - 1`。
- **D-24** 是一个比较，而非绝对数值：带门控的无接收器路径必须位于裸 `has_trace_sink()` 调用噪声之内，而未门控的变体必须明显高于它——否则 AD2 门控约定将不再有效，本文档将产生误导。在空闲 M 系列宿主上测量：门控 7.9ns p99，快速路径 8.5ns，未门控 10.2ns，安装接收器 37.8ns。

迭代次数遵循 `fuzz_support.hpp`：默认每个模糊器为 50k，`ARIA_FUZZ_ITERS=1000000` 用于夜间/预发布运行。

---

## 8. 文档治理

每个诊断协议变更必须遵循以下流程：文档变更 → 代码变更 → 测试变更。任何新的 `TraceCategory` 必须首先在此处的 D-1 表中注册；新的负载字段记录在 D-11 下。
