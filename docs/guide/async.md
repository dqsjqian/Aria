# 异步与协程

链接 `aria::async` 用于任务、命令和取消操作。使用 `Task<T>` 向调用者返回结果，使用 `AsyncCommand` 暴露可观察状态的进度和结果，并使用作用域为相关任务提供共同的生命周期。

## 等待任务结果

`Task<T>` 是惰性的且仅可使用一次。await 返回的临时对象，或使用 `co_await std::move(task)` 来获取命名任务。`Task<void>` 没有返回值。异常在 await 点传播。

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

`blocking_get()` 仅适用于同步完成或已执行完毕的任务，它不会驱动事件循环。等待器持有后续执行权时，不要手动恢复任务。`start_detached()` 启动一个全新的任务，不返回结果且不保护借用的数据；优先使用作用域来管理拥有任务的工作。

## 执行命令并观察状态变化

这个程序使用了两个内联执行器，因此也可以在命令行界面（CLI）中运行。在应用程序中，首先传递图所属线程的执行器，然后传递一个工作线程执行器。操作在工作线程上执行；命令在所属线程上发布状态。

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

`execute()` 开始执行操作。`co_execute()` 返回一个包含调用结果的任务。`is_executing` 跟踪正在进行的调用，`last_error` 保存一个可选的错误，`last_result` 仅在非 void 结果时可用。保持订阅处于活动状态并在其捕获状态消失前断开连接。

| 策略 | 当另一个调用到达时 |
| --- | --- |
| `Parallel`（默认） | 启动它。忙旗保持设置状态，直到最后一次调用完成。 |
| `LatestOnly` | 请求取消之前的调用。适用于搜索。 |
| `DropIfRunning` | 忽略忙时的新调用。适用于单次提交操作。 |

动作对象会被重复使用。保护可变捕获：即使一个取消的调用可能仍在另一个工作线程上进行展开。可选的命令令牌在**参数之前**出现。[异步验证](validation.md)使用不同的工厂签名。销毁一个命令请求取消；它并不保证使动作所捕获的任意引用变得安全。

在图线程上调用 `cancel_all_in_flight()` 以请求取消所有当前启动的调用，而不销毁该命令。此调用不会等待；返回图拥有者时，后续结果将被丢弃。后续调用将获得新的令牌。尚未启动的惰性 `co_execute()` 不被视为正在进行的调用。

## 取消任务与切换执行器

`CancellationSource` 拥有该信号。调用 `cancel()` 或销毁源以通知其令牌。移动赋值会取消目标的先前状态；自移动则无操作。在安全点检查 `is_cancelled()` 或 `throw_if_cancelled()`。取消操作是协作式的，不是中断阻塞 I/O 的方式。

- `token.on_cancel(fn)` 注册一个回调。若需要更短的生命周期，可持有 `CancellationCallback`。撤回操作会等待另一个线程上回调的执行；在撤回期间，不要持有回调所需的锁。
- `co_await schedule_on(owner)` 在属性写入之前返回到图线程。在一个作用域中，跳跃观察取消。传递另一个令牌以覆盖它；使用 `CancellationToken::none()` 作为必需的清理跳跃。`try_schedule_on` 在取消时返回 `false` 而不是抛出。
- 一个排队的跳转（hop）可以在销毁（teardown）期间恢复。在目标线程上取消（cancellation）可以立即恢复它；在其他地方取消则会将其留在队列中，直到所属线程（owner thread）加入或排空（drain）它。如果执行器（executor）丢弃了一个排队的恢复（queued resumption），则在丢弃线程上使用 `OperationCancelled` 进行展开（unwinding）可以运行。在关闭（shutdown）时保持执行器和引用状态（referenced state）存活。

使用 `CoroutineScope` 来管理一组任务，或使用 [FeatureScope](feature.md) 来管理由特性拥有的工作。在销毁它们所借用的状态之前，请停止相关任务。

## 超时与重试

`with_timeout` 接受一个调度器、一个持续时间和一个 **factory**，而不是一个正在运行的任务。此处一个虚拟时钟在 10 ms 达到截止时间。内部操作仅在 20 ms 检查令牌，因此默认的协作超时在此时报告，而无需在测试中睡眠。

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

`OnTimeout::Cancel` 请求取消并等待内部操作 unwind。没有 token 的工厂可能会运行完毕。`OnTimeout::Fail` 在截止时间返回控制权，但失败的操作可能仍在运行。不要让延迟的工作覆盖较新的结果。在重试循环中的超时会单独限制每个尝试；在循环外部设置一个超时以共享预算，并且仅重试可以安全重复的操作。

## 组合多个任务

- `when_all` 返回一个按输入顺序排列的元组，void 任务使用 `std::monostate` 表示。`when_any` 接收一个任务向量，并报告第一个完成的任务，包括其索引和任何异常。它**不会**取消其余任务。
- `when_any_cancellable` 接受具有令牌感知的工厂。它会请求已启动的失败者取消，并在观察到胜者后跳过剩余的工厂。
- 对于通道交接，`send_checked(value)` 在通道关闭前无法接受值时返回 `false`。`send(value)` 不返回状态。等待线程在其解除阻塞的线程上继续执行。

[响应式状态](reactive-core.md) · [生命周期与线程](../reference/lifecycle.md)
