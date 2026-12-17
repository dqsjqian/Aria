# 视图绑定

`BindingEngine` 将状态和命令连接到控件上。应在图形宿主中使用，而非共享特性。CLI 或自动化任务可直接调用命令并订阅状态。对于来自其他线程的回调，需配置分发器并选择显式分发策略。

**包含：** `#include "aria/binding/binding_engine.hpp"`

---

## BindingEngine

### 创建绑定引擎

```cpp
#include "aria/binding/binding_engine.hpp"

// The engine always needs an adapter — it is the only way it can reach
// your UI toolkit. `adapter` here is a std::shared_ptr<IViewAdapter>,
// e.g. std::make_shared<aria::adapters::QtAdapter>().

// Simplest: direct dispatch (single-threaded, no marshal)
aria::binding::BindingEngine engine{adapter};

// Production: SmartMarshal — auto-posts from background threads
aria::binding::BindingEngine engine(adapter, dispatcher,
    aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);
```

### 分发策略

| 策略 | 状态到视图的路径 | 使用场景 |
| -------- | --------------- | ---------- |
| `Direct` | 同步，同一线程 | 单线程应用、测试 |
| `SmartMarshal` | 直接在 UI 线程上执行，从后台线程发布 | 生产级应用应避免使用未初始化的变量，确保所有对象在使用前被正确构造，并在不再需要时及时释放资源，以防止内存泄漏和未定义行为。 |
| `AlwaysPost` | 始终通过调度器发送消息。 | 测试需要确定性的执行顺序 |

---

## 单向绑定：状态 → 视图

### bind_text_oneway

```cpp
aria::Property<std::string> status{"Ready"};

engine.bind_text_oneway(status, label_view);
// label displays "Ready"; updates when status changes
```

### bind_visible / bind_enabled

```cpp
aria::Property<bool> has_items{true};

engine.bind_visible(has_items, list_container);
engine.bind_enabled(can_submit, submit_button);
```

### bind_int_oneway / bind_double_oneway

```cpp
aria::Property<int> count{0};
aria::Property<double> progress{0.75};

engine.bind_int_oneway(count, badge_view);
engine.bind_double_oneway(progress, progress_bar);
```

### bind_text_projected

将任意 `Property<T>` 通过一个 `T -> std::string` 的投影转换为只读文本视图。这是轻量级的单向替代方案，用于视图从不写回的情况（如标签、状态行），与完整的双向 `Converter` 相比：

```cpp
aria::Property<int> unread{3};

engine.bind_text_projected(unread, badge_label,
    [](int n) { return std::to_string(n) + " new"; });
// label shows "3 new"; re-renders whenever `unread` changes
```

### bind_optional_text

将一个 `Property<std::optional<T>>` 绑定到只读文本视图。当 optional 包含值时，通过投影进行渲染；当其为 `std::nullopt` 时，视图显示 `empty_text`（默认为空字符串）。

```cpp
aria::Property<std::optional<std::string>> user{std::nullopt};

engine.bind_optional_text(user, welcome_label,
    [](const std::string& name) { return "Welcome, " + name; },
    "(signed out)");
// nullopt → "(signed out)"; user = "Alice" → "Welcome, Alice"
```

> **设计上与异步无关。** 两个辅助函数纯粹作用于 `Property<T>`，因此 `BindingEngine` 在 API 层面与 `aria-async` 保持解耦（引擎从未提及 `AsyncCommand` 类型）。它们是渲染 `AsyncCommand` 可观察属性的惯用方式——使用 `bind_text_projected` 渲染 `last_error_message`（一个 `Property<std::string>`），使用 `bind_optional_text` 渲染 `last_result`（一个 `Property<std::optional<R>>`），而无需向 `BindingEngine` 教授协程。若视图可能先消失，可将取消绑定到 `bind_view_lifetime(view, callback)`（L-38.1）。捕获取消句柄，而非短生命周期控件的引用。所属线程还必须拒绝取消前已发布的过时结果。

### 自定义宿主

对于一个新的图形工具包，将原生句柄封装在 `IView` 中，实现所需的 `IViewAdapter` 操作或从 `ViewAdapterBase` 开始，并在其所属线程上绑定控件。在句柄过期前释放原生监听器。使用共享的 `aria/binding/testing/adapter_conformance.hpp` 套件和一个真实的控件来检查双向操作、回声抑制和视图销毁（L-39）。控制台宿主可以直接调用命令并观察结果，无需适配器。

---

## 双向绑定：状态 ↔ 视图

双向绑定在两个方向上同步：状态变化更新视图，而视图中的用户输入会写回状态。

### bind_text

```cpp
aria::Property<std::string> query{""};

engine.bind_text(query, search_input);
// Typing in search_input → query.set(text)
// query.set("hello") → search_input displays "hello"
```

### bind_bool

```cpp
aria::Property<bool> dark_mode{false};

engine.bind_bool(dark_mode, toggle_switch);
```

### bind_int / bind_double

```cpp
aria::Property<int> quantity{1};
aria::Property<double> price{9.99};

engine.bind_int(quantity, spin_box);
engine.bind_double(price, price_input);
```

---

## 命令绑定（Command Bindings）

### bind_command (无参数)

```cpp
aria::Command<> save{[&] { do_save(); }};

engine.bind_command(save, save_button);
// Button click → save.execute()
// save.can_execute() drives button.enabled automatically
```

### bind_command (参数化)

```cpp
aria::Command<std::string> open{[&](const std::string& path) { /* ... */ }};

engine.bind_command(open, button, "documents/report.pdf");
// Button click → open.execute("documents/report.pdf")
```

---

## 转换器

当状态类型与视图类型不匹配时，您有两个选择。

### 单向显示：`bind_text_projected`

对于只读标签，传递一个普通投影函数（`T -> std::string`）。无需反向解析，也不需要 `Converter`。

```cpp
aria::Property<bool> is_admin{true};

// Bool → string for display
engine.bind_text_projected(is_admin, role_label,
    [](bool v) -> std::string { return v ? "Admin" : "Guest"; });
```

### 双向：`bind_text_converted`

当视图也需要写回时，提供一个 `Converter<T, std::string>`：

```cpp
#include "aria/binding/converter.hpp"

aria::Property<int> quantity{1};

auto conv = aria::binding::converters::int_to_string();
engine.bind_text_converted(quantity, quantity_field, conv);
```

在 View → Model 方向，内置转换器通过 `try_to_model`（返回 `std::nullopt`）或抛出 `ConversionError` 报告无法解析的输入；在这两种情况下，引擎**跳过模型写入**，因此先前的值保持权威，而不是被默认构造的值覆盖。

### 内置转换器

所有内容均位于 `aria::binding::converters` 中，并返回一个 `Converter<T, U>`：

| 工厂 | From | To |
| --------- | ------ | ---- |
| `identity_string()` | `string` | `string` |
| `int_to_string()` | `int` | `string` |
| `double_to_string(int precision = 2)` | `double` | `string` |
| `bool_to_yes_no()` | `bool` | `string` (`"yes"` / `"no"`; 解析 `yes`/`true`/`1` 和 `no`/`false`/`0`) |

对于其他情况，请直接构造一个 `Converter<T, U>`（当绑定是一向量时，使用 `bind_text_projected`）。

---

## 反馈环抑制

双向绑定可能产生一个循环：状态变化 → 视图更新 → 视图回调 → 状态设置（相同值）。引擎会自动抑制这种情况：

1. 当将一个值从 State 推送到 View 时，引擎会将该绑定标记为“正在写入”。
2. 输入的 View → State 回调检查此标志，若已设置则跳过
3. Result: 没有无限的 ping-pong

---

## 视图生命周期

视图可以在引擎销毁之前被销毁。当视图被销毁时：

1. `IView::on_destroy` 会触发
2. 引擎释放该视图的所有绑定
3. 后续属性更改静默地跳过已死的视图
4. 其他同引擎的绑定保持活动状态

```cpp
// View destroyed (e.g. user closes panel)
panel->close();  // triggers on_destroy

// Property changes no longer attempt to update panel
status.set("Done");  // no crash, no dangling reference
```

---

## 清除所有绑定

```cpp
engine.clear();  // Releases every binding in one shot
```

在引擎的析构函数中自动调用。

---

## IViewAdapter / IView

平台适配器通过实现 `IViewAdapter` 来教导引擎如何与原生控件进行通信：

- `IView` — 表示一个单一的原生控件（文本获取/设置、可见性、启用状态、销毁回调）
- `IViewAdapter` — 一个工厂，用于创建平台控件的 `IView` 封装器

请参阅适配器指南以获取平台特定的实现：
- [Qt6 →](adapters/qt6.md)
- [AppKit →](adapters/appkit.md)
- [UIKit →](adapters/uikit.md)
- [JNI / Android →](adapters/jni.md)

---

## 速查表

引擎随附的每个绑定，包括其方向和接受的源类型。两个规则解释整个表格：

- **单向（State → View）绑定接受任何只读的响应式源** — `Property<T>` *或* `Computed<T>`（正式而言，任何满足 `aria::ReadOnlyReactive` 的类型）。派生值不需要镜像属性。
- **双向绑定仅接受 `Property<T>`。** 一个 `Computed` 没有写回路径，因此传递一个会导致编译错误，而不是静默丢弃编辑。

### 标量绑定（Scalar bindings）

| 方法 | Direction | 来源 | 查看通道 |
| -------- | ----------- | -------- | -------------- |
| `bind_text` | 双向沟通/交流 | `Property<string>` | 请提供需要翻译的文本内容。 |
| `bind_text_oneway` | 状态 → 视图 | `Property<string>` / `Computed<string>` | 标签文本 |
| `bind_bool` | 双向沟通/交流 | `Property<bool>` | 复选框 / 开关 |
| `bind_bool_oneway` | 状态 → 视图 | `Property<bool>` / `Computed<bool>` | 复选框 / 开关 |
| `bind_int` | 双向沟通/交流 | `Property<int>` | 旋转框/滑块 |
| `bind_int_oneway` | 状态 → 视图 | `Property<int>` / `Computed<int>` | 旋转框 / 进度条 |
| `bind_int64` | 双向沟通/交流 | `Property<int64_t>` | 64位数值输入 |
| `bind_int64_oneway` | 状态 → 视图 | `Property<int64_t>` / `Computed<int64_t>` | 64位数值显示 |
| `bind_uint64` | 双向沟通/交流 | `Property<uint64_t>` | 无符号数值输入 |
| `bind_uint64_oneway` | 状态 → 视图 | `Property<uint64_t>` / `Computed<uint64_t>` | 无符号数值显示 |
| `bind_float` | 双向沟通/交流 | `Property<float>` | 滑块 / 不透明度 |
| `bind_float_oneway` | 状态 → 视图 | `Property<float>` / `Computed<float>` | 滑块 / 不透明度 |
| `bind_double` | 双向沟通/交流 | `Property<double>` | 滑动条 / 双精度旋转框 |
| `bind_double_oneway` | 状态 → 视图 | `Property<double>` / `Computed<double>` | 数值显示 |

### 文本投影与转换

| 方法 | Direction | 来源 | 说明 |
| -------- | ----------- | -------- | ------- |
| `bind_text_projected` | 状态 → 视图 | 任何 `ReadOnlyReactive` 类型的 `T` | 通过 `T → string` 渲染；日常的 "格式化标签" 绑定 |
| `bind_optional_text` | 状态 → 视图 | 任何 `ReadOnlyReactive` 的 `optional<T>` | 通过 `T → string` 显示 `*opt`，遇到 `nullopt` 时显示 `empty_text` |
| `bind_text_converted` | 双向沟通/交流 | `Property<T>` | 完整的 `Converter<T, string>`，将文本解析回 `T` |
| `bind_text_converted_oneway` | 状态 → 视图 | 任何 `ReadOnlyReactive` 类型的 `T` | 使用仅 converter 的 `to_view` |

### 状态、命令、生命周期

| 方法 | Direction | 来源 | 说明 |
| -------- | ----------- | -------- | ------- |
| `bind_visible` | 状态 → 视图 | `Property<bool>` / `Computed<bool>` | 本质上是单向的——视图永远不会将可见性写回。 |
| `bind_enabled` | 状态 → 视图 | `Property<bool>` / `Computed<bool>` | 本质上是单向的 |
| `bind_command` | 视图 → 状态 | `Command<Args...>` | 点击 → `execute(args...)`；同时从 `can_execute(args...)` 驱动 `enabled`。 |
| `bind_view_lifetime` | — | `std::function<void()>` | 在视图销毁（或引擎销毁）时触发一次；用于取消正在进行的异步工作 |
| `adopt` | — | `Subscription` | 传递一个任意的订阅给视图的每个视图桶，视图销毁时释放。 |

> **当没有合适的绑定时**，手动写出 `on_changed`，并将结果 `Subscription` 交给 `adopt(view, std::move(sub))`。这使得生命周期故事与真实绑定完全一致 —— 在视图销毁时释放，并避免了通常需要长期存在的订阅向量作为变通方法的问题。
>
> 组合标签是常见情况：一个绑定只有一个来源，因此一个读取两个值的标签要么在组合它们的特性上获得一个`Computed`（此时它是一个单行的`bind_text_oneway`），要么保持手动的`on_changed` + `adopt`。

### 绑定一个派生值

```cpp
// feature
Property<double> bill{20.0};
Property<int>    people{2};
Computed<double> per_person{[this] { return bill.get() / people.get(); }};

// View — Computed binds directly; no mirror Property, no manual on_changed.
engine.bind_text_projected(vm.per_person, label,
    [](double v) { return std::format("¥ {:.2f}", v); });

engine.bind_text(vm.per_person, input);   // ✗ compile error: not writable
```

---

## 延伸阅读

- [特性生命周期 →](feature.md) — 共享状态和操作
- [响应式核心 →](reactive-core.md) — `Property` 和 `Command` 是绑定所消费的。
- [生命周期与线程 →](../reference/lifecycle.md) — 线程亲和性与分发策略

## 适配器如何处理工作线程的回调

对于 HTTP 输入，使用图所属线程的调度器构造引擎，并采用 `BindingEngine::DispatchPolicy::SmartMarshal`（或 `AlwaysPost`）。这些策略适用于双向绑定，包括转换后的文本和命令。`Direct` 需要回调已在图线程上运行。保持绑定的设置、销毁、Property 和 Command 的生命周期在该线程上。若视图绑定在交付前被清除或销毁，则已发布的输入将被丢弃。
