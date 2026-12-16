# Feature lifecycle

Start with a plain C++ class and `aria::core` if you only need state and
commands. Use `aria::binding::Feature` when the host needs to start, pause
or group behavior. Link `aria::binding`; no widget or adapter is required.

`Feature`, `FeatureScope` and `FeatureProvider` preserve the 3.x type identities
of `ViewModel`, `ViewModelScope` and `ViewModelProvider`. Existing includes
still work. See [migration](../migration-guide.md) for older SDKs.

## Activate a child and pause its work

A subscription registered with `track()` lasts until destruction. Deactivation
does not release it. In this example the first and third updates count, but the
second arrives while the child is inactive.

```cpp
#include <aria/binding/feature.hpp>
#include <cassert>
#include <memory>

class Counter : public aria::binding::Feature {
public:
    aria::Property<int> input{0};
    int accepted = 0;

    Counter() {
        track(input.on_changed([this](int) {
            if (is_active().get()) ++accepted;
        }));
    }
};

int main() {
    aria::binding::Feature parent;
    auto child = std::make_shared<Counter>();
    parent.add_child(child);
    assert(!child->is_active().get());
    parent.activate();
    child->input.set(1);
    parent.deactivate();
    child->input.set(2);
    parent.activate();
    child->input.set(3);
    assert(child->accepted == 2);
}
```

Call `activate()` and `deactivate()` on the graph owner thread. Observe
`is_active()` rather than setting it yourself: writing the property directly
bypasses hooks and child transitions.

| Transition | Order |
|---|---|
| Activate | `on_activate()`, children, then set the active flag. |
| Deactivate | Children, `on_deactivate()`, then clear the flag. |
| Repeat the same transition | No action. |
| A hook throws | Roll back completed transitions in reverse order and rethrow. The failing hook must clean up its own partial effects. |

The transition is batched. Parents retain their children. A child can have
more than one owner, but `add_child()` rejects nulls, self-links and cycles.
For a wizard, pass a shared draft to the steps instead of copying the fields
into each screen. For routing and caching see [application composition](application-composition.md).

## Choose a cleanup boundary

- **While active:** start work in `on_activate()` and stop it in `on_deactivate()`.
  If destruction can happen without deactivation, also use an owning member
  that releases the resource. The destructor is not a call to `deactivate()`.
- **Until destruction:** use `track()` for subscriptions. If a callback borrows
  derived members, release it before they disappear. Use a member subscription
  declared after those members when it needs to disconnect first.
- **Base destroy hooks:** `add_destroy_hook()` runs hooks in reverse order.
  Derived members are already gone. Capture an independently owned resource
  by value, not `this`. Hook exceptions go to the callback-failure sink (L-34).

## Structured work with FeatureScope

Declare the scope after the state its tasks use. The example uses an inline
executor to show the lifetime boundary without a platform event loop.

```cpp
#include <aria/binding/feature_scope.hpp>
#include <aria/async/executor.hpp>
#include <cassert>
#include <memory>

int main() {
    using namespace aria::async;
    InlineExecutor owner;
    aria::binding::FeatureScope work;
    auto updates = std::make_shared<int>(0);
    {
        aria::binding::Feature feature;
        work.attach(feature);
        work.launch([updates, &owner](CancellationToken token) -> Task<void> {
            co_await schedule_on(owner, token);
            token.throw_if_cancelled();
            ++*updates;
        });
        assert(*updates == 1 && !work.is_cancelled());
    }
    assert(work.is_cancelled());
}
```

A member scope cancels and joins in its own destructor. `attach()` also
covers a scope kept outside the feature, as above. If a custom destructor
releases resources early, call `cancel_and_join()` before releasing them.
The default wait is bounded at five seconds; timing out reports a leak, not
proof that work stopped. Keep borrowed resources alive until work exits (L-35).
A scope owns tasks started through it, not every `AsyncCommand` in the class.

[Commands and cancellation](async.md) · [View binding](binding.md) · [Lifetime and threads](../reference/lifecycle.md)
