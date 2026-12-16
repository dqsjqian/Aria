# Validation

Use `Validator<T>` on a `Property<T>` for a single field. Add `FormValidator`
when several fields decide whether an action is allowed. Check **both** validity
and pending work before submitting, whether the caller is a CLI or a widget.

## One field

Link `aria::core`. Keep the subscription: `bind()` sends the initial value,
but dropping its handle stops later notifications.

```cpp
#include <aria/validator.hpp>
#include <cassert>
#include <string>

int main() {
    aria::Property<std::string> email{""};
    aria::Validator<std::string> check{email, "email"};
    check.must([](const std::string& s) { return !s.empty(); },
               "Email is required", "required");
    std::string message;
    auto watch = check.state().bind([&](const aria::ValidationState& s) {
        message = s.first_error_message().value_or("");
    });
    assert(message == "Email is required");
    email.set("reader@example.org");
    const auto state = check.state().get();
    assert(message.empty() && state.valid && state.dirty);
    check.reset_dirty();
    assert(!check.state().get().dirty);
}
```

| Need | Use |
|---|---|
| Reject a value or advise without blocking | `must(predicate, message, id)` adds an error; `should(...)` adds a warning. |
| Generate a message from the input | `rule(fn, id)` accepts a function returning `std::optional<std::string>`; `std::nullopt` passes. `rules({...})` installs a group. |
| Decide when to show feedback | Call `touch()` on interaction and `reset_touched()` to clear it. `reset_dirty()` makes the current value the baseline. |
| Find a specific failure | Inspect `errors`, `warnings`, `first_error()`, `errors_for(path)` or `has_error_with_rule(id)` on the state. |
| Support older consumers | `result().get()` returns a `ValidationResult` with `valid`, `errors` and `error_messages()`, without pending, touched or dirty flags. |

## Cross-field rules

Link `aria::binding`. Track every field the rule reads. Declare the form after
those fields so its stored predicate never outlives the values it borrows.

```cpp
#include <aria/binding/form.hpp>
#include <aria/computed.hpp>
#include <cassert>

int main() {
    aria::binding::FormField<int> start{"start", 3}, end{"end", 2};
    aria::binding::FormValidator form;
    form.track(start);
    form.track(end);
    form.rule([&] { return start.value.get() <= end.value.get(); },
              "End precedes start", "ordered");
    aria::Computed<bool> can_submit{[&] {
        return form.is_valid.get() && !form.is_pending.get();
    }};
    assert(!can_submit.get());
    end.value.set(4);
    assert(can_submit.get());
    end.validator.begin_pending();
    assert(!can_submit.get());
    end.validator.end_pending();
    assert(can_submit.get());
}
```

## Async validation

For a remote check use `AsyncValidator<T>` from `aria/async/async_validator.hpp`
with `aria::async`. Its factory takes the value **then** the cancellation token.
This example uses inline executors and a local rule to make the result repeatable.

```cpp
#include <aria/async/async_validator.hpp>
#include <cassert>
#include <string>

int main() {
    using namespace aria::async;
    InlineExecutor owner, worker;
    aria::Property<std::string> name{"reserved"};
    aria::Validator<std::string> check{name, "username"};
    AsyncValidator<std::string> availability{owner, worker,
        [](std::string value, CancellationToken token) -> Task<AsyncRuleResult> {
            token.throw_if_cancelled();
            if (value == "reserved")
                co_return AsyncRuleResult::failed({"username", "taken"}, "Name taken");
            co_return AsyncRuleResult::passed();
        }};
    auto connection = availability.attach_to(check, name);
    assert(check.state().get().has_error_with_rule("taken"));
    name.set("available");
    assert(check.state().get().valid && !check.state().get().pending);
}
```

`attach_to` checks the current value immediately. New input cancels the prior
run and drops stale results (V-1). Pending lasts until settlement (V-2).
Cancellation does not add an error (V-3); failures carry a field and rule key
(V-4). Repeated identical values do not start another run (V-5). Releasing
the connection or destroying the driver cancels its current work (V-6).

Attach and detach on the graph thread. The executors must outlive queued work.
Only use manual `begin_pending()` and `end_pending()` when the application owns
the check, including rejecting stale results. Do not also drive the same check
manually when `AsyncValidator` owns it.

[Reactive state](reactive-core.md) · [Async execution](async.md) · [Error model](../reference/error-model.md)
