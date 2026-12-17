# Android 与 JNI 适配器

Aria 支持两种不同的 Android 集成方式。使用类型化的 `JniAdapter` 路径来处理传统的 Android `View` 对象；仅在 UI 主机（如 Jetpack Compose）没有可供 `BindingEngine` 绑定的可寻址视图对象时，才使用侧通道。

## 传统 Android View：使用强类型绑定

`JniAdapter` 实现了与其他第一方适配器相同的类型化的 `IViewAdapter` 接口。其宿主端契约测试固定了类的形状；AriaTools 中的 View 支持运行时实验室是行为的门禁。对于 Android `View` 支持的屏幕，应通过 `BindingEngine` 构造适配器并绑定属性和命令，不要使用字符串键的属性协议替换类型值。

```cpp
// Called on the Android UI thread with real android.view.View objects.
auto adapter = std::make_shared<aria::adapters::jni::JniAdapter>(env);
aria::binding::BindingEngine engine(adapter);

aria::adapters::jni::JniView name_view(env, name_edit_text);
aria::adapters::jni::JniView submit_view(env, submit_button);
aria::adapters::jni::JniView status_view(env, status_text_view);

engine.bind_text(vm.name, name_view);                    // EditText ↔ Property<string>
engine.bind_command(vm.submit, submit_view);             // Button → Command
engine.bind_text_oneway(vm.status, status_view);         // Property/Computed → TextView

// Managed listeners call JNI entry points that forward through the same wrappers:
adapter->notify_text_changed(name_view, new_text);
adapter->notify_click(submit_view);
```

`on_*_changed` 安装 C++ 订阅；Java/Kotlin 监听器通过对应的 `notify_*` 方法将原生事件转发。监听器所有权保留在 Android，而 `BindingEngine` 保持类型化。

`JniView` 拥有一个 JNI 全局引用，因此其 C++ 封装必须遵循原生屏幕的生命周期。端到端的 View-backed 实验室属于 [AriaTools](https://github.com/dqsjqian/AriaTools)，Aria 的旗舰跨平台应用，适用于 Qt、iOS、Android 和 Web。

## 列表与 RecyclerView

`JniListSource<T>` 是 Android 中对应 Qt6 的 `ObservableListModel`、UIKit 的 `ObservableTableSource` 以及 AppKit 表格源的类。它接受任何满足 `aria::ListSourceOf<L, T>` 的源 —— `ObservableList`、`FilteredList`、`SortedList`、`MappedList`、`DistinctList`、`PagedList`、`GroupedList` —— 并将 `ListChange<T>` 事件转换为 RecyclerView 的通知：

| `ListChangeKind` | RecyclerView 调用 |
| --- | --- |
| `Insert` | `notifyItemInserted(position)` |
| `Remove` | `notifyItemRemoved(position)` |
| `Replace` | `notifyItemChanged(position)` |
| `ItemChanged` | `notifyItemChanged(position)` |
| `Move` | `notifyItemMoved(from, to)` |
| `Reset` | `notifyDataSetChanged()` |

行保持为 `std::shared_ptr<T>`，因此项身份——以及因此的选择和逐行差异比较——在跨语言传输后仍得以保留。**不要**将项合并为一个字符串并在 Kotlin 中拆分：这会丢弃该桥接器存在的目的。

桥被分为两部分，这种分割是有意为之的：

- **`JniListSource<T>`** (`JniListSource.hpp`) 拥有快照和差异计算，并且**没有 `<jni.h>` 依赖**。因此其行运算在普通的宿主测试套件（`jni_list_source` 在 `ctest`）中运行，不同于此适配器的其余部分，它们只能在没有活 VM 的情况下进行静态断言。
- **`JniRecyclerNotifier`** (`JniRecyclerNotifier.hpp`) 是 JNI 部分：它持有一个全局引用到托管的 `RecyclerView.Adapter`，一次解析 `notifyItem*` 方法 ID，并暴露 `sink()`。

```cpp
// On the Android UI thread. `adapter` is the Kotlin RecyclerView.Adapter.
auto notifier = std::make_shared<aria::adapters::jni::JniRecyclerNotifier>(
    env, adapter);
// Check during bring-up: a failed method lookup silently drops updates.
if (!notifier->valid()) { /* report and bail */ }

auto rows = std::make_unique<aria::adapters::jni::JniListSource<Movie>>(
    vm.movies, notifier->sink());
```

然后将托管适配器的重写方法通过 JNI 原样转发：

| Kotlin 重写方法 | C++ 调用 |
| --- | --- |
| `getItemCount()` | `rows->item_count()` |
| `onBindViewHolder(holder, position)` | `rows->at(position)` |

`at()` 返回 `nullptr` 而不是抛出异常，因为管理端可能会查询一个已被待处理通知移除的行。`reload()` 会从源重新同步并触发一次 `notifyDataSetChanged()` —— 这是适配器在配置变更后重新附加时的逃生口。

两个契约需要明确说明：

- **线程约束。** RecyclerView 必须在主线程的消息循环中修改。`JniListSource` **不会**切换线程：Aria 不提供消息循环抽象，这也超出了适配器的职责。接收器在发出变更的线程执行。若生产方可能在后台发出变更，请用 lambda 包装 `sink()`，将任务投递给 `Handler`。发出变更时就已取得 `shared_ptr<T>`，因此延迟执行的接收器仍能访问当时的行。
- **`notifyItemMoved` 接收原始的 `(from, to)` 对。** 与 `QAbstractItemModel::beginMoveRows` 不同，它在向下移动时不需要 `+1` 的调整。这一点由一个测试固定，因为它是一个经典的端口错误。

`JniRecyclerNotifier` 必须在其所属的 `JniListSource` 的生命周期内存活。

## Compose：通过独立通道传递状态

组合状态不暴露可寻址的 Android `View` 实例，因此类型化的视图适配器不是组合项的合适桥梁。相反，可以使用旁路通道：

1. 在 C++ ViewModel 中保持响应式状态；
2. 订阅相关属性；
3. 通过 JNI 将更新前向传输到类型化的 Kotlin `StateFlow` 容器中；
4. 让 Compose 收集这些流并重新组合。

将此桥接器的作用域限制在 Compose 边界内。它并非 `JniAdapter` 的通用替代方案，应用代码应保留原生类型，而非通过单一字符串映射传递无关属性。

## 构建 Android 框架

先决条件：

- Android NDK 29 及以上（Clang 20）
- CMake 3.22+（随 Android SDK 一起提供）

```bash
python3 scripts/build.py --platform android --ndk <ndk-path>
```

对于一个可运行的 Android 应用程序和基于 View 的类型适配器实验室，请遵循 [AriaTools](https://github.com/dqsjqian/AriaTools) 中的构建说明。
