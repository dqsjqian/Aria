#include <doctest/doctest.h>

#include "aria/async/executor.hpp"
#include "aria/async/task.hpp"
#include "aria/async/when_all.hpp"

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

using namespace aria::async;
namespace ck = std::chrono;

namespace {

Task<int> make_int(int x) { co_return x; }
Task<void> make_void() { co_return; }

Task<int> throws() {
    throw std::runtime_error("boom");
    co_return 0;
}

/// Records how many instances are inside the body at the same time, and
/// the high-water mark across the whole run. `when_all` running its
/// children concurrently means the mark reaches the child count; running
/// them one after another pins it at 1 no matter how fast or slow the
/// machine is.
struct ConcurrencyProbe {
    std::atomic<int> live{0};
    std::atomic<int> peak{0};

    void enter() noexcept {
        int now = live.fetch_add(1, std::memory_order_acq_rel) + 1;
        int seen = peak.load(std::memory_order_relaxed);
        while (now > seen &&
               !peak.compare_exchange_weak(seen, now, std::memory_order_relaxed)) {
        }
    }
    void leave() noexcept { live.fetch_sub(1, std::memory_order_acq_rel); }
};

Task<int> tracked_task(IExecutor* pool, ConcurrencyProbe* probe, int x, int ms) {
    co_await schedule_on(*pool);
    probe->enter();
    std::this_thread::sleep_for(ck::milliseconds{ms});
    probe->leave();
    co_return x;
}

Task<void> run_tracked_parallel(IExecutor* pool,
                                ConcurrencyProbe* probe,
                                std::atomic<bool>* done,
                                std::atomic<int>* sum) {
    auto [a, b, c] = co_await when_all(
        tracked_task(pool, probe, 1, 50),
        tracked_task(pool, probe, 2, 50),
        tracked_task(pool, probe, 3, 50)
    );
    *sum = a + b + c;
    *done = true;
}

}  // namespace

TEST_CASE("when_all: returns tuple of values") {
    auto t = []() -> Task<std::tuple<int, int, int>> {
        auto [a, b, c] = co_await when_all(make_int(1), make_int(2), make_int(3));
        co_return std::make_tuple(a, b, c);
    }();
    auto [a, b, c] = t.blocking_get();
    CHECK(a == 1);
    CHECK(b == 2);
    CHECK(c == 3);
}

TEST_CASE("when_all: heterogeneous types") {
    auto t = []() -> Task<int> {
        auto fs = []() -> Task<std::string> { co_return std::string{"hi"}; }();
        auto fi = []() -> Task<int>         { co_return 42; }();
        auto result = co_await when_all(std::move(fs), std::move(fi));
        co_return static_cast<int>(std::get<0>(result).size()) + std::get<1>(result);
    }();
    CHECK(t.blocking_get() == 44);  // "hi" len 2 + 42
}

TEST_CASE("when_all: void tasks compose with values and propagate errors") {
    auto mixed = [] -> Task<int> {
        auto result = co_await when_all(make_void(), make_int(17), make_void());
        static_assert(std::is_same_v<decltype(result),
                                    std::tuple<std::monostate, int, std::monostate>>);
        co_return std::get<1>(result);
    }();
    CHECK(mixed.blocking_get() == 17);

    auto all_void = [] -> Task<void> {
        auto result = co_await when_all(make_void(), make_void());
        static_assert(std::tuple_size_v<decltype(result)> == 2);
    }();
    CHECK_NOTHROW(all_void.blocking_get());

    auto failed = [] -> Task<void> {
        (void)co_await when_all(make_void(), throws());
    }();
    // Doctest macro internals introduce the flagged branches/type traits.
    // NOLINTNEXTLINE(modernize-type-traits)
    CHECK_THROWS_WITH_AS(failed.blocking_get(), "boom", std::runtime_error);
}

TEST_CASE("when_all: runs its children concurrently") {
    ThreadPoolExecutor pool(4);

    // Assert concurrency directly, by observing it, instead of inferring it
    // from wall-clock time.
    //
    // Three timing-based versions of this test failed on CI while `when_all`
    // was behaving correctly, each for a different reason, and the third one
    // is what settles the approach:
    //
    //  1. A fixed ceiling (`elapsed < 130` against ~150ms of sleeping) is
    //     not portable; a loaded sanitized runner needed 169ms.
    //  2. A ratio against three bare `sleep_for` calls compares unlike
    //     things — the parallel path pays for the pool, the coroutine frames
    //     and the sanitizer instrumentation, the raw sleeps pay for none of
    //     it. CI: parallel=215ms against a 209ms budget.
    //  3. A ratio against the *same* work awaited sequentially fixes that
    //     asymmetry and still failed: parallel=216ms against a sequential
    //     baseline of 220ms. Three 50ms sleeps that overlap perfectly cannot
    //     take 216ms, so almost all of that was fixed overhead — on a
    //     sanitized 3-core runner the scheduling cost simply dominates the
    //     work, and elapsed time carries no signal about overlap left to
    //     measure. No coefficient rescues a measurement with no signal in it.
    //
    // So stop measuring duration. `ConcurrencyProbe` counts how many task
    // bodies are executing simultaneously; overlapping children push the
    // high-water mark to 3, serialised children leave it at 1. That is the
    // property under test, stated as itself, and it holds on a fast laptop
    // and a contended single-core VM alike.
    ConcurrencyProbe probe;
    std::atomic<bool> done{false};
    std::atomic<int> sum{0};

    run_tracked_parallel(&pool, &probe, &done, &sum).start_detached_();
    while (!done.load()) std::this_thread::sleep_for(ck::milliseconds{2});
    // Give the detached wrapper coroutine time to finish before the pool
    // destructor runs.
    std::this_thread::sleep_for(ck::milliseconds{30});

    CHECK(sum.load() == 6);
    INFO("peak concurrency=", probe.peak.load(), " (expected 3)");
    CHECK(probe.peak.load() == 3);
    CHECK(probe.live.load() == 0);   // every task left its scope
}

TEST_CASE("when_all: rethrows the first exception") {
    auto t = []() -> Task<int> {
        auto [a, b] = co_await when_all(make_int(1), throws());
        co_return a + b;
    }();
    CHECK_THROWS_AS(t.blocking_get(), std::runtime_error);
}

// ── when_any ────────────────────────────────────────────────────────────

namespace {

Task<int> immediate_int(int x) { co_return x; }

Task<int> sleep_then_any(IExecutor& pool, int x, int ms) {
    co_await schedule_on(pool);
    std::this_thread::sleep_for(ck::milliseconds{ms});
    co_return x;
}

Task<int> throws_immediate() {
    throw std::runtime_error("any-boom");
    co_return 0;
}

Task<void> immediate_void() { co_return; }

}  // namespace

TEST_CASE("when_any: result need not support move assignment") {
    struct Value {
        int number;
        explicit Value(int value) : number(value) {}
        Value(const Value&) = delete;
        Value(Value&&) noexcept = default;
        Value& operator=(const Value&) = delete;
        Value& operator=(Value&&) = delete;
        ~Value() = default;
    };
    static_assert(std::is_move_constructible_v<Value> && !std::is_move_assignable_v<Value>);
    auto run = [] -> Task<int> {
        std::vector<Task<Value>> tasks;
        tasks.emplace_back([] -> Task<Value> { co_return Value{2}; }());
        auto first = co_await when_any(std::move(tasks));
        std::vector<std::function<Task<Value>(CancellationToken)>> factories;
        factories.emplace_back([](CancellationToken) -> Task<Value> { co_return Value{3}; });
        auto second = co_await when_any_cancellable(std::move(factories));
        co_return first.value.value().number + second.value.value().number;
    };
    CHECK(run().blocking_get() == 5);
}

TEST_CASE("when_any: synchronously-done first task wins (sync await_suspend race)") {
    auto t = []() -> Task<std::size_t> {
        std::vector<Task<int>> tasks;
        tasks.push_back(immediate_int(7));
        tasks.push_back(immediate_int(8));
        auto r = co_await when_any(std::move(tasks));
        // The first sync-done task must win and the protocol must NOT
        // double-resume the parent (would have crashed/aborted otherwise).
        CHECK(r.index == 0);
        REQUIRE(r.value.has_value());
        CHECK(r.value.value() == 7);
        co_return r.index;
    }();
    auto idx = t.blocking_get();
    CHECK(idx == 0);
}

TEST_CASE("when_any: fastest among real-time waiters wins") {
    static std::atomic<bool> done{false};
    static std::atomic<int>  result{0};
    done = false; result = 0;
    // Spread the sleeps wide apart on purpose.
    //
    // These were 100 / 20 / 60ms, and under ASan/UBSan on a loaded CI
    // runner the 100ms task won — reported as `CHECK(1 == 99)`. Nothing
    // was wrong with `when_any`: a 40ms gap is not a reliable ordering
    // signal once sanitizer instrumentation and a contended scheduler
    // are in play, because wakeup jitter approaches the gap itself.
    //
    // With 20ms against 300ms and 500ms the winner is unambiguous unless
    // the machine stalls for a quarter second, at which point a failure
    // is real news rather than noise. Runtime is bounded by the winner
    // (~20ms) plus the drain wait, not by the losers, so widening the
    // gap costs the suite almost nothing.
    struct Helper {
        static Task<void> body(IExecutor& pool) {
            std::vector<Task<int>> tasks;
            tasks.push_back(sleep_then_any(pool,  1, 500));
            tasks.push_back(sleep_then_any(pool, 99,  20));
            tasks.push_back(sleep_then_any(pool,  3, 300));
            auto r = co_await when_any(std::move(tasks));
            REQUIRE(r.value.has_value());
            result = r.value.value();
            done = true;
        }
    };
    ThreadPoolExecutor pool(4);
    Helper::body(pool).start_detached_();
    // Deadline covers the winner, not the losers.
    auto deadline = ck::steady_clock::now() + ck::seconds{5};
    while (!done.load() && ck::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(ck::milliseconds{2});
    }
    REQUIRE(done.load());   // separates "wrong winner" from "timed out"
    CHECK(result.load() == 99);
    // Let the losers drain before the pool is destroyed.
    std::this_thread::sleep_for(ck::milliseconds{600});
}

TEST_CASE("when_any: throwing first task surfaces the exception") {
    auto t = []() -> Task<bool> {
        std::vector<Task<int>> tasks;
        tasks.push_back(throws_immediate());
        tasks.push_back(immediate_int(2));
        auto r = co_await when_any(std::move(tasks));
        CHECK(r.index == 0);
        CHECK(static_cast<bool>(r.error));
        CHECK(!r.value.has_value());
        co_return true;
    }();
    CHECK(t.blocking_get());
}

TEST_CASE("when_any: void path") {
    auto t = []() -> Task<bool> {
        std::vector<Task<void>> tasks;
        tasks.push_back(immediate_void());
        tasks.push_back(immediate_void());
        auto r = co_await when_any(std::move(tasks));
        CHECK(r.index == 0);
        CHECK(!r.error);
        co_return true;
    }();
    CHECK(t.blocking_get());
}

TEST_CASE("when_any: empty input is await_ready (no-op)") {
    // Empty vector returns a default-constructed Result; the awaiter
    // must NOT suspend on an empty input.
    auto t = []() -> Task<bool> {
        std::vector<Task<int>> tasks;
        auto r = co_await when_any(std::move(tasks));
        CHECK(r.index == std::size_t(-1));
        CHECK(!r.value.has_value());
        CHECK(!r.error);
        co_return true;
    }();
    CHECK(t.blocking_get());
}

TEST_CASE("when_any: late losers cannot corrupt resolved result") {
    // Task 0 is fast (sync); task 1 sleeps; if the late completion
    // tried to overwrite the slot the assertion below would fail.
    static std::atomic<bool>      late_done{false};
    static std::atomic<std::size_t> winner_idx{static_cast<std::size_t>(-1)};
    static std::atomic<int>       value{0};
    late_done = false; winner_idx = static_cast<std::size_t>(-1); value = 0;
    struct Helper {
        static Task<void> body(IExecutor& pool) {
            std::vector<Task<int>> tasks;
            tasks.push_back(immediate_int(42));               // wins index 0
            tasks.push_back(sleep_then_any(pool, 99, 50));    // loses
            auto r = co_await when_any(std::move(tasks));
            winner_idx = r.index;
            if (r.value.has_value()) value = r.value.value();
            late_done = true;
        }
    };
    ThreadPoolExecutor pool(2);
    Helper::body(pool).start_detached_();
    auto deadline = ck::steady_clock::now() + ck::milliseconds{500};
    while (!late_done.load() && ck::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(ck::milliseconds{2});
    }
    CHECK(winner_idx.load() == 0);
    CHECK(value.load() == 42);
    std::this_thread::sleep_for(ck::milliseconds{120});  // let loser drain
}

// ── when_any_cancellable ─────────────────────────────────────────────────

TEST_CASE("when_any_cancellable: winner cancels remaining factories") {
    // Loser 1 polls its token at a safe point; once the winner emerges
    // it must observe is_cancelled() == true within a bounded time.
    static std::atomic<bool> loser_saw_cancel{false};
    static std::atomic<bool> loser_done{false};
    static std::atomic<bool> outer_done{false};
    static std::atomic<int>  outer_result{0};
    loser_saw_cancel = false;
    loser_done = false;
    outer_done = false;
    outer_result = 0;

    struct Helper {
        static Task<void> body(IExecutor& pool) {
            std::vector<std::function<Task<int>(CancellationToken)>> fs;
            fs.push_back([&pool](CancellationToken) -> Task<int> {
                co_await schedule_on(pool);
                std::this_thread::sleep_for(ck::milliseconds{30});
                co_return 1;   // wins
            });
            fs.push_back([&pool](CancellationToken tok) -> Task<int> {
                co_await schedule_on(pool);
                // Long sleep — but probe the token in the middle.
                for (int i = 0; i < 50; ++i) {
                    std::this_thread::sleep_for(ck::milliseconds{10});
                    if (tok.is_cancelled()) {
                        loser_saw_cancel = true;
                        loser_done = true;
                        throw OperationCancelled{};
                    }
                }
                loser_done = true;
                co_return 2;
            });
            auto r = co_await when_any_cancellable(std::move(fs));
            REQUIRE(r.value.has_value());
            outer_result = r.value.value();
            outer_done = true;
        }
    };
    ThreadPoolExecutor pool(2);
    Helper::body(pool).start_detached_();
    auto outer_deadline = ck::steady_clock::now() + ck::milliseconds{500};
    while (!outer_done.load() && ck::steady_clock::now() < outer_deadline) {
        std::this_thread::sleep_for(ck::milliseconds{2});
    }
    CHECK(outer_result.load() == 1);
    // Wait until the loser observes cancellation (or its full lifetime).
    auto loser_deadline = ck::steady_clock::now() + ck::milliseconds{500};
    while (!loser_done.load() && ck::steady_clock::now() < loser_deadline) {
        std::this_thread::sleep_for(ck::milliseconds{5});
    }
    CHECK(loser_saw_cancel.load());
}

TEST_CASE("when_any_cancellable: synchronous winner short-circuits losers") {
    // A published synchronous result makes starting later factories needless.
    static std::atomic<bool> loser_started{false};
    loser_started = false;
    struct Helper {
        static Task<int> body() {
            std::vector<std::function<Task<int>(CancellationToken)>> fs;
            fs.push_back([](CancellationToken) -> Task<int> {
                co_return 7;
            });
            fs.push_back([](CancellationToken) -> Task<int> {
                loser_started = true;
                co_return 0;
            });
            auto r = co_await when_any_cancellable(std::move(fs));
            REQUIRE(r.value.has_value());
            co_return r.value.value();
        }
    };
    auto t = Helper::body();
    CHECK(t.blocking_get() == 7);
    CHECK_FALSE(loser_started.load());
}

TEST_CASE("when_any_cancellable: throwing factory still surfaces error correctly") {
    auto t = []() -> Task<bool> {
        std::vector<std::function<Task<int>(CancellationToken)>> fs;
        fs.push_back([](CancellationToken) -> Task<int> {
            throw std::runtime_error("cancellable-boom");
            co_return 0;
        });
        fs.push_back([](CancellationToken) -> Task<int> {
            co_return 99;
        });
        auto r = co_await when_any_cancellable(std::move(fs));
        // Whichever wins, the result must be self-consistent: either
        // index 0 with error, or index 1 with value=99.
        if (r.index == 0) {
            CHECK(static_cast<bool>(r.error));
            CHECK(!r.value.has_value());
        } else {
            CHECK(r.index == 1);
            REQUIRE(r.value.has_value());
            CHECK(r.value.value() == 99);
        }
        co_return true;
    }();
    CHECK(t.blocking_get());
}

TEST_CASE("when_any_cancellable: empty factories is await_ready (no-op)") {
    auto t = []() -> Task<bool> {
        std::vector<std::function<Task<int>(CancellationToken)>> fs;
        auto r = co_await when_any_cancellable(std::move(fs));
        CHECK(r.index == std::size_t(-1));
        CHECK(!r.value.has_value());
        co_return true;
    }();
    CHECK(t.blocking_get());
}
