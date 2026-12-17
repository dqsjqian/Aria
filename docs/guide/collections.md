# 集合

保持一个可变的 `ObservableList<T>`，并为每个宿主推导所需的行。源拥有 `std::shared_ptr<T>` 句柄。可见行号既不是稳定的标识，也不一定对应源中的索引。

## 筛选、排序和选择

该程序链接到 `aria::core`。它选择一行，仅通过更改过滤器来隐藏该行，然后从数据源中移除该行。这两个操作对选中状态有不同的影响。

```cpp
#include <aria/observable_list.hpp>
#include <aria/selection.hpp>
#include <aria/derived/filtered_list.hpp>
#include <aria/derived/sorted_list.hpp>
#include <aria/derived/paged_list.hpp>
#include <cassert>
#include <memory>

struct Row { int id, priority; };

int main() {
    auto rows = std::make_shared<aria::ObservableList<Row>>();
    auto low = std::make_shared<Row>(Row{1, 1});
    auto high = std::make_shared<Row>(Row{2, 5});
    rows->push_back(low);
    rows->push_back(high);

    auto visible = aria::filtered(rows, [](const Row& r) { return r.priority > 0; });
    auto ranked = aria::sorted(visible, [](const Row& a, const Row& b) {
        return a.priority > b.priority;
    });
    auto page = aria::paged(ranked, 1);
    assert(page->page_count() == 2 && page->at(0) == high);

    aria::Selection<Row> selection;
    selection.bind_to(*rows);
    selection.select(page->at(0));
    visible->set_predicate([](const Row& r) { return r.priority < 3; });
    assert(page->at(0) == low && selection.is_selected(high));
    rows->remove_at(rows->index_of(high.get()));
    assert(!selection.has_value());
}
```

工厂推导源类型。每个阶段保持其源对象存活（D-41）。谓词、比较器和键提取器接受 `const T&`，而非共享指针。在 UI 中，将在图线程上运行选择和页面更改操作。

## 选中状态如何保留？

- **SE-1 / SE-2：** `Selection<T>` 保存一个句柄或空值。`MultiSelection<T>` 按选择顺序保存不同的句柄。使用 `selected()` 来观察二者。
- **SE-3:** `bind_to` 接受一个 `ObservableList<T>&`。移动操作保留标识。在 Remove、Replace 或 Reset 之后，句柄仅在重放行中至少存在一个实例时才存活。因此，用具有相同应用 ID 的新对象替换一行可能会清除选择。
- **SE-4:** 为保留隐藏的选择，如上绑定到源。对于仅可见的选择，还需观察过滤后的列表，并清除未出现在可见行中的句柄。不要将 `FilteredList` 传递给 `bind_to`。
- **SE-5:** `unbind()` 停止跟踪更改；`clear()` 撤销选择。保留通过 `observe()` 返回的订阅，直到不再需要为止。

## 刷新与分页

对于一个新鲜快照调用 `rows->reconcile(fresh, [](const Row& r) { return r.id; })`。使用唯一键时会发出普通编辑，不一定是最短的差异（D-14）。输入数据中的重复键可能导致一个空的 Reset 后接 Inserts。为了在新分配中保留选择，刷新前保存应用程序 ID，之后重新选择匹配的 **新句柄**。

`page_index()` 是零基的，`page_size()` 控制窗口。两者均为实时属性（PG-2）。分页不会获取数据：仅在首次请求时获取下一批数据，查询变更后忽略后续响应。

| 需求 | 操作 |
| --- | --- |
| 请提供需要编辑的具体内容或上下文，以便我进行修改。 | `push_back`, `insert`, `replace_at`, `move`, `remove_at` |
| 编辑多行 | `insert_range(index, first, last)`, `remove_range(index, count)`, `remove_all(predicate)`, `clear()` |
| 请安全地读取 | `at(i)` 在无效索引时抛出异常。`index_of(handle.get())` 若未找到则返回 `size()`。 |
| Map 行 | `mapped<Target>` 接受一个返回 `std::shared_ptr<Target>` 的函数；如需在项目更改时进行重映射，请启用该选项。 |
| 折叠或分组键 | `distinct<Key>` 保留一个代表项。`grouped<Key>` 暴露带有各自项列表的组。 |

## 根据变更事件更新界面

初始化宿主的行镜像从 `snapshot()`，并在写入器静默时通过 `observe()` 订阅。按顺序重放更改。在 `index` 处应用插入、删除、替换和项更改，并将 `from_index` 处的项移动到 `index`。对于重置，将镜像替换为 `*change.snapshot`，无需为空。从后续的 `at()` 调用中绝不重建中间更改。跨线程时保留事件的所有者负载。

[事件顺序与派生视图](../reference/list-diff-contract.md) · [Qt 列表](adapters/qt6.md) · [AppKit 表格](adapters/appkit.md)
