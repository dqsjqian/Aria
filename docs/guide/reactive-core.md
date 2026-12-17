# 响应式核心

响应式核心是 Aria 的基础。每个可观察值、每个衍生计算、每个副作用都通过一个全局的有向无环图（DAG）流动。本章将介绍你每天都会用到的五个基本元素：

- **`Property<T>`** — 可观察的源节点
- **`Computed<T>`** — 自动跟踪的衍生值
- **`Effect`** — 自动跟踪的副作用反应
- **`Subscription`** — 任何观察的 RAII 句柄
- **`batch()` / `untracked()`** — 事务和逃生口工具

**包含:** `#include "aria/aria.hpp"`（伞头文件）或 `#include "aria/reactive/reactive.hpp"`

---

## Property\<T\>

`Property<T>` 是数据源，它拥有一个值，当值变化时进行通知，并在 `Computed` / `Effect` 内部自动跟踪读取操作。

### 基本用法

```cpp
#include "aria/aria.hpp"

aria::Property<std::string> name{"Alice"};
aria::Property<int> age{30};
aria::Property<bool> active{true};
```

### 读取

```cpp
// Auto-tracked: inside Computed/Effect, registers as dependency
std::string n = name.get();       // returns copy
const std::string& nr = name.get_ref();  // by ref, avoids copy

// Non-tracking: snapshot, never registers dependency
std::string snap = name.peek();
const std::string& snapr = name.peek_ref();

// Implicit conversion (same as get())
std::string s = name;
```

### 写入

```cpp
name.set("Bob");          // equality-gated: no-op if already "Bob"
name = "Charlie";         // operator= calls set()

// Mutate-in-place: always fires (cannot detect no-op)
aria::Property<std::vector<int>> items;
items.mutate([](std::vector<int>& v) { v.push_back(42); });
```

**相等性门控：** `set(v)` 当 `v == current` 时为无操作。下游观察者不会被通知。这会自动消除冗余操作。

### 观察变化

```cpp
// on_changed: fires on every change (not on initial bind)
auto sub = name.on_changed([](const std::string& val) {
    std::cout << "name is now: " << val << "\n";
});

// bind: fires immediately with current value, then on changes
auto sub2 = age.bind([](int val) {
    std::cout << "age: " << val << "\n";  // fires NOW with 30
});

// observe: receives (old_value, new_value)
auto sub3 = age.observe([](const int& old_val, const int& new_val) {
    std::cout << "age: " << old_val << " -> " << new_val << "\n";
});
```

所有三个返回一个 `Subscription`。丢弃它（或调用 `.release()`）以停止接收回调。

### 约束

- `T` 必须是 **可复制** 并且 **可比较相等**（`operator==`）
- `Property` 是 **不可复制、不可移动** 的 —— 其在 graph 中的标识与其地址绑定
- **单线程**：所有读写操作必须在 graph 线程上进行（调试版本会断言）

---

## Computed\<T\>

`Computed<T>` 从其他响应式节点获取其值。依赖关系是**自动发现**的——在计算函数内部调用的每个 `Property::get()` 或 `Computed::get()` 都会成为上游依赖。

### 基本用法

```cpp
aria::Property<double> subtotal{100.0};
aria::Property<double> tax_rate{0.08};

aria::Computed<double> total{[&] {
    return subtotal.get() * (1.0 + tax_rate.get());
}};
// total.get() == 108.0 right now

subtotal = 200.0;
// total.get() == 216.0 — recomputed automatically
```

### 条件依赖

依赖关系会根据执行的分支动态变化：

```cpp
aria::Property<bool> use_celsius{true};
aria::Property<double> celsius{25.0};
aria::Property<double> fahrenheit{77.0};

aria::Computed<double> display_temp{[&] {
    return use_celsius.get() ? celsius.get() : fahrenheit.get();
}};
// Currently depends on: use_celsius, celsius
// If use_celsius = false, next recompute depends on: use_celsius, fahrenheit
```

### 延迟计算与记忆化

- `get()` 返回 **缓存** 的值 —— 除非上游发生变化，否则不会重新计算
- 重计算仅在图刷新时按照拓扑顺序发生
- 如果重新计算的值等于之前的值，下游传播将停止（无闪烁）。

### 观察变化

接口与 `Property` 相同：

```cpp
auto sub = total.on_changed([](double val) { /* ... */ });
auto sub2 = total.bind([](double val) { /* ... */ });
auto sub3 = total.observe([](double old_v, double new_v) { /* ... */ });
```

---

## Effect

`Effect` 每当任意被跟踪的读取发生变化时运行一个副作用函数。等同于 MobX 的 `autorun`，SolidJS 的 `createEffect`，或 Svelte 5 的 `$effect`。

### 基本用法

```cpp
aria::Property<int> count{0};

aria::Effect logger{[&] {
    std::cout << "count = " << count.get() << "\n";
}};
// Prints "count = 0" immediately (eager first run)

count = 1;   // Prints "count = 1"
count = 2;   // Prints "count = 2"
```

### 停止并重启

```cpp
aria::Effect eff{[&] { /* ... */ }};
eff.stop();          // Disconnect from graph
// ... changes to upstreams are ignored ...
// Cannot restart — create a new Effect instead
```

### 转换为订阅

效果可以转移到一个 `SubscriptionBag` 中：

```cpp
aria::SubscriptionBag bag;
aria::Effect eff{[&] { /* ... */ }};
bag += std::move(eff).into_subscription();
// bag.release() or destruction disconnects the effect
```

---

## Subscription

统一的 RAII 句柄，用于任何观察 —— 反应图、信号、事件总线，全由一个类型实现。

```cpp
aria::Subscription sub = name.on_changed([](const std::string&) {});

sub.active();    // true
sub.release();   // disconnect now
sub.active();    // false
```

### SubscriptionBag

聚合持有者 — 一次性丢弃所有订阅：

```cpp
aria::SubscriptionBag bag;

bag += name.on_changed([](const std::string&) {});
bag += age.on_changed([](int) {});
bag += total.on_changed([](double) {});

bag.clear();     // Disconnects ALL at once
bag.size();      // 0
```

在 ViewModel 中，`track()` 通过内部的 bag 实现了相同的功能。

---

## batch()

将多个写入合并为一次刷新。观察者看到一次通知，而非 N 次。

```cpp
aria::Property<int> x{1};
aria::Property<int> y{2};

aria::Computed<int> sum{[&] { return x.get() + y.get(); }};

// WITHOUT batch: sum recomputes twice (glitch!)
x = 10;   // sum recompute: 10 + 2 = 12
y = 20;   // sum recompute: 10 + 20 = 30

// WITH batch: sum recomputes once
aria::batch([&] {
    x = 10;
    y = 20;
});
// sum recompute: 10 + 20 = 30 — one flush, no intermediate state
```

### BatchScope（RAII）

```cpp
{
    aria::BatchScope batch;
    x = 10;
    y = 20;
}
// Flush happens at scope exit
```

---

## untracked()

退出 Computed 或 Effect 内的自动跟踪：

```cpp
aria::Property<int> a{1};
aria::Property<int> b{2};

aria::Computed<int> c{[&] {
    // a is tracked, b is NOT
    int val = a.get();
    int snap = aria::untracked([&] { return b.get(); });
    return val + snap;
}};
// Changing b does NOT trigger recompute
// Changing a DOES trigger recompute
```

### UntrackedScope（RAII）

```cpp
aria::Computed<int> c{[&] {
    int val = a.get();
    int snap;
    {
        aria::UntrackedScope ut;
        snap = b.get();
    }
    return val + snap;
}};
```

---

## dep()

显式依赖提示 — "将 `x` 视为上游依赖，即使我未读取它"：

```cpp
aria::Property<int> click_count{0};

aria::Effect eff{[&] {
    aria::dep(click_count);  // Depend on it without reading
    std::cout << "something happened\n";
}};
```

很少需要 — `get()` 在 99% 的情况下会自动跟踪。

---

## CircularDependencyError

如果图检测到循环（A → B → A），它会抛出 `aria::CircularDependencyError` 而不是无限循环。这是一个硬错误，不是警告 — 修复循环。

---

## 接口速查

| Primitive | Kind | 产生 Value | 自动跟踪 | Eager First Run |
| ----------- | ------ | ---------------- | -------------- | ----------------- |
| `Property<T>` | 来源 | 是 | N/A（是源） | N/A |
| `Computed<T>` | Derivation | 是 | 是 | 是 |
| `Effect` | Reaction | 否 | 是 | 是 |
| `batch()` | Transaction | — | — | — |
| `untracked()` | 逃生口 | — | — | — |
| `dep()` | Hint | — | — | — |

---

## 延伸阅读

- [特性生命周期 →](feature.md) — `Property` 和 `Computed` 在特性中的使用
- [集合 →](collections.md) — `ObservableList<T>` 和派生视图
- [验证 →](validation.md) — `Validator<T>` 建立在 `Property` 之上
- [诊断协议 →](../reference/diagnostics.md) — 从响应式图中跟踪事件
