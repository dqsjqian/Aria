# Async and coroutines

Link `aria::async` for tasks, commands and cancellation. Use a `Task<T>` to
return a result to a caller, an `AsyncCommand` to expose progress and results
as observable state, and a scope to give related tasks a common lifetime.

## Await a result

`Task<T>` is lazy and single-use. Await the returned temporary, or use
`co_await std::move(task)` for a named task. `Task<void>` has no result.
Exceptions propagate at the await point.

```cpp
#include <aria/async/when_all.hpp>
#include <cassert>

using aria::async::Task;

Task<int> value(int n) { co_return n; }

Task<int> sum() {
    auto [left, right] = co_await aria::async::when_all(value(20), value(22));
    co_return left + right;
}

int main() {
    const auto result = sum().blocking_get();
    assert(result == 42);
}
```

`blocking_get()` is only for a task that completes synchronously or is already
done. It does not pump an event loop. Never resume a task manually while an
awaiter owns its continuation. `start_detached()` starts a fresh task without
returning a result or protecting borrowed data; prefer a scope for owned work.

## Run an action and observe its state

This program uses two inline executors, so it also runs in a CLI. In an app,
pass the graph owner's executor first and a worker executor second. The action
runs on the worker; the command publishes state on the owner.

```cpp
#include <aria/async/async_command.hpp>
#include <cassert>

int main() {
    using namespace aria::async;
    InlineExecutor owner, worker;
    AsyncCommand<int, int> twice{owner, worker,
        [](CancellationToken token, int input) -> Task<int> {
            token.throw_if_cancelled();
            co_return input * 2;
        }, AsyncCommandPolicy::LatestOnly};
    int answer = 0;
    auto watch = twice.last_result.bind([&](const auto& result) {
        answer = result.value_or(0);
    });
    twice.execute(21);
    assert(answer == 42 && !twice.is_executing.get());
    assert(!twice.last_error.get());
}
```

`execute()` starts the action. `co_execute()` returns a task with the invocation
outcome. `is_executing` tracks in-flight calls, `last_error` holds an optional
error, and `last_result` is available only for non-void results. Keep the
subscription alive and disconnect it before its captured state disappears.

| Policy | When another call arrives |
|---|---|
| `Parallel` (default) | Start it. The busy flag stays set until the last invocation finishes. |
| `LatestOnly` | Request cancellation of previous calls. Useful for search. |
| `DropIfRunning` | Ignore the new call while busy. Useful for single-submit actions. |

The action object is reused. Protect mutable captures: even a cancelled call
may still be unwinding on another worker. The optional command token comes
**before** the arguments. [Async validation](validation.md) uses a different
factory signature. Destroying a command requests cancellation; it does not
make arbitrary references captured by the action safe.

Call `cancel_all_in_flight()` on the graph thread to request cancellation of
all currently started invocations without destroying the command. The call
does not wait; a late result is discarded on return to the graph owner.
Subsequent invocations get fresh tokens. A lazy `co_execute()` that has not
started is not an in-flight invocation.

## Cancellation and executor hops

`CancellationSource` owns the signal. Call `cancel()` or destroy the source
to notify its tokens. Move assignment cancels the destination's prior state;
self-move does nothing. Check `is_cancelled()` or `throw_if_cancelled()` at
safe points. Cancellation is cooperative, not a way to interrupt blocking I/O.

- `token.on_cancel(fn)` registers a callback. For a shorter lifetime, hold a
  `CancellationCallback` instead. Withdrawal waits for a callback running on
  another thread; never hold a lock that callback needs during withdrawal.
- `co_await schedule_on(owner)` returns to the graph thread before a property
  write. In a scope the hop observes cancellation. Pass another token to
  override it; use `CancellationToken::none()` for a required cleanup hop.
  `try_schedule_on` returns `false` instead of throwing on cancellation.
- A queued hop can resume during teardown. Cancellation on the target thread
  can resume it immediately; cancellation elsewhere leaves it queued until
  the owner joins or drains it. If an executor discards a queued resumption,
  unwinding with `OperationCancelled` can run on the discarding thread.
  Keep executors and referenced state alive through shutdown.

Use `CoroutineScope` for a group of jobs or [FeatureScope](feature.md) for
work owned by a feature. Stop tasks before destroying the state they borrow.

## Deadlines and retries

`with_timeout` takes a scheduler, a duration and a **factory**, not a running
task. Here a virtual clock reaches the deadline at 10 ms. The inner operation
only checks the token at 20 ms, so the default cooperative timeout is reported
then, without sleeping in the test.

```cpp
#include <aria/async/timeout.hpp>
#include <aria/async/virtual_time_executor.hpp>
#include <cassert>
#include <chrono>

using namespace aria::async;
using namespace std::chrono_literals;

Task<int> read_value(VirtualTimeExecutor& clock, CancellationToken token) {
    co_await schedule_after(clock, 20ms);
    token.throw_if_cancelled();
    co_return 42;
}

Task<void> check_deadline(VirtualTimeExecutor& clock, bool& timed_out) {
    try {
        (void)co_await with_timeout(clock, 10ms, [&clock](CancellationToken token) {
            return read_value(clock, token);
        });
    } catch (const TimeoutError&) {
        timed_out = true;
    }
}

int main() {
    VirtualTimeExecutor clock;
    bool timed_out = false;
    auto task = check_deadline(clock, timed_out);
    task.start();
    clock.advance_by(10ms);
    assert(!timed_out);
    clock.advance_by(10ms);
    assert(timed_out);
}
```

`OnTimeout::Cancel` requests cancellation and waits for the inner operation to
unwind. A factory without a token may run to completion. `OnTimeout::Fail`
returns control at the deadline but the losing operation may keep running.
Do not let late work overwrite a newer result. A timeout inside a retry loop
limits each attempt separately; put an outer timeout around the loop for a
shared budget and retry only operations safe to repeat.

## Combine tasks

- `when_all` returns a tuple in input order, using `std::monostate` for a void
  task. `when_any` takes a vector of tasks and reports the first completion,
  including its index and any exception. It does **not** cancel the others.
- `when_any_cancellable` takes token-aware factories. It requests cancellation
  of started losers and skips remaining factories once it observes a winner.
- For channel hand-offs, `send_checked(value)` returns `false` if the channel
  closes before accepting the value. `send(value)` returns no status. Waiters
  resume inline on the thread that unblocks them.

[Reactive state](reactive-core.md) · [Lifetime and threads](../reference/lifecycle.md)
