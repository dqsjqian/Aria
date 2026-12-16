# Collections

Keep one mutable `ObservableList<T>` and derive the rows each host needs. The
source owns `std::shared_ptr<T>` handles. A visible row number is neither a
stable identity nor necessarily an index into the source.

## Filter, sort and select

This program links to `aria::core`. It selects a row, hides it by changing
only the filter, then removes it from the source. The two operations have
different effects on the selection.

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

The factories deduce the source type. Each stage keeps its source alive
(D-41). Predicates, comparators and key extractors take `const T&`, not a
shared pointer. In a UI, run selection and page changes on the graph thread.

## Which row stays selected?

- **SE-1 / SE-2:** `Selection<T>` holds one handle or null. `MultiSelection<T>`
  keeps distinct handles in pick order. Use `selected()` to observe either.
- **SE-3:** `bind_to` takes an `ObservableList<T>&`. A move preserves identity.
  After Remove, Replace or Reset, a handle survives only if at least one
  occurrence remains in the replayed rows. Replacing a row with a new object
  that has the same application ID can therefore clear selection.
- **SE-4:** to retain a hidden selection, bind to the source as above. For
  visible-only selection, also observe the filtered list and clear handles
  missing from the visible rows. Do not pass a `FilteredList` to `bind_to`.
- **SE-5:** `unbind()` stops tracking changes; `clear()` drops the selection.
  Retain the subscription returned by `observe()` for as long as you need it.

## Refresh and page through data

For a fresh snapshot call `rows->reconcile(fresh, [](const Row& r) { return r.id; })`.
With unique keys it emits ordinary edits, not necessarily the shortest diff
(D-14). Duplicate keys in the incoming data can cause an empty Reset followed
by Inserts. To retain selection across new allocations, save the application
ID before refresh and reselect the matching **new handle** afterward.

`page_index()` is zero-based and `page_size()` controls the window. Both are
live properties (PG-2). Paging does not fetch data: request the next batch
only once, and ignore late responses after the query changes.

| Need | Operation |
|---|---|
| Edit one row | `push_back`, `insert`, `replace_at`, `move`, `remove_at` |
| Edit many rows | `insert_range(index, first, last)`, `remove_range(index, count)`, `remove_all(predicate)`, `clear()` |
| Read safely | `at(i)` throws on an invalid index. `index_of(handle.get())` returns `size()` if absent. |
| Map rows | `mapped<Target>` takes a function returning `std::shared_ptr<Target>`; opt in to remapping on item changes if needed. |
| Collapse or group keys | `distinct<Key>` keeps one representative. `grouped<Key>` exposes groups with their own item lists. |

## Rendering changes

Initialize the host's row mirror from `snapshot()` and subscribe with
`observe()` while the writer is quiescent. Replay changes in order. Apply
Insert, Remove, Replace and ItemChanged at `index`, and Move from `from_index`
to `index`. For Reset replace the whole mirror with `*change.snapshot`, which
need not be empty. Never reconstruct an intermediate change from a later
`at()` call. Keep the event's owning payload when crossing threads.

[Event ordering and derived views](../reference/list-diff-contract.md) · [Qt lists](adapters/qt6.md) · [AppKit tables](adapters/appkit.md)
