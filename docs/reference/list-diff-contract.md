# 列表变更契约

> 本文件是 **列表变更语义** 的权威参考。任何满足 `aria::ListSource` 概念（`ObservableList<T>` / `FilteredList<T>` / `SortedList<T>` / `MappedList<S,T>` 以及任何未来派生的列表）的类型 MUST 发出 `ListChange<T>` 事件，并遵循此协议。每个列表消费者 MUST 根据这些规则解释事件流，无论是否附加了 UI。
>
> 与 [`lifecycle.md`](./lifecycle.md)、[`api-style.md`](./api-style.md) 和 [`error-model.md`](./error-model.md) 一起，本文件构成了框架的契约文档系列。每个契约项均以 `D-N` 编号，以便代码、测试和 CHANGELOG 直接引用。

为在不同 UI 之间保持列表同步，每个适配器都需要以下保证：

1. **自包含**：每个事件可以独立解释，无需扫描历史记录。
2. **确定性顺序**：一批次突变的事件序列是**完全确定的** —— 没有实现定义的顺序。
3. **可消耗的**：任何适配器使用相同的代码消费相同的事件 —— 无论源是真实的 `ObservableList`、衍生列表还是测试假数据。

---

## 1. ListChangeKind 协议

### D-1: 六值枚举，不可重排

```cpp
enum class ListChangeKind {
    Insert,       // single-item insert
    Remove,       // single-item remove
    Replace,      // single-item replacement
    ItemChanged,  // T's own on_changed fired
    Reset,        // replace the whole mirror with snapshot
    Move,         // single-item position change
};
```

数值的顺序是稳定的 —— **永远不会重排**，新条目只能追加。原因：该枚举跨越了 ABI 边界（`abi::SignalErased` 多播 `ListChange<T>`）；重排将破坏二进制兼容性。

### D-2: ListChange<T> 字段语义

```cpp
template<class T>
struct ListChange {
    ListChangeKind kind;
    std::size_t index = 0;
    std::shared_ptr<T> item;
    std::size_t from_index = 0;
    std::shared_ptr<const std::vector<std::shared_ptr<T>>> snapshot;
};
```

| `kind` | `index` 表示一个索引值，用于标识数组、容器或序列中的特定元素位置。 | `item` 表示一个被管理的对象，通常用于资源管理或容器中，其生命周期由关联的智能指针或容器控制。 | `from_index` |
| --- | --- | --- | --- |
| `Insert` | 插入到接收器镜像中的位置 | 拥有该插入元素的句柄 | 0 |
| `Remove` | 移除前在镜像中的位置 | 拥有被移除元素的句柄 | 0 |
| `Replace` | 替换元素的位置 | 拥有新元素的句柄 | 0 |
| `ItemChanged` | 元素在镜像中的位置 | 拥有该元素的句柄 | 0 |
| `Reset` | 0 | 空 | 0 |
| `Move` | 移动后在镜像中的位置 | 拥有该移动元素的句柄 | 移动前的位置 |

`Reset` 始终携带一个非空的 `snapshot`，包括对于空列表的情况。其他类型不携带 snapshot。该 snapshot 包含完整的替换序列，而非另一系列编辑。

### D-3: 事件负载拥有其元素

复制一个事件会保留其 `item` 或 `snapshot`，因此适配器可以在线程间排队该事件而无需从源借用元素。所指向的 `T` 仍是一个共享的、可能可变的对象：拥有一个事件保留了身份和生命周期，而不是每个字段的深层历史副本。

消费者必须使用 `change.item` 和 `change.snapshot` 来解释事件。它们不得通过获取 `source.at(change.index)` 或之后的源快照来恢复事件负载。源可能已经包含后续的批量编辑或由更早观察者进行的递归突变。

---

## 2. 事件排序协议

### D-10: 单项操作发出恰好一个事件

| API | 事件 |
| --- | --- |
| `push_back(x)` / `emplace_back(...)` / `insert(pos, x)` | 1 × 插入 |
| `remove_at(i)` / `remove_first(pred)`（当匹配时） | 1 × Remove |
| `replace_at(i, x)` | 1 × 替换 |
| `move(from, to)`（from != to 且两者均在范围内） | 1 × Move |
| `clear()` | 1 × Reset |
| `T::on_changed` 会触发（仅当 T 暴露该方法时） | 1 × ItemChanged |

当 `from == to` 或索引越界时，`move(from, to)` **不发出**事件。

### D-11: 批处理事件使用增量镜像坐标

批量操作高效地提交结构变更，随后按顺序交付编辑流。将每个事件应用到应用所有先前事件的结果上；生产者可能已经持有最终的批次状态。

- `insert_range(0, [a, b, c])` 依次发出 `Insert(0, a)`、`Insert(1, b)`、`Insert(2, c)`。
- `remove_range(1, 2)` 对 `[A, B, C, D]` 发出 `Remove(1, B)` 和 `Remove(1, C)`。接收器的镜像变为 `[A, C, D]`，然后变为 `[A, D]`。
- 每个批次在分发前被排队。可重入的编辑被追加到已提交批次之后，并在当前分发完成后进行分发。

这允许对整个范围进行一次向量插入或压缩，同时为每个适配器保持确定性的流。回调期间的源读取是实时读取；事件坐标属于接收器的镜像。

### D-12: Reset 替换完整的镜像

在调用 `Reset` 时，将镜像替换为 `*change.snapshot`。替换内容可能非空，例如在派生视图重建之后。无需后续插入操作来描述该快照。`clear()` 发出一个空快照。

### D-13：ItemChanged 是尽力而为的，仅当 T 符合约定时才适用

`ObservableList<T>` 仅在 `T` 暴露 `Subscription on_changed(std::function<void(const T&)>)` 时为每个项安装一个订阅。每个不同的对象句柄安装一个订阅。如果同一对象占据多个行，ItemChanged 会为每个有效的出现发出一次通知，使用通知生成时冻结的索引。`Property<U>` 及其相关类型符合此条件；用户自定义类型如果没有该签名，则永远不会收到 `ItemChanged` 事件 —— 这是设计如此，而非错误。

ItemChanged 事件在派生列表（FilteredList / SortedList / MappedList）上并不一定与上游事件 1:1 地对应。
- `FilteredList` 仅对通过其谓词的元素转发 ItemChanged。
- `MappedList` 重新映射元素并发出 Replace 以使用新的拥有句柄，因此下游镜像采用新的对象标识。
- `SortedList` 在值改变其排序位置时，在目标位置发出 Move 后接 ItemChanged，二者属于同一有序批次。值改变位置但保持原有位置时，仅发出 ItemChanged。

派生列表的具体说明：参见 D-30。

### D-14: `reconcile` 产生一个正常的事件流，从不引入新的语义。

`ObservableList<T>::reconcile(next, key_of)` 将列表调整至一个全新的序列。它**不引入新的事件类型和新的索引规则**：它驱动普通的修改器，因此每个发出的值已遵守 D-1、D-2 和 D-11 "as observed" 索引规则。

为什么需要它：其他所有可变操作都是命令式的（调用者显式指定操作），但服务器端数据以声明式方式到达——整个新数组，没有任何关于什么发生了变化的指示。替代方案是 `clear()` + `insert_range`，这会发出 Reset 通知，导致观察者丢失其选中项、滚动位置和行动画（D-12），或者需要用户手动实现差异比较，迫使调用者跟踪 `move(from, to)` 操作所使用的中间坐标系。

保证：

1. **身份** 由 `key_of` 决定（默认为元素的地址）。具有相同键的元素在 reconciles 中是同一逻辑行。
2. **事件映射**:
   - 键之前存在，之后不存在 → `Remove`
   - 键在之前不存在，之后存在 → `Insert`
   - 键仍在但句柄不同 → `Replace`
   - 键值保留，位置不同 → `Move`（从不执行 `Remove` + `Insert`，因此符合 DE5 的适配器会保持其行动画效果）
   - key survives, handle 和 position 相同 → **无事件**
3. **批次的原子性**：整个 reconcile 操作持有 `emit_seq_`，因此即使另一个线程在写入，观察者仍能看到一个不间断且正确排序的事件运行。如果下游 `Computed` 值应在最后一次性重新计算，请将调用包装在 `reactive::batch` 中。
4. **无误触发重置**：一次 reconcile 仅在 `next` 包含重复键且键控算法无法表示时发出 `Reset`。此时会降级为干净重建，而非错误地进行差异比较。同步的 reconcile 不发出任何内容并返回 0。
5. **返回值**是发出的事件数目。

一个未改变的序列或仅追加更新的预期工作量为 O(n)。任意重新排序可能需要 O(n²) 的时间，因为需要查找后缀并进行向量移动，这些操作是线性的。这是一种键序列的协调，而不是最小编辑距离算法。空的目标句柄会被忽略。重复的目标键将生成一个空的 Reset，然后进行插入操作，所有操作都在同一个有序批次中完成。

---

## 3. 重入语义

### D-20: 取消订阅、订阅以及可重入编辑

每个 fanout 在调用前会快照其订阅者并检查连接活动。断开一个后续订阅者会阻止其在当前 fanout 中的回调；一个已经在其他线程上执行的回调可能会完成。没有用户回调或捕获析构函数在信号注册表锁下运行。

列表信号会将嵌套的突变序列化，在其当前扇出范围以及任何已排队的批次之后处理。它们不会在旧事件之前递归地提前交付嵌套的编辑。响应式批处理是独立的，用于控制依赖图的刷新。

新订阅者会跳过其订阅之前已提交的事件，包括已排队批次中剩余的事件。这使得在观察者内部创建的视图可以从当前源快照初始化，而无需重复播放旧批次。通过单独的 `snapshot()` 和 `observe()` 调用来进行初始化时，仍需对并发写入进行序列化；这两个调用不是原子操作。

### D-21: 从处理程序抛出的异常会被吞没

从 `TypedSignal::connect` 安装的处理程序中逃逸的异常将被调用者捕获（与 [`lifecycle.md`](./lifecycle.md) L-13 / **S-32** 一致）。理由是：一个行为异常的处理程序不应阻止后续处理程序运行——观察者必须自行捕获并处理其异常。

---

## 4. 派生列表契约

派生列表（FilteredList / SortedList / MappedList）仍会在其自身的 emit 流上遵守 **D-1 ... D-13**，但它们的事件并不一定与上游事件一一对应。

### D-29: 用户投影回调和恢复

映射列表（MappedList）的映射器、过滤列表（FilteredList）的谓词和排序列表（SortedList）的比较器在视图的读/写锁之外运行，因此可以读取视图。嵌套的源编辑和策略替换遵循当前的更新，而不是与其部分构造的投影交错执行。

当投影回调在源更新期间抛出时，ABI回调边界报告失败并保持之前的投影有效。视图保留其已消费的源事件。稍后的成功事件（或 FilteredList/SortedList 的策略替换）会从该镜像重建，并在增量交付恢复前发出一个拥有 Reset 快照。应用对象上的回调副作用无法回滚。

### D-30: FilteredList

- 上游 `Insert(idx, x)`：如果 `predicate(x)` 为 true，则发出 `Insert(filtered_idx, x)`；否则不发出。
- 上游 `Remove(idx, x)`：如果 `x` 在过滤视图中，则发出 `Remove(filtered_idx)`；否则不执行任何操作。
- Upstream `Replace(idx, new)`: 发出 0/1/2 个事件，具体取决于 `old` 和 `new` 的谓词结果（精确映射见 `filtered_list.hpp`）。
- 上游 `ItemChanged(idx, x)`: 断言结果可能翻转 → 发出 Insert / Remove / ItemChanged。
- Upstream `Reset`：发出 `Reset`。
- 上游 `Move`：过滤后的顺序遵循源顺序 → 可能发出 `Move`，也可能发出空值（取决于元素是否在过滤视图中）。

### D-31: 排序列表

- 上游 `Insert(idx, x)`：在排序视图中定位正确位置并发出 `Insert(sorted_idx, x)`。
- 上游 `Remove`：发出 `Remove(sorted_idx)`。
- 上游 `ItemChanged` 改变顺序时，会在目标位置发出 Move 后接 ItemChanged。因此下游的谓词和映射器会看到新的位置和改变的值。
- Upstream `Reset`：发出 `Reset`。
- 上游 `Move`：**通常不可观察**在排序视图中 —— 排序已经重新排列了元素，因此物理上游移动不一定改变排序顺序。

### D-32：MappedList<Source, Target>

- 映射保持位置不变。插入、删除、替换和移动操作保留其对应的镜像坐标。
- ItemChanged 重新映射源元素并发出 Replace 以新的目标句柄。Reset 携带完整的映射快照。

---

## 5. ListSource 概念

### D-40: ListSource 是适配器边界

```cpp
template<typename L, typename T>
concept ListSourceOf = requires(L& l, std::function<void(const ListChange<T>&)> fn,
                                 std::size_t i) {
    { l.observe(std::move(fn)) } -> std::same_as<Subscription>;
    { l.size() }                 -> std::convertible_to<std::size_t>;
    { l.at(i) }                  -> std::convertible_to<std::shared_ptr<T>>;
    { l.snapshot() }             -> std::convertible_to<std::vector<std::shared_ptr<T>>>;
};
```

任何接受列表作为`template<ListSource L>`的适配器都会自动遵守 D-1 ... D-32。适配器不得专门针对具体源类型进行特化——每个内置的派生列表都保证相同的契约。

### D-41: 派生列表组合

每个派生列表都将源作为受约束于 `ListSourceOf<Source, T>` 的模板参数，缺省为 `ObservableList<T>`。

```cpp
template<typename T, typename Source = ObservableList<T>>
    requires ListSourceOf<Source, T>
class FilteredList { ... };
```

这意味着一个派生列表本身也是另一个列表的合法来源，因此可以表达出流水线：

```cpp
auto evens  = aria::filtered(src,   [](const Row& r) { return r.v % 2 == 0; });
auto unique = aria::distinct<int>(evens, [](const Row& r) { return r.v; });
auto asc    = aria::sorted(unique,  [](auto& a, auto& b) { return a.v < b.v; });
auto page= aria::paged(asc, /*page_size=*/20);
```

保证：

1. **传播是传递的** —— 对根列表的修改会传播到链的末端，每个阶段应用自身的转换，并如往常一样按 D-1/D-2/D-11 发出信号。
2. **生命周期是传递的** — 每个阶段都持有其源的强 `shared_ptr`，因此持有最后一个阶段将使整个链保持活动。中间句柄可能被丢弃。
3. **单层使用的语义不变。** 默认源类型意味着现有写法（`FilteredList<Row> f{src, pred};`）不会受到影响。

优先使用 `filtered()` / `sorted()` / `paged()` / `mapped<Target>()` / `distinct<Key>()` / `grouped<Key>()` 工厂辅助函数：它们推导源类型，因此无需显式写出链式结构（如 `SortedList<Row, FilteredList<Row>>` 等）。

注意顺序：组合多个重新排序的阶段（例如 `sorted -> sorted`）是合法的，但毫无意义——最后一个阶段会覆盖前面的排序结果。组合执行不同操作的阶段。

---

## 6. 合规套件 — 任何列表实现的自我验证工具

### D-50: `<aria/testing/list_conformance.hpp>`

任何**新的衍生列表实现**（或测试假对象）都必须通过框架提供的符合性测试套件。该套件以`<ListSource L>`为模板参数，并将D-1至D-32中每个可机械验证的事实转换为doctest测试用例。

- 适配器测试通过调用 `aria::testing::run_list_source_conformance<L>(factory)` 自动运行每个测试用例。
- `factory` 是一个 `() -> shared_ptr<L>` 可调用对象，每次调用都会生成一个新的空 `L`。
- 该套件驱动插入/删除/替换/移动/重置/批量操作，并断言发出的事件序列与契约一致。

### D-51: 今天通过的实现方案

- `ObservableList<T>` — 由其直接支持；符合性作为其真实来源。
- `FilteredList / SortedList / MappedList` — 由专为 D-30 / D-31 / D-32 编写的测试覆盖。
- 任何未来的派生列表（包括 P1 路线图项目，如 `GroupedList` / `WindowedList`）必须在合并请求中运行一致性测试套件。

---

## 7. 反模式

| # | 反例 | 后果 | 正确的做法是确保所有线程在访问共享数据时都进行适当的同步，以避免数据竞争和未定义行为。 |
| --- | --- | --- | --- |
| DE1 | 观察者仅保留 `change.item.get()` 供后续帧使用 | 释放拥有该事件的句柄可能会销毁该元素 | 保留共享句柄或事件 |
| DE2 | 观察者使用实时源大小解释事件 | 源可能已经包含后续的修改 | 对一个增量镜像应用编辑修改 |
| DE3 | 观察者使用 `list.at(idx)` 恢复任何事件负载 | 索引行可能已经发生变化 | 使用拥有权的 `item` 或重置 `snapshot` |
| DE4 | 在 emit 回调中抛出异常会导致未定义行为。 | 异常被吞没但可能仍会破坏后续处理程序观察到的状态 | 应在处理程序内部使用 try/catch。 |
| DE5 | 将 `Move(to=2, from=5)` 视为 `Remove(5) + Insert(2)` | 适配器丢失了“这是一个移动操作，而非销毁”信号 | 适配器必须区分 Move 与 Remove+Insert |
| DE6 | 在 `ItemChanged` 回调内部，将元素的 `Property<T>` 写回。 | 反馈循环 — 依赖于等值门来终止或无限循环 | `ItemChanged` 是一个观察事件；不要在其中 `set` |

---

## 8. 跨文档引用

- [`lifecycle.md`](./lifecycle.md) **L-13 / L-30 / L-31** 指定了 emit 的快照语义、"在写锁之外安装订阅" 以及观察者顺序。D-20 / D-3 这里直接依赖于这些内容。
- [`api-style.md`](./api-style.md) **S-3** 要求像 `ListChangeKind` 这样的公共类型位于 `aria::` 下 —— D-1 已经符合该要求。
- [`error-model.md`](./error-model.md) 不产生列表错误（分配、谓词和其他用户回调可能会失败），但一个 `Property<T>` 元素的 `Validator` 错误流可能通过 `ItemChanged` 间接驱动派生列表的重新过滤。

---

## 9. 文档治理

每个对 `ListChangeKind` / `ListChange` / `ListSource` 的修改必须遵循：文档变更 → 代码变更 → 兼容性测试套件变更。任何新的 `ListChangeKind` 值必须首先在此处的 D-1 表中注册，并明确说明其 ABI 兼容性策略。
