# Aria 错误模型

> 本文件是框架中**错误协议**的权威参考文档。每个可观察的错误接口必须按照以下契约发出 `aria::Error` 值。结合 [`lifecycle.md`](./lifecycle.md) 和 [`api-style.md`](./api-style.md)，本文件与它们共同构成框架的三支柱契约文档系列。每个契约项以 `E-N` 编号，用于代码和提交信息中的引用。

应用程序代码应在不同平台上一致处理失败情况：

1. **统一**：每个可观察的错误接口均使用相同的值类型（`aria::Error`）；用户无需为每个接口学习新的语义。
2. **可定位的**：每个 `Error` 都携带 `kind` + `source` + 可选的 `key`。UI / 日志 / 路由可以在不解析消息字符串的情况下进行分发。
3. **绝不沉默**：错误必须可观察 —— 你可以订阅一个 `Property<std::optional<Error>>`，或者在调用点立即看到抛出的异常。
4. **取消不是错误**：`OperationCancelled` 必须不出现在 `last_error`-风格的观察接口上；它是控制流，不是观察事件。

---

## 1. 错误类型分类（ErrorKind taxonomy）

### E-1: eight-value enum，从未重新排序，追加只读

| Kind | 当它触发时 | 典型源码 |
| --- | --- | --- |
| `UserError` | 调用方传递了一个明显违反 API 契约的内容（空视图模型、超出范围、类型错误） | "Navigator"，"Container" |
| `Validation` | 验证器 / 表单验证器规则失败 | "验证器"，"表单验证器" |
| `AsyncFailure` | 异步体抛出了一个非取消、非超时的异常 | "异步命令", "异步资源" |
| `Cancellation` | 协程因 `OperationCancelled` 退出（**仅用于诊断**，`last_error` 不会记录这种错误） | "异步命令" |
| `Timeout` | `with_timeout` 死线到达 (Race / Fail 模式均映射至此) | "AsyncCommand"、"with_timeout" |
| `BindingFailure` | 保留用于未来的显式绑定错误表面；当前绑定失败通过 `aria::CallbackFailure` / `callback_failure_sink` 报告（参见 E-30） | "绑定引擎", "<适配器>" |
| `GraphCycle` | 响应式图达到非进展或总工作量限制，`CircularDependencyError` 异常提升 | graph=依赖图 |
| `InvariantViolation` | 框架自身的契约被违反（仅限压力/模糊测试报告） | "验证器", "图", ... |

### E-2: 枚举值的顺序是稳定的

`ErrorKind` 的数值顺序是稳定的，**永远不会重新排序**，只追加。原因：该枚举跨越了 ABI 边界（作为 `Property<std::optional<Error>>` 的值）；重新排序将破坏动态库兼容性。

### E-3: 严重性仅在验证时有意义

**仅**当 `kind == Validation` 时允许使用 `Severity::Warning`，表示建议性质的提示（`should()` 规则）。其他类型必须使用 `Severity::Error`；框架不会在校验之外构造 `Warning`。

UI渲染约定：
- 任何 `Severity::Warning` → 黄色横幅。
- 任何 `Severity::Error` 且 `kind != Cancellation` → 红色错误。
- `kind == Cancellation` → 不渲染（控制流，非错误）。

---

## 2. `aria::Error` 值类型

```cpp
struct Error {
    ErrorKind                 kind;       // primary routing field
    Severity                  severity;
    std::string               message;    // human-readable
    std::string               source;     // subsystem tag
    ValidationKey             key;        // meaningful only for Validation
    std::exception_ptr        inner;      // optional escape hatch
};
```

### E-10: `Error` 满足 `PropertyValue`

`Error` 是可复制且可比较相等的，因此它可以作为 `Property<std::optional<Error>>` 的 `T`。

### E-11：`inner` **不**参与相等性判断

`exception_ptr` 是指针标识，无法用于值相等比较。`Property` 写相等性门控（L-21）比较 `kind / severity / message / source / key`。后果：同一个逻辑错误写入两次不会重新通知观察者。

### E-12: 每个 Error 必须有一个 `source`

工厂函数（`Error::async_failure / cancellation / timeout / user_error / graph_cycle / validation / validation_warning`）均接受一个 `source_tag` 参数（具有合理的默认值）。使用空源构造 `Error` 并将其传递给观察接口是 **禁止的**；空源保留用于单元测试内部使用。

### E-13: `from_exception` 是一种降级映射

`Error::from_exception(exception_ptr, source)` 仅识别 **标准库** 异常：

| 异常 | 映射到 |
| --- | --- |
| `std::invalid_argument` | `UserError` |
| `std::out_of_range` | `UserError` |
| 其他`std::exception` | `AsyncFailure` |
| Unknown | `AsyncFailure("unknown error")` |

每个非空输入在其 `inner` 中保留其原始 `exception_ptr`。

**Aria 自有的哨兵异常**在 `from_exception` 中不被识别——否则会迫使 `error.hpp` 后包含 `async/`、`reactive/`，从而破坏分层结构。每个错误接口（`classify_async_exception` / 未来的 `Graph::handle_cycle` / ...）首先捕获其哨兵异常，调用精确的工厂函数，仅让剩余部分流入 `from_exception`。

---

## 3. 每个表面的协议

### E-20: AsyncCommand — 丰富的字符串双观察接口

`AsyncCommand` 提供了：

- `last_error: Property<std::optional<aria::Error>>`：提供完整错误信息的首选入口。
- `last_error_message: Property<std::string>` — 字符串投影，用户友好型。
- `last_result: Property<std::optional<R>>` — 仅当 `R != void` 时存在。

**契约**：

1. 每次 `execute()` 开始（0→1 的 inflight 边）都会清空两者（`nullopt` / `""`）。
2. 异步体抛出 `OperationCancelled` → 两者未被处理（NOT 记录为错误）。
3. 异步体抛出 `TimeoutError` → 写入 `Error::timeout("AsyncCommand")`；消息是原始的 `e.what()`。
4. 一个图循环映射到 `GraphCycle` (E-23)。其他异常使用 `Error::from_exception(ex, "AsyncCommand")`。
5. `last_error_message` 和 `last_error->message` 保持同步；仅需字符串的 UI 绑定 `last_error_message`；需要 `kind` 或路由操作的 UI 绑定 `last_error`。
6. 属性写相等性门控保证：写入同一个错误两次不会重新通知。

### E-21: AsyncResource — 同 AsyncCommand 的协议

`AsyncResource<T>` 提供了以下功能：

- `error: Property<std::optional<aria::Error>>`
- `error_message: Property<std::string>`
- `data: Property<std::optional<T>>`
- `is_loading: Property<bool>`

**契约**：

1. 每次调用 `do_fetch_` 开始时，都会清除两个错误属性。
2. SWR (stale-while-revalidate)：在失败时 `data` **不会** 被清除 —— 前一次成功的结果会保留，以防止 UI 空白闪烁。
3. `kind` mapping 与 E-20 相同。
4. `Cancellation` 不会出现在错误面上。

### E-22: 验证器 / 表单验证器 — ValidationState 内部的错误列表

`ValidationState.errors: vector<Error>` 和 `.warnings: vector<Error>` 在 `key` 中携带拥有字段。规则失败使用 `kind = Validation`。在运行规则时抛出的图循环是框架故障，而非无效输入：它保留 `GraphCycle` 及其原因（E-23）。

**契约**：

1. 每个错误的 `key.field_path = the field_path supplied to the Validator's ctor`，即字段路径取自构造参数。`key.rule_id` 由 `must(..., ..., rule_id)` 显式指定，未指定时自动生成 `"rule_<N>"`。
2. 同步规则使用 `"Validator"` 或 `"FormValidator"`（跨字段）。异步错误保留其来源，包括 `"Graph"` 用于 E-23。
3. `severity = Error` 落入 `errors`；`severity = Warning` 落入 `warnings`。
4. `ValidationState.first_error()` 返回 `optional<Error>`（NOT 一个字符串）。
5. `FormValidator.first_error: Property<string>` 和 `first_error_full: Property<optional<Error>>` — 双胞投影；契约与 E-20 相同。
6. 跨字段规则失败时，`key.field_path == ""`，`key.rule_id` 默认为 `"form_rule_<N>"`，也可以使用显式给出的 `rule_id`。在 `first_error_full` 中，这类错误**优先**于任何字段级错误。

### E-23: 依赖图环路 — 抛出 `CircularDependencyError` 异常 → 调用 `Error::graph_cycle()`

响应式图的循环检测器仍**抛出**（`CircularDependencyError`的API保持稳定，因为它在构造/设置时间的同步路径上触发，调用者需要立即知晓）。

当命令操作、资源获取器或异步验证规则抛出 `CircularDependencyError` 时，其异步边界会发布带有源 `Graph`、原始消息和原始异常的 `ErrorKind::GraphCycle`。命令的等待结果和可观测错误保持一致。取消和过时结果拒绝仍具有优先级。`Error::from_exception` 保持为标准异常的后备（E-13）；它不依赖于响应式图。

### E-24: 导航器 — 同步参数验证仍抛出 `std::invalid_argument`

`Navigator::push(nullptr)` 仍会抛出 `std::invalid_argument`。

**理由**：Navigator 由用户代码同步调用；参数错误必须立即报告给调用者，否则将被延迟到首次栈顶访问时处理。`throw` 是这种场景下优雅的“从不沉默”的形式。

如果调用者在未捕获的情况下从一个 `AsyncCommand` 体内调用 Navigator，那么 `classify_async_exception`（根据 E-13）会通过 `Error::from_exception` 映射到 `UserError` —— 错误仍然可以被观察到。

### E-25: 容器 / DI — 与 Navigator 相同的协议

`Container::resolve<I>()` 在 `I` 从未注册时抛出 `std::runtime_error`。其语义等同于 E-24：解析在用户代码中同步进行，因此缺失的注册会立即报告给调用者，而非延迟。

没有 `std::invalid_argument` 路径——容器不接受它可能拒绝的用户提供的值，只接受类型键。（`resolve` 内部的 `std::any_cast` 在理论上可能引发 `std::bad_any_cast`，如果同一 `type_index` 从两个类型不兼容的 DSO 注册，但这属于构建配置错误，而非文档中 API 的结果。）

### E-26：BindingEngine **目前不通过属性报告错误**

`BindingEngine` 并未暴露一个 Property 形状的错误观察接口。原因：

1. 视图适配器设置函数的契约是“幂等更新原生控件”——它们不应抛出异常。如果抛出异常，则是适配器实现的错误。
2. 视图 → ViewModel 的路径是用户输入；输入有效性应由 ViewModel 的 Validator 处理，而非 BindingEngine 报告 "input parse failed"。
3. 如果适配器设置器抛出异常，其处理路径为：`BindingEngine::dispatch_to_view_` 的 lambda 在调度器分发的槽中运行 → 调度器实现（`SimpleDispatcher::pump` / `MainThreadExecutor::drain` / `MainThreadExecutor::run_one`）在其 try/catch 边界捕获异常并通过 `aria::report_callback_failure(category, std::current_exception())` 转发 → 主应用通过 `aria::runtime::install_default_diagnostics()` 桥接到 `aria::Logger::error(category, what)`。整个链路为 `noexcept`；没有任何内容到达 `std::terminate`。
4. `dispatch_to_view_` 本身没有 try/catch — 它的工作是 "post + 活性检查 + 跟踪"；异常会下传到调度器边界，由统一的 callback_boundary 处理。它的跟踪通过两个非模板辅助函数 `trace_drop_(platform)` / `trace_emit_(platform)` 进行，适用于所有三个分支（Direct / SmartMarshal-on-thread / dispatcher.post），避免了重复和模板膨胀（参见 [api-style.md](api-style.md) 中的 "BindingEngine trace helper" 部分）。

**`ErrorKind::BindingFailure` 是保留的**：如果以后引入一个“显式绑定错误接口”（例如，类型转换器在 VM→View 失败时），则会激活该错误。**当前版本中没有代码会发出 `ErrorKind::BindingFailure`**。同步回调 / 转换器 / 视图模型边界失败则通过 `aria::report_callback_failure(...)` 和宿主安装的 `callback_failure_sink` 进行路由；适配器设置器仍需保持幂等且不抛出。

### E-27: 日志记录契约 — **绝不抛出异常，绝不静默丢弃消息**

`aria::runtime::Logger::log` 是框架最低层级的可观测性原语。它必须可以从任何调用点调用，包括框架内部的 `noexcept` 边界（worker / drain / pump / abi trampoline）。契约如下：

1. **不会抛出异常**：`Logger::log` 未在签名中声明 `noexcept`（我们为了与 `Sink = std::function<...>` 的兼容性而保持非 noexcept），但实现 **永远不会向外传播异常**。如果用户安装的 sink 抛出异常：
   - `std::exception` 退回到 stderr：`[<LEVEL>][<category>] <message>  (sink threw: <e.what()>)`。
   - 非标准异常（`throw 42` 等）→ 回退到 stderr: `(sink threw: non-std exception)`.
   - 两种路径均通过 `Logger::log` 内部的 try/catch 绑定，没有异常逃逸回调用方（尤其是框架内部的 `noexcept` 边界）。
2. **不会静默丢失**：接收器抛出异常后，原日志**仍会**经备用路径写入 stderr，并附上「sink threw」标记，既保留消息也方便定位问题。
3. **与 callback_boundary 配合**：宿主将 `aria::Logger` 注册为 callback_boundary 的接收器时（`install_default_diagnostics()` 默认这样做），即使日志接收器继续抛出异常，`callback_boundary` 自身的 `try/catch + stderr fallback`（见 L-31.6）仍能提供第二层保护。这两层保护都不会触发 `std::terminate`。
4. **测试覆盖率**：`runtime/tests/test_logger.cpp` 中的两个契约测试（"throwing sink does not propagate (std::exception)" / "throwing sink does not propagate (non-std exception)") 防止回归问题。

---

## 4. 调用栈与观察面：何时抛出，何时设置

| Scenario | Path | Choice |
| --- | --- | --- |
| 构造时参数验证失败 | Sync | **抛出** `std::invalid_argument` |
| `Property::set` 触发了循环 | Sync | **抛出** `CircularDependencyError` |
| AsyncCommand 体抛出异常 | 异步（工作线程处理，随后返回到UI线程） | **设置** `last_error`，**不再**向用户抛出异常（`run_to_result_` 将异常归入 `AsyncCommandResult::{Cancelled, Failed}`，`execute()` 通过 `error_sink_` 报告，`co_execute()` 允许调用方根据 `r.failed()` 分支处理） |
| AsyncResource 获取数据失败 | 如上所述。 | **set** `error` |
| 验证器规则失败 | 同步应在图内进行。 | **set** `state.errors` |
| 跨字段规则失败 | 同步应在图内进行。 | **设置** `first_error_full` |

**核心原则**：

- **同步调用，调用者期望返回值** → 抛出异常。
- **异步，调用者早已离开** → 设置属性（调用者通过订阅观察）。
- **取消** → 既不抛出也不设置（它是控制流）。

---

## 5. 反模式

| # | 反例 | 后果 | 正确的做法是确保所有线程在访问共享数据时都进行适当的同步，以避免数据竞争和未定义行为。 |
| --- | --- | --- | --- |
| AE1 | `last_error.set(Error{kind=Cancellation, ...})` | UI 显示 "user cancellation" 作为错误 | 取消操作不会在错误表面上进行；`classify_async_exception` 已正确处理此情况（折叠为 `AsyncCommandResult::Cancelled`，不会写入 `last_error`） |
| AE2 | 适配器设置器抛出 `std::runtime_error` | 异常被调度器吞没，UI 静默失败 | 不要从设置函数中抛出异常；设置函数必须是幂等的且不抛出异常。 |
| AE3 | 构造一个带有空 `source` 的错误并将其传递给表面 | 路由器无法确定此消息来自哪个子系统 | 每个工厂都接受 `source_tag` — 调用方 MUST 提供它 |
| AE4 | `last_error.get() == "kaboom"` 用于区分错误 | 字符串比较是脆弱的；消息可能会被本地化 | `last_error.get()->kind == ErrorKind::AsyncFailure` 代替 |
| AE5 | 让 `OperationCancelled` 通过 `Error::from_exception` 传递 | 在观察面上变为 `AsyncFailure("operation cancelled")` | 应首先在 catch 链中捕获 `OperationCancelled`，并在 `from_exception` 观察它之前重新抛出。 |
| AE6 | `Navigator::push(nullptr)` 设置一个 Property 而不是抛出异常 | 调用者继续执行；问题被隐藏。 | 同步路径必须抛出异常 |

---

## 6. 跨文档引用

- [`lifecycle.md`](./lifecycle.md) **L-21** 指出属性写入是等值门控的；E-11 此处依赖于此以确保 "重写相同的错误不会重新通知"。
- [`api-style.md`](./api-style.md) **S-31** 要求异常 `what()` 遵循 What/Where/How 模式；E-13 / E-20 在此处通过 `Error.kind / source / message` 将该模式引入观察面。
- [`api-style.md`](./api-style.md) **S-40** "no deprecated aliases": 当此契约发布时，每个将 `last_error` 作为字符串读取的调用者都被**直接破坏**，并迁移到 `last_error_message` 或 `last_error->message`。

---

## 7. 验证目标

以下错误模型不变量由位于 `modules/core/fuzz/` 中的模糊器固定，所有模糊器均构建进 `aria_fuzz` 二进制文件，并由 `fuzz_tests` ctest 目标运行：

| 不变量 | fuzzer 是一种用于发现程序中潜在错误的自动化测试工具，通过生成大量随机或特定模式的输入数据来测试程序的健壮性和安全性。 | source |
| --- | --- | --- |
| 异步图中的循环保持其类型并导致 (E-23) | `fuzz: E-23 graph cycles survive the async command boundary` | `fuzz_async_command_cancellation_no_error.cpp` |
| 异步命令的取消操作永远不会在错误面上体现（E-20 条款 2） | `fuzz: E-20 cancellation never surfaces on AsyncCommand's error face` | `fuzz_async_command_cancellation_no_error.cpp` |
| 重复设置相同的错误不会通知观察者 (E-11 + L-21) | `E-11 fuzz: equal Errors do not re-notify, unequal ones always do` | `fuzz_error_property_equality_gate.cpp` |
| 验证器错误的 `key.field_path` 始终等于验证器的路径（E-22 条款 1） | `fuzz: Validator field_path is an invariant of the validator` | `fuzz_validator_field_path.cpp` |
| `Error::from_exception` 映射在不同 std 异常类型之间保持稳定（E-13） | `E-13 fuzz: from_exception mapping is stable across std exception types` | `fuzz_error_from_exception_table.cpp` |

注意这些实际上固定了什么，因为从不变量声明本身无法明显看出其形状：

- **取消**是一种*负面*契约，E-20条款1和2组合起来比单独任何一个都要强：因为条款1在每次`execute()`进入时都会清除错误面，一个被取消的调用必须使其**干净**——不显示之前失败留下的任何痕迹。模糊器会针对一个长期存在的命令随机生成`succeed / fail / timeout / cancel`序列，并且直接固定`fail -> cancel`的顺序。
- **等值门**：参考模型明确列出了 E-11 的字段列表（kind / severity / message / source / key）**而不**调用 `operator==(Error, Error)`。使用库本身的运算符会使断言变成同义反复——修改运算符会使模型随之改变。模糊器还会交叉检查 `operator==` 是否与字段列表一致，这是当 `inner` 开始参与等值比较时触发的断言。
- **`field_path`**：E-22 条款 1 是 *验证器* 的不变量，而非规则的，它有四个产生位置（`rule` / `warning` / `end_pending(vector<string>)` / `end_pending(vector<Error>)`）。最后一个是有意不对称的：框架会填充一个 **空** 的 `field_path`，但不能覆盖调用者设置的值。请注意，`async_errors_` 每次重新验证时都会重新合并，而不是一次性消费，因此调用者设置的路径会在后续的源写入中持续存在。
- **`from_exception`**: 每个非空输入保留其原始 `exception_ptr`，包括 `UserError` 映射和非标准抛出。分类和显示文本可能会降级；原因仍可用。


迭代次数默认为每个模糊测试器 50,000 次；设置 `ARIA_FUZZ_ITERS=1000000`（可选地与 `ARIA_FUZZ_SEED` 一起）用于夜间构建 / 预发布运行。

---

## 8. 文档治理

每个错误模型协议的变更必须遵循以下流程：文档变更 → 代码变更 → 测试变更。任何新的 `ErrorKind` 必须首先在此处的 E-1 表中注册。
