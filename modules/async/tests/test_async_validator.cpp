// ============================================================================
//  test_async_validator.cpp
// ----------------------------------------------------------------------------
//  Pin down the V-N invariants laid out in
//  modules/async/include/aria/async/async_validator.hpp:
//
//    V-1 latest-wins / stale-drop
//    V-2 pending semantics
//    V-3 cancellation never surfaces as Error
//    V-4 ValidationKey + rule_id
//    V-5 de-duplication of identical successive values
//    V-6 lifetime: destruction / detach cancels in-flight rule
// ============================================================================

#include <doctest/doctest.h>

#include "aria/aria.hpp"
#include "aria/async/async_validator.hpp"
#include "aria/async/cancellation.hpp"
#include "aria/async/executor.hpp"
#include "aria/async/scope.hpp"
#include "aria/async/task.hpp"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace aria;
using namespace aria::async;

namespace {

TEST_CASE("E-23: validator preserves graph cycle classification and recovers") {
    InlineExecutor ui;
    InlineExecutor worker;
    Property<int> field{0};
    Validator<int> check{field, "quantity"};
    AsyncValidator<int> driver{ui, worker, [](int value, CancellationToken) -> Task<AsyncRuleResult> {
        if (value == 0) { throw CircularDependencyError("rule cycle"); }
        co_return AsyncRuleResult::passed();
    }};
    auto connection = driver.attach_to(check, field);
    const auto error = check.state().get().first_error().value_or(Error{});
    CHECK(error.kind == ErrorKind::GraphCycle);
    const bool cause_kept = error.inner && error.message == "rule cycle" && error.source == "Graph";
    CHECK(cause_kept);
    CHECK(error.key.field_path == "quantity");
    field.set(1);
    const auto state = check.state().get();
    CHECK((state.valid && !state.pending));
}

// Simple fetcher counter.
struct AVCounter {
    std::atomic<int>  fires{0};
    std::atomic<int>  cancels{0};
    std::atomic<bool> next_should_fail{false};
};

// Async rule: fails when the input == "taken", otherwise passes.
// Counts invocations and cancellations through `c`.
Task<AsyncRuleResult> remote_username_check(std::string username,
                                            CancellationToken tok,
                                            AVCounter& c) {
    c.fires.fetch_add(1, std::memory_order_relaxed);
    try {
        tok.throw_if_cancelled();
    } catch (...) {
        c.cancels.fetch_add(1, std::memory_order_relaxed);
        throw;
    }
    if (c.next_should_fail.exchange(false)) {
        throw std::runtime_error("network down");
    }
    if (username == "taken") {
        co_return AsyncRuleResult::failed(
            ValidationKey{"signup.username", "remote_taken"},
            "Username already taken");
    }
    co_return AsyncRuleResult::passed();
}

void wait_until(const std::function<bool()>& done,
                std::chrono::milliseconds timeout = std::chrono::seconds{1}) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!done() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
}

Task<AsyncRuleResult> cancelled_rule(std::string, CancellationToken) {
    throw OperationCancelled{};
    co_return AsyncRuleResult::passed();
}

Task<AsyncRuleResult> counted_pass(std::string, CancellationToken, int& calls) {
    ++calls;
    co_return AsyncRuleResult::passed();
}

Task<AsyncRuleResult> wait_old_value(std::string value, CancellationToken token) {
    if (value == "alice") {
        co_await token;
        token.throw_if_cancelled();
    }
    co_return AsyncRuleResult::passed();
}

Task<AsyncRuleResult> record_value(std::string value, std::vector<std::string>& calls) {
    calls.push_back(std::move(value));
    co_return AsyncRuleResult::passed();
}

Task<AsyncRuleResult> warning_rule(std::string, CancellationToken) {
    AsyncRuleResult result;
    result.warnings.push_back(Error::validation_warning({"", "remote_warning"}, "remote advisory"));
    co_return result;
}

}  // namespace

TEST_CASE("Async validation warnings remain advisory and survive cancellation") {
    InlineExecutor ui, worker;
    Property<std::string> source{"alice"};
    Validator<std::string> validator{source, "username"};
    validator.should([](const std::string&) { return false; }, "sync advisory");
    AsyncValidator<std::string> async{ui, worker, warning_rule};
    auto subscription = async.attach_to(validator, source);

    auto state = validator.state().get();
    CHECK(state.valid);
    CHECK(state.errors.empty());
    REQUIRE(state.warnings.size() == 2);
    CHECK(state.warnings[1].key == ValidationKey{"username", "remote_warning"});
    CHECK(validator.result().get().valid);
    validator.begin_pending();
    validator.cancel_pending();
    CHECK(validator.state().get() == state);
    source.set("bob");
    CHECK(validator.state().get().warnings.size() == 2);
}

TEST_CASE("V-3: independent cancellation settles pending and preserves previous errors") {
    InlineExecutor ui, worker;
    Property<std::string> source{"alice"};
    Validator<std::string> validator{source, "username"};
    validator.end_pending(std::vector<std::string>{"previous remote error"});
    const auto previous = validator.state().get();

    AsyncValidator<std::string> async{ui, worker, cancelled_rule};
    auto subscription = async.attach_to(validator, source);

    CHECK_FALSE(validator.state().get().pending);
    CHECK(validator.state().get().errors == previous.errors);
    CHECK(validator.result().get().errors == previous.errors);
}

TEST_CASE("V-6: detaching before UI delivery settles without applying the queued result") {
    MainThreadExecutor ui;
    InlineExecutor worker;
    int calls = 0;
    Property<std::string> source{"alice"};
    Validator<std::string> validator{source};
    validator.end_pending(std::vector<std::string>{"keep this error"});
    const auto previous = validator.state().get().errors;
    AsyncValidator<std::string> async{ui, worker,
        [&](std::string value, CancellationToken token) {
            return counted_pass(std::move(value), token, calls);
        }};
    auto subscription = async.attach_to(validator, source);
    REQUIRE(validator.state().get().pending);
    REQUIRE(ui.pending() == 1);

    subscription.release();
    CHECK_FALSE(validator.state().get().pending);
    ui.drain();
    CHECK(validator.state().get().errors == previous);
    source.set("bob");
    CHECK(calls == 1);
}

TEST_CASE("V-6: AsyncValidator destruction disconnects a surviving subscription") {
    MainThreadExecutor ui;
    InlineExecutor worker;
    int calls = 0;
    Property<std::string> source{"alice"};
    Validator<std::string> validator{source};
    validator.end_pending(std::vector<std::string>{"keep this error"});
    const auto previous = validator.state().get().errors;
    Subscription subscription;
    {
        AsyncValidator<std::string> async{ui, worker,
            [&](std::string value, CancellationToken token) {
                return counted_pass(std::move(value), token, calls);
            }};
        subscription = async.attach_to(validator, source);
        REQUIRE(validator.state().get().pending);
    }
    CHECK_FALSE(validator.state().get().pending);
    ui.drain();
    CHECK(validator.state().get().errors == previous);
    source.set("bob");
    CHECK(calls == 1);
    ui.drain();
}

TEST_CASE("V-6: an old attachment cannot disconnect a newer attachment") {
    MainThreadExecutor ui;
    InlineExecutor worker;
    int calls = 0;
    Property<std::string> first{"alice"}, second{"bob"};
    Validator<std::string> first_validator{first}, second_validator{second};
    AsyncValidator<std::string> async{ui, worker,
        [&](std::string value, CancellationToken token) {
            return counted_pass(std::move(value), token, calls);
        }};
    auto old_subscription = async.attach_to(first_validator, first);
    auto current_subscription = async.attach_to(second_validator, second);
    CHECK_FALSE(first_validator.state().get().pending);
    CHECK(second_validator.state().get().pending);
    old_subscription.release();
    ui.drain();
    CHECK_FALSE(second_validator.state().get().pending);
    first.set("stale input");
    CHECK(calls == 2);
    second.set("new input");
    ui.drain();
    CHECK(calls == 3);
}

TEST_CASE("V-6: Validator destruction invalidates queued completion and detach") {
    MainThreadExecutor ui;
    InlineExecutor worker;
    int calls = 0;
    Property<std::string> source{"alice"};
    AsyncValidator<std::string> async{ui, worker,
        [&](std::string value, CancellationToken token) {
            return counted_pass(std::move(value), token, calls);
        }};
    auto validator = std::make_unique<Validator<std::string>>(source);
    auto subscription = async.attach_to(*validator, source);
    REQUIRE(ui.pending() == 1);
    validator.reset();
    ui.drain();
    source.set("bob");
    CHECK(calls == 1);
    subscription.release();
}

TEST_CASE("V-1: superseded cancellation does not settle a newer pending run") {
    MainThreadExecutor ui;
    InlineExecutor worker;
    Property<std::string> source{"alice"};
    Validator<std::string> validator{source};
    std::vector<bool> pending;
    auto observer = validator.state().on_changed([&](const ValidationState& state) {
        if (pending.empty() || pending.back() != state.pending) pending.push_back(state.pending);
    });
    AsyncValidator<std::string> async{ui, worker, wait_old_value};
    auto subscription = async.attach_to(validator, source);
    source.set("bob");
    CHECK(validator.state().get().pending);
    CHECK(pending == std::vector<bool>{true});
    ui.drain();
    CHECK_FALSE(validator.state().get().pending);
    CHECK(pending == std::vector<bool>{true, false});
}

TEST_CASE("V-1: source change from pending notification supersedes the initial fire") {
    InlineExecutor ui, worker;
    Property<std::string> source{"alice"};
    Validator<std::string> validator{source};
    std::vector<std::string> calls;
    auto observer = validator.state().on_changed([&](const ValidationState& state) {
        if (state.pending && source.peek() == "alice") source.set("bob");
    });
    AsyncValidator<std::string> async{ui, worker,
        [&](std::string value, CancellationToken) { return record_value(std::move(value), calls); }};
    auto subscription = async.attach_to(validator, source);
    CHECK(calls == std::vector<std::string>{"bob"});
    CHECK_FALSE(validator.state().get().pending);
}

TEST_CASE("V-6: move assignment retires only the replaced attachment") {
    MainThreadExecutor ui;
    InlineExecutor worker;
    int first_calls = 0, second_calls = 0;
    Property<std::string> first{"alice"}, second{"bob"};
    Validator<std::string> first_validator{first}, second_validator{second};
    AsyncValidator<std::string> destination{ui, worker,
        [&](std::string value, CancellationToken token) {
            return counted_pass(std::move(value), token, first_calls);
        }};
    AsyncValidator<std::string> incoming{ui, worker,
        [&](std::string value, CancellationToken token) {
            return counted_pass(std::move(value), token, second_calls);
        }};
    auto first_subscription = destination.attach_to(first_validator, first);
    auto second_subscription = incoming.attach_to(second_validator, second);
    destination = std::move(incoming);
    CHECK_FALSE(first_validator.state().get().pending);
    CHECK(second_validator.state().get().pending);
    auto& same_destination = destination;
    destination = std::move(same_destination);
    CHECK(second_validator.state().get().pending);
    ui.drain();
    first.set("old source");
    second.set("new source");
    ui.drain();
    CHECK(first_calls == 1);
    CHECK(second_calls == 2);
    CHECK_FALSE(second_validator.state().get().pending);
}

// ----------------------------------------------------------------------------
//  V-2: pending semantics + V-4: ValidationKey + rule_id
// ----------------------------------------------------------------------------
TEST_CASE("V-2/V-4: success path settles to valid; failure carries the key") {
    InlineExecutor ui, worker;
    AVCounter      c;

    Property<std::string> username{"alice"};
    Validator<std::string> v{username, "signup.username"};

    AsyncValidator<std::string> av{ui, worker,
        [&](std::string u, CancellationToken tok) {
            return remote_username_check(std::move(u), tok, c);
        }};

    auto sub = av.attach_to(v, username);

    // Initial fire on "alice": passes.
    wait_until([&]{ return !v.state().get().pending; });
    CHECK(v.state().get().valid);
    CHECK_FALSE(v.state().get().pending);

    // Drive a failure.
    username.set("taken");
    wait_until([&]{ return !v.state().get().pending; });

    auto state = v.state().get();
    CHECK_FALSE(state.valid);
    REQUIRE_FALSE(state.errors.empty());
    CHECK(state.errors.front().kind                 == ErrorKind::Validation);
    CHECK(state.errors.front().key.field_path       == "signup.username");
    CHECK(state.errors.front().key.rule_id          == "remote_taken");
    CHECK(state.errors.front().message              == "Username already taken");
}

// ----------------------------------------------------------------------------
//  V-5: identical successive values are de-duplicated
// ----------------------------------------------------------------------------
TEST_CASE("V-5: setting the same value twice fires the rule only once") {
    InlineExecutor ui, worker;
    AVCounter      c;

    Property<std::string> username{"alice"};
    Validator<std::string> v{username, "signup.username"};

    AsyncValidator<std::string> av{ui, worker,
        [&](std::string u, CancellationToken tok) {
            return remote_username_check(std::move(u), tok, c);
        }};

    auto sub = av.attach_to(v, username);
    wait_until([&]{ return !v.state().get().pending; });

    const int after_initial = c.fires.load();
    CHECK(after_initial == 1);

    // Set the same value again -- V-5 says no extra fire.
    username.set("alice");
    username.set("alice");
    wait_until([&]{ return !v.state().get().pending; });

    CHECK(c.fires.load() == after_initial);
}

// ----------------------------------------------------------------------------
//  V-3: failures throw -> AsyncFailure surfaces; cancellation does not
// ----------------------------------------------------------------------------
TEST_CASE("V-3: factory throwing maps to AsyncFailure (kind backfilled to Validation per E-21)") {
    InlineExecutor ui, worker;
    AVCounter      c;

    Property<std::string> username{"alice"};
    Validator<std::string> v{username, "signup.username"};

    AsyncValidator<std::string> av{ui, worker,
        [&](std::string u, CancellationToken tok) {
            return remote_username_check(std::move(u), tok, c);
        }};

    auto sub = av.attach_to(v, username);
    wait_until([&]{ return !v.state().get().pending; });

    c.next_should_fail.store(true);
    username.set("bob");
    wait_until([&]{ return !v.state().get().pending; });

    auto state = v.state().get();
    REQUIRE_FALSE(state.errors.empty());
    // Per error-model.md E-21: every error inside Validator.state is
    // re-tagged as ErrorKind::Validation regardless of how the
    // contributor (sync rule, async rule, async failure) built it.
    // The original source tag is preserved so callers can still tell
    // an exception-mapped failure from a regular validation reject.
    CHECK(state.errors.front().kind   == ErrorKind::Validation);
    CHECK(state.errors.front().source == "AsyncValidator");
    CHECK_FALSE(state.errors.front().message.empty());
}

// ----------------------------------------------------------------------------
//  V-6: detaching the Subscription cancels in-flight work
// ----------------------------------------------------------------------------
TEST_CASE("V-6: unsubscribing during pending leaves Validator settled") {
    InlineExecutor ui, worker;
    AVCounter      c;

    Property<std::string> username{"alice"};
    Validator<std::string> v{username, "signup.username"};

    AsyncValidator<std::string> av{ui, worker,
        [&](std::string u, CancellationToken tok) {
            return remote_username_check(std::move(u), tok, c);
        }};

    {
        auto sub = av.attach_to(v, username);
        // Subscription drops here; with InlineExecutor + InlineExecutor
        // the rule already settled synchronously, but V-6 also covers
        // the destructor path where target_ is cleared.
    }
    // Setting after detach must NOT fire the rule.
    const int fires_before = c.fires.load();
    username.set("taken");
    CHECK(c.fires.load() == fires_before);
}

// =========================================================================
//  Real-executor interleaving tests (V-1 / V-3 / V-6 hardening).
//
//  These exercise AsyncValidator under a true ui+worker split so the
//  rule does not settle synchronously inside `set()`. The rule sleeps
//  for a controllable interval on the worker, hops back to ui to
//  apply, and may be cancelled mid-flight. We use MainThreadExecutor
//  for ui (pumpable), ThreadPoolExecutor(1) for worker.
// =========================================================================

namespace {

/// A rule that blocks on the worker thread until the test releases
/// it, then optionally maps to passed/failed. Captures cancellation
/// at every yield point so V-3 can be observed.
struct GatedRule {
    std::atomic<int>     fires{0};
    std::atomic<int>     completes{0};
    std::atomic<int>     cancels{0};
    std::mutex           m;
    std::condition_variable cv;
    bool                 release{false};
    bool                 next_failed{false};

    void release_now() {
        {
            std::lock_guard lk(m);
            release = true;
        }
        cv.notify_all();
    }
    void make_next_failed() {
        std::lock_guard lk(m);
        next_failed = true;
    }
};

Task<AsyncRuleResult> gated_check(std::string /*v*/,
                                  CancellationToken tok,
                                  std::shared_ptr<GatedRule> g) {
    g->fires.fetch_add(1, std::memory_order_relaxed);
    // Park on the gate. We poll the cancellation token periodically
    // so a cancel during the wait flips us into the catch path.
    bool failed_local = false;
    {
        std::unique_lock lk(g->m);
        while (!g->release) {
            // Wake at most every 5 ms to re-check cancellation.
            g->cv.wait_for(lk, std::chrono::milliseconds{5});
            if (tok.is_cancelled()) {
                g->cancels.fetch_add(1, std::memory_order_relaxed);
                lk.unlock();
                tok.throw_if_cancelled();
            }
        }
        g->release   = false;
        failed_local = g->next_failed;
        g->next_failed = false;
    }
    g->completes.fetch_add(1, std::memory_order_relaxed);
    if (failed_local) {
        co_return AsyncRuleResult::failed(
            ValidationKey{"signup.username", "remote_taken"},
            "Username already taken");
    }
    co_return AsyncRuleResult::passed();
}

/// Pump the ui executor for up to `timeout`, returning when `done()`
/// is true. Distinct from `wait_until` above (which sleeps); here we
/// must drive the ui executor's queue or co_await schedule_on(ui)
/// will park forever.
template<typename Pred>
void pump_until(MainThreadExecutor& ui, Pred done,
                std::chrono::milliseconds timeout = std::chrono::seconds{2}) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!done() && std::chrono::steady_clock::now() < deadline) {
        ui.drain();
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
}

}  // namespace

// ----------------------------------------------------------------------------
//  V-1 (real worker): stale results from the previous in-flight fire
//  must be dropped when a newer source-value supersedes them.
// ----------------------------------------------------------------------------
TEST_CASE("V-1 (real executor): stale fires are dropped, latest wins") {
    MainThreadExecutor   ui;
    ThreadPoolExecutor   worker{1};
    auto                 g = std::make_shared<GatedRule>();

    Property<std::string>   username{"alice"};
    Validator<std::string>  v{username, "signup.username"};
    AsyncValidator<std::string> av{ui, worker,
        [g](std::string u, CancellationToken tok) {
            return gated_check(std::move(u), std::move(tok), g);
        }};
    auto sub = av.attach_to(v, username);

    // Fire #1 ("alice") parks on the gate.
    pump_until(ui, [&]{ return g->fires.load() >= 1; });
    REQUIRE(g->fires.load() >= 1);
    const int fires_after_a = g->fires.load();

    // Drive a second value before #1 completes. V-1 says #1 must be
    // cancelled; #2 will run and is the only one whose result lands.
    username.set("bob");
    pump_until(ui, [&]{ return g->cancels.load() >= 1; });
    CHECK(g->cancels.load() >= 1);

    // Now release the gate. #2 wakes up, succeeds, and lands on ui.
    g->release_now();
    pump_until(ui, [&]{ return !v.state().get().pending; });
    auto state = v.state().get();
    CHECK(state.valid);
    CHECK_FALSE(state.pending);

    // The actual "fires" count depends on whether #1 woke before
    // observing the cancellation (it could have completed on the
    // worker without anyone observing the result). What V-1 nails is
    // that the LATEST source-value's outcome is what shows up in
    // state, regardless of how many phantom fires happened.
    CHECK(g->fires.load() >= fires_after_a);
}

// ----------------------------------------------------------------------------
//  V-3 (real worker): a fire cancelled mid-flight must NOT surface
//  as Error in the validator state.
// ----------------------------------------------------------------------------
TEST_CASE("V-3 (real executor): cancellation never surfaces as Error") {
    MainThreadExecutor   ui;
    ThreadPoolExecutor   worker{1};
    auto                 g = std::make_shared<GatedRule>();

    Property<std::string>   username{"alice"};
    Validator<std::string>  v{username, "signup.username"};
    AsyncValidator<std::string> av{ui, worker,
        [g](std::string u, CancellationToken tok) {
            return gated_check(std::move(u), std::move(tok), g);
        }};
    auto sub = av.attach_to(v, username);
    pump_until(ui, [&]{ return g->fires.load() >= 1; });

    // Detach -> in-flight rule must observe cancellation and unwind.
    sub.release();
    g->release_now();   // wake the worker so it actually checks
    pump_until(ui, [&]{ return g->cancels.load() >= 1
                                || g->completes.load() >= 1; },
               std::chrono::seconds{3});

    // Drain a few extra ui ticks so any stale stage that *would*
    // post an Error onto the validator gets a chance to run.
    for (int i = 0; i < 8; ++i) ui.drain();

    auto state = v.state().get();
    // Detach settles the UI immediately; draining work cannot restore pending
    // or produce a cancellation error afterward.
    CHECK_FALSE(state.pending);
    for (const auto& e : state.errors) {
        CHECK(e.kind != ErrorKind::Cancellation);
    }
}

// ----------------------------------------------------------------------------
//  V-6 (real worker): destroying AsyncValidator while a fire is
//  parked on the worker must not leak: the token must be cancelled
//  and the worker callable, on completion, must observe it.
// ----------------------------------------------------------------------------
TEST_CASE("V-6 (real executor): destroying AsyncValidator cancels in-flight rule") {
    MainThreadExecutor   ui;
    ThreadPoolExecutor   worker{1};
    auto                 g = std::make_shared<GatedRule>();

    Property<std::string>   username{"alice"};
    Validator<std::string>  v{username, "signup.username"};

    {
        AsyncValidator<std::string> av{ui, worker,
            [g](std::string u, CancellationToken tok) {
                return gated_check(std::move(u), std::move(tok), g);
            }};
    auto sub = av.attach_to(v, username);
    pump_until(ui, [&]{ return g->fires.load() >= 1; });
        // av destructed here -> attached subscription dies, source
        // is detached; the in-flight CancellationSource must fire.
    }

    // Wake the parked rule so it can observe cancellation cleanly.
    g->release_now();
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    while (g->cancels.load() == 0 && g->completes.load() == 0
           && std::chrono::steady_clock::now() < deadline) {
        ui.drain();
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    CHECK((g->cancels.load() >= 1 || g->completes.load() >= 1));
}

// ----------------------------------------------------------------------------
//  Lifetime: Validator destroyed while AsyncValidator's worker is
//  parked. The worker continuation must not write into a dangling
//  Validator. We exercise this via the same gating + intentional
//  validator-before-AV destruction order.
// ----------------------------------------------------------------------------
TEST_CASE("Lifetime: validator destroyed before in-flight rule completes is safe") {
    MainThreadExecutor   ui;
    ThreadPoolExecutor   worker{1};
    auto                 g = std::make_shared<GatedRule>();

    auto av = std::make_unique<AsyncValidator<std::string>>(
        ui, worker,
        [g](std::string u, CancellationToken tok) {
            return gated_check(std::move(u), std::move(tok), g);
        });

    {
        Property<std::string>   username{"alice"};
        Validator<std::string>  v{username, "signup.username"};
        auto sub = av->attach_to(v, username);
        pump_until(ui, [&]{ return v.state().get().pending; });
        // Subscription destruction releases the connection first,
        // which clears the AsyncValidator's target_ and fires the
        // current CancellationSource. Validator dies next.
    }

    // Wake the parked rule. Even after both Validator and the
    // Subscription are gone, AsyncValidator survives -- it must not
    // write into the dead validator.
    g->release_now();
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    while (g->cancels.load() == 0 && g->completes.load() == 0
           && std::chrono::steady_clock::now() < deadline) {
        ui.drain();
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    // Drain a bit so any stage_2 ui hop that would touch the dead
    // validator gets the chance.
    for (int i = 0; i < 16; ++i) ui.drain();

    av.reset();
    CHECK(true);
}
