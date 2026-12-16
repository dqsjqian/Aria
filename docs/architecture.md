# Architecture

Aria exists to give everyone the power to build software of their own. The
first version might start with a conversation. The next one must still be a
normal C++23 project that another person can read, test and change.

[Maintenance policy](ROADMAP.md) · [Architecture diagram](marketing/images/aria-arch.svg)

## The Aria principle: one core, many ways in

**业务是内核，交互是入口。界面可以没有，规则只写一次。**

The application is defined by the decisions it makes, not by a screen.
A host sends an intent and observes a result. It can be a CLI, an AI tool,
a batch job, or a native window. A host does not have to implement `IView`.

| Host | Input | Output | Additional requirements |
|---|---|---|---|
| CLI / automation | Arguments or stdin | stdout, stderr and exit status | None beyond `aria::core` for reactive commands |
| In-process agent or job | Typed call | Result or subscription | Application controls permissions and lifetime |
| Native UI | Gesture, edit or selection | Native controls | Binding and the selected adapter |
| Web UI | HTTP actions | REST / SSE | Optional HTTP host and Mira |

- **Intent in.** Parse arguments or translate a gesture into a user action.
  Layout, keyboard behavior, focus, animation and accessibility stay native.
- **Decide once.** Shared C++ owns identity, validation, state transitions,
  persistence decisions, cancellation and recovery. Keep platform APIs behind
  services. A plain class is enough; opt into lifecycle helpers when useful.
- **State out.** The core publishes observable values and available actions.
  Views render them, never carrying a second copy of a business rule.

For example, a native dialog asks whether to save an edited note. The shared
core decides whether navigation is allowed, keeps the draft on write failure
and selects the next note only on success or explicit discard. A different
platform can use an inline prompt without rewriting any of those rules.

**Design test:** Can the application finish that interaction in a test without
creating a window? Can a second host use the same test without copying a
branch? If not, examine the boundary before adding a framework abstraction.

## Design goals

1. **One core, optional hosts.** Use the logic directly, from a CLI, or through
   desktop, Android JNI, iOS UIKit and browser adapters.
2. **Explicit dependencies.** Core templates link the compiled `aria::abi`
   foundation. Add `runtime`, `binding`, and platform adapters as needed.
3. **Defined binary boundaries.** Shared modules use the same foundation and
   compatible C++ ABIs. Template layout changes require recompilation; major
   boundary changes receive a new ABI version.
4. **Compile-time contracts.** Concepts constrain reactive sources, values,
   and callbacks at their public entry points.
5. **Measured performance.** Graph operations stay on one owner thread and
   reuse traversal storage. Allocations depend on value types, subscription
   setup, and growth; benchmarks measure actual workloads and build settings.
   Signal callbacks run outside registry locks.

## Layer model

```
                      Application code
                              │
            ┌─────────────────┼─────────────────┐
            ▼                 ▼                 ▼
        Adapters       Adapters           Adapters
       (Qt6/AppKit)   (JNI/UIKit)        (HTTP/Web)
            │                 │                 │
            └────────┬────────┴────────┬────────┘
                     ▼                 ▼
              ┌────────────┐    ┌─────────────┐
              │   binding  │    │   runtime   │  ← shared libs
              └─────┬──────┘    └──────┬──────┘
                    └─────────┬────────┘
                              ▼
                  ┌──────────────────┐
                  │   core / async   │   ← header-only templates
                  └─────────┬────────┘
                            ▼
                  ┌──────────────────┐
                  │       abi        │   ← shared foundation
                  └──────────────────┘
```

The diagram above shows the base layers and adapters. Two independent optional
capabilities sit alongside the adapters: `aria::i18n` links core for catalogs,
locale state and reactive text bindings; `aria::app` links binding and
runtime for module registries, feature factories, contributions and slots.
Neither requires a platform adapter, a JSON package or networking. See
[Localization and Application Composition](guide/application-composition.md)
for ownership, lookup, registration and migration contracts.

### `aria-abi`

The compiled foundation owns type-erased signals, version metadata, the
process-wide reactive graph, diagnostic storage, and the delayed scheduler
base. It follows `ARIA_BUILD_SHARED`: shared by default, static for a
statically linked application. `aria::core` links this complete foundation;
using a Property does not require linking runtime services.

Shared modules must link the same foundation library. Independently linking
static copies into multiple plugins creates separate global state. C linkage
does not bridge incompatible C++ standard libraries: hosts and adapters must
use compatible compiler, standard-library, runtime, and configuration ABIs.
The 2.0.0 boundary uses `ARIA_ABI_VERSION == 2`.

### `aria-core`

Header-only templates that build on a single **reactive dependency-graph**
engine (see `aria/reactive/`):

- `Property<T>` — a **source node**. Writes mark dependents dirty; reads
  auto-register the active evaluation (Computed / Effect) as a dependent.
- `Computed<T>` — a **derived node**. The body is a plain lambda with *no*
  explicit dependency list; every Property read inside is tracked
  automatically. Values are recomputed lazily on `get()`, cached until a
  real value change invalidates the cache.
- `Effect` — an **autorun observer**. Re-runs whenever any Property/Computed
  it read last time changes. Returns a `Subscription` for lifetime control.
- `Command<Args...>` — an invokable with a `CanExecute` predicate that
  itself plugs into the reactive graph, so `enabled` bindings update
  automatically as their dependencies change.
- `ObservableList<T>` — fine-grained list change stream
  (`Insert`/`Remove`/`ItemChanged`/`Reset`).
- `Subscription` — a RAII handle (internally `shared_ptr<void>` with a
  custom deleter) returned by every observer-adding API.
- `Validator<T>` — declarative rule chains that reuse the same engine.

The engine supports `reactive::batch([&]{ ... })` for grouping writes into
one notification sweep, and `reactive::untracked([&]{ ... })` for reads
that should *not* register a dependency edge.

### `aria-async`

C++ coroutine support, with C++23 as the framework minimum. Built around a minimal `Task<T>` (lazy, single-shot,
exception-safe), an `IExecutor` interface, and a `ThreadPoolExecutor`. The
`schedule_on(executor)` awaitable lets you hop between threads with
`co_await`.

### `aria-runtime`

Process-wide services compiled into **one** shared library:
- `EventBus` — type-erased pub/sub (loose coupling between view-models)
- `Container` — IoC singleton/transient/factory
- `Dispatcher` — abstract main-thread runner (with portable
  `SimpleDispatcher` for tests and console apps)
- `Logger` — leveled logging with pluggable sink

Putting these in a shared library guarantees one instance per process even
when the process loads multiple plug-ins.

### `aria-binding`

Translates between view-models (Property/Command) and platform widgets via
`IViewAdapter`. Each adapter implements a small set of read/write/observe
operations; `BindingEngine` glues them to bind one-way and two-way.

#### Adapter conformance & application wiring

Qt6, AppKit and UIKit are all **production-grade adapters**:

* All three share the same internal shape — a `pimpl` `Impl` struct,
  a per-view-per-kind `Bridge` cache (the per-`IView` map of native
  ObjC delegates / target-action wrappers), and `aria::abi::SignalErased`
  fan-out that lets every observer subscription detach via
  `disconnect_via_weak`. ARC retention of bridging objects is anchored
  on the `NSView*` / `UIView*` itself with `objc_setAssociatedObject`,
  so adapter-side state lives exactly as long as the native widget.
* `IView::~IView` calls `fire_destroy_()` while the native handle is
  still live, which gives `BindingEngine` a deterministic moment to
  drop the per-view subscription bucket before the storage is
  reclaimed.
* The `adapter_conformance` battery in
  `modules/binding/include/aria/binding/testing/adapter_conformance.hpp`
  is the single contract pinning all three adapters: 12 cases /
  25 assertions covering text / bool / int / double two-way, click,
  command + can_execute → enabled, view-destroy safety, and
  feedback-loop suppression for converter-based bindings. Platform
  conformance coverage belongs in tests rather than application demos.
* [AriaTools](https://github.com/dqsjqian/AriaTools) is the flagship
  cross-platform application for Qt, iOS, and Android (Web support is a
  work in progress). It owns end-to-end application wiring, while this
  repository keeps adapter contracts and minimal focused snippets.
* Saturating int64/uint64 → int narrowing for native widgets that
  top out at `int` (NSStepper, UIStepper, QSpinBox) lives in
  `modules/binding/include/aria/binding/detail/numeric_saturate.hpp`
  and is shared by all three adapters. On overflow the value is
  clamped to `[INT_MIN, INT_MAX]` and **at most one**
  `runtime::Logger::warn` entry is emitted per
  `(op_label, direction)` tuple per process (per-dylib in SHARED
  builds — adapter labels are namespaced `qt::*` / `appkit::*` /
  `uikit::*` so dedup never collides across dylibs). Direction is
  one of `over` / `under`; over- and under-flow on the same label
  carry independent budgets. A hard cap of 256 distinct keys
  protects against pathological label generation. Tests can call
  `aria::binding::detail::reset_saturate_warning_dedup_for_testing()`
  to re-arm the budget — production code must not.

#### HTTP adapter (`modules/adapters/http`)

The HTTP adapter (`aria::adapters::http::HttpAdapter`) is structurally
the same as Qt/AppKit/UIKit — same `IView` and `IViewAdapter` contract
— but the "native handle" it wraps is a logical string id, not a
widget pointer. State pushed through the `IViewAdapter` setter API
fans out via Server-Sent Events to every connected browser; inbound
REST requests dispatch back into the registered observer callbacks
the same way Qt's `editingFinished` does.

The implementation is intentionally compact: the HTTP/1.1 + SSE server
is provided by the vendored single-header [cpp-httplib]
(`third_party/cpp-httplib/httplib.h`, MIT) and all JSON encode/decode by
the vendored single-header [nlohmann::json]
(`third_party/nlohmann_json/`, MIT). Both are header-only and committed
into the tree, so enabling the adapter adds **no new external
build-system dependency** beyond what already ships in `third_party/`
(HTTPS additionally builds the vendored OpenSSL when
`ARIA_HTTP_ENABLE_TLS=ON`). What aria *owns* lives in a single
`http_adapter.cpp`: the wire protocol, the view registry + shadow state,
subscription dispatch, and the SSE fan-out across connected clients. The
browser side is a vanilla-ESM SDK
(`modules/adapters/http/web-sdk/aria_client.js`) that works in any
modern browser without a build step.

This adapter is the **right shape for "C++ stays on a server, browser
is a thin client"** — desktop apps with a web admin panel, headless
services with a debug UI, local debug dashboards. Aria does not ship a
browser-resident C++ runtime. See
[HTTP and SSE](guide/adapters/http.md) for the current protocol and a compiled example.

## Subscription safety

A common bug in observer-based frameworks is calling `unsubscribe()` after
the publisher has been destroyed. aria prevents this by design:

```
Subscription  =  std::shared_ptr<void>   (with custom deleter)
```

The shared handle **owns its disconnect action**. Dropping the handle calls
the deleter, which itself only touches the publisher through a
`std::weak_ptr` — so if the publisher is already gone, disconnect is a
no-op. There is no type-erased pointer chasing and no risk of
use-after-free.

This is verified by the unit test `Property: subscription survives Property
destruction`.

## Threading model

aria is not monolithic in its concurrency story — different subsystems
make different trade-offs, and the division is deliberate:

### Reactive graph (`Property` / `Computed` / `Effect`) — single-threaded

The reactive engine runs on exactly **one** "graph thread", typically
the UI thread of your application.

- `get()` / `set()` / `mutate()` assert they are on the graph thread;
  debug builds fire an assertion on violation.
- No locks are taken on the hot path: reads and writes touch the graph
  directly, and `reactive::batch([&]{ ... })` coalesces nested writes
  into a single flush at the outermost boundary.
- `reactive::untracked([&]{ ... })` reads a value without registering
  a dependency edge.

To update a Property from a background thread, marshal through the
runtime's `Dispatcher`:

```cpp
pool.submit([dispatcher]{
    auto result = do_slow_work();
    dispatcher->post([result]{
        my_property = result;   // now on the graph thread
    });
});
```

The `aria-async` coroutine helpers make this even cleaner:

```cpp
co_await schedule_on(pool);               // background work
auto r = compute_heavy();
co_await schedule_on(main_dispatcher);    // hop to UI / graph thread
my_property = r;
```

### Fire-and-forget signals — thread-safe

(`ObservableList`, `EventBus`, Command's `CanExecuteSignal`.)

These live outside the reactive graph and have always been free to
cross threads. Their internal `abi::SignalErased` takes a brief
unique-lock for emit/connect/disconnect, but **observer callbacks are
invoked without holding any publisher lock**, so handlers can touch
the publisher (or any other signal) without deadlock.

> **Command predicate still runs on the graph thread.** The
> `CanExecuteSignal` itself is thread-safe and can be observed from
> anywhere, but the predicate installed in a `Command<>` reads
> `Property` / `Computed` values, so the internal `Effect` that
> auto-tracks it must fire on the graph thread. In practice this is
> automatic: the reactive graph is single-threaded, so the Effect
> runs wherever writes to its upstream Properties happen — which is
> exactly where the docs require them to happen.

`ObservableList<T>` in particular uses `std::shared_mutex` internally
so snapshots, lookups, and mutations are safe from any thread. It is
deliberately **not** a reactive-graph node: a collection-level change
notification is coarser than the per-value versioning the graph uses,
and the lock-based model composes naturally with the async runtime.

## ABI stability scope

The "ABI stable" promise in the README applies to a specific set of
boundaries, not to every type in the repo:

| Layer / symbol                                 | ABI status |
|------------------------------------------------|-----------|
| `aria-abi` (`SignalErased`, version metadata)  | stable within a major version |
| `aria-runtime` non-template exports (`EventBus`, `Container`, `Dispatcher`, `Logger`) | stable within a major version |
| `aria-binding` non-template exports (`BindingEngine` type-erased parts, `IViewAdapter` vtable) | stable within a major version |
| `aria-core` templates (`Property<T>`, `Computed<T>`, `Command<...>`, `ObservableList<T>`) | **source-compatible**, not binary-stable — they are instantiated in the user's TU |
| `IView` base class (data members `destroy_signal_`, `fired_`) | tied to `aria-binding`; adapters recompiled with a new binding release are expected |

In other words: if you ship a plug-in that only talks through
`aria-runtime` / `aria-binding` **vtables** and ABI handles, it can
continue to work across minor upgrades. If you ship a plug-in that
inlines `Property<T>` or derives from `IView` in its own DLL, treat
every minor release as a rebuild boundary.

## Memory ownership

The ownership rules divide along the same lines as the threading model.

### Reactive graph (`Property`, `Computed`, `Effect`)

Dependencies between nodes are held as **intrusive doubly-linked edges**
(`reactive::Edge`), not as reference-counted handles. A `Subscription`
returned from `Property::on_changed` / `Effect::into_subscription` /
`Computed::bind` is a `shared_ptr` to the Reaction node; dropping the
handle destroys the node, which in turn detaches every edge in O(deps).
Because edges are intrusive, the publisher never owns the subscriber and
vice-versa — there are no reference cycles to leak.

### Signal-backed events (`ObservableList`, `EventBus`, `Command::CanExecuteSignal`)

These use the ABI-stable `abi::SignalErased`, whose control block is a
`shared_ptr`. A `Subscription` keeps only a `weak_ptr` to that control
block:

- If the publisher is still alive when the Subscription is dropped, the
  slot is removed from the signal.
- If the publisher is already gone, the weak lock fails and disconnect is
  a silent no-op — no use-after-free.

`ObservableList<T>` in particular holds `shared_ptr<T>` for its elements
and creates per-item subscriptions whose handlers also go through the
same weak-handle dance, so a destroyed list never leaks dangling slots
on its items.

Taken together these rules guarantee:

- **No cycles** — subscriptions never own the publisher.
- **No use-after-free** — disconnect is always weak-guarded.
- **No races on the control block** — refcounting is intrinsically
  thread-safe.

### Binding-engine lifetimes

`BindingEngine` sits between the feature side (`Property`, `Command`)
and the platform view side (`IView`). It takes responsibility for one
of those two sides only:

- **View lifetime is handled by the engine.** Every `bind_*` call
  routes its subscriptions through a per-view bucket; when
  `IView::on_destroy` fires, the bucket is cleared and the map entry
  erased, so no later `prop.on_changed` callback ever dereferences a
  dead view. Destroying the engine releases every bucket in one shot.
- **Source lifetime is handled by the caller.** The engine captures
  `Property` and `Command` by reference. Keep the feature alive until
  the host calls `engine.clear()` or destroys its engine. Declare the engine
  after its sources so reverse member destruction disconnects it first.
  Never require an engine just to execute a command.

## Future work

Expansion follows the concrete-consumer triggers in the [roadmap](ROADMAP.md):

- Swift/SwiftUI integration when a consumer justifies validating C++ interop
  or Objective-C++ bridging against Aria's templates, callbacks, and coroutines.
- Reflection-based auto-binding when standard C++ reflection is available
  across supported toolchains and a concrete consumer needs it.

## ABI Stability Policy

Aria is split across modules with deliberately different stability
contracts. The short version:

| Module | Surface | Stability |
|---|---|---|
| `aria-abi`     | C-style header (`aria/abi/*.hpp`), no templates | **True ABI**: stable across minor versions, breaks only on a major bump. The macro `ARIA_ABI_VERSION` is the source of truth. |
| `aria-runtime` | Non-template runtime services (Container, Dispatcher, Logger, EventBus glue) | **True ABI**: stable like `aria-abi`. The dynamic library can be replaced under a consumer at install time. |
| `aria-binding` | `BindingEngine`, `IViewAdapter`, `IView` (non-template) | **True ABI**: stable like `aria-abi` / `aria-runtime`. |
| `aria-core`    | `Property<T>`, `Computed<T>`, `Command<...>`, `ObservableList<T>`, `FilteredList<T>`, `SortedList<T>`, `MappedList<S,T>`, reactive graph internals | **Source-only**: every header is compiled into the consumer's translation unit; the symbols emitted are mangled by `T` and live in the consumer binary. *No* binary compatibility across builds is offered or required. |
| `aria-async`   | `Task<T>`, `AsyncCommand<R, Args...>`, `with_timeout`, `retry*`, `CancellationToken` | **Source-only**, same reasoning. |
| `aria-adapters-*` | Qt6 / AppKit / UIKit glue | **Source-only** at the moment. AppKit / UIKit modules ship as INTERFACE / OBJECT targets (compiled inside the consumer Xcode app); all three adapters are production-grade and pinned under the same `adapter_conformance` battery. A future packaging change may move them behind `aria-binding`'s ABI line once Windows DLL parity is needed. |

### What "ABI stable" means concretely

A consumer that links against `libaria_runtime.X.dylib` can be
upgraded to `libaria_runtime.Y.dylib` (where `X` and `Y` share a
major version) without recompiling, provided:

* No virtual function in an exported class has changed signature or
  ordering.
* No struct exported by an `aria-abi` / `aria-runtime` /
  `aria-binding` header has changed layout.
* No symbol previously exported has been removed.

How this is checked today
------------------------

The macOS CI job builds the pinned `v3.4.2` baseline and the candidate
with the same compiler and Qt installation. `.github/scripts/check-exports.py`
rejects missing libraries, empty symbol tables or removed exports from
`abi`, `runtime`, `binding`, `i18n` and `qt6`. Additions are allowed.

The `abi-smoke` job separately exercises real shared-library boundaries for
`IProperty<T>` and the reactive graph. Installed consumers check the loaded
library with `aria::abi::abi_matches_headers()` and `runtime_version_string()`.
Symbol preservation is necessary, not sufficient: changes to virtual slot
order, object layout and calling conventions still require explicit review.

The layout guarantee also assumes a consumer built with the same compiler and
standard library as the library itself — `IViewAdapter`'s virtual signatures
pass `std::string` and `std::function` by value, so a mixed-stdlib link is
outside the promise regardless of ABI version.

Source-only modules (`aria-core`, `aria-async`, `aria-adapters-*`) are exempt
— their symbols recompile inside each consumer.

### When you SHOULD care

* Building Aria as a shared library and shipping the .dylib /
  .so / .dll separately from the application binary.
* Plug-ins that load adapter implementations at runtime via
  `dlopen`. (Plug-in surface = `IViewAdapter` + the runtime / abi
  modules. The plug-in itself can use `aria-core` freely *inside*
  its own translation unit; that does not cross the ABI boundary.)

### When you SHOULD NOT care

* Static linking the entire framework into a single executable.
* Statically linking `aria-core` for `Property<MyDomainType>` —
  the compiler will inline and template-instantiate everything in
  your TU; "ABI" is irrelevant.

### IProperty

A type-erased `IProperty` virtual interface (`get_any` / `set_any` /
`subscribe_any` / `type`) lets plug-ins observe and mutate
`Property<T>` instances without sharing the concrete `T`.
`aria::Property<T>` inherits from `aria::IProperty` and
implements all four virtuals; the cost is one virtual call plus a
`std::any` round-trip per access.

The cost numbers (Apple Silicon, -O3, single-threaded
`bench_iproperty`):

| Operation                              | ns/op |
|----------------------------------------|-------|
| `Property<int>::peek()`                | ~0.3  |
| `Property<int>::get()`                 | ~1.4  |
| `IProperty::get_any() + any_cast<int>` | ~6.0  |
| `Property<int>::set(i)`                | ~180  |
| `IProperty::set_any(any{i})`           | ~187  |

Type erasure adds ~5-7 ns over the template path on get / set for
trivially-copyable payloads (the int payload fits in `std::any`'s
SBO). Larger payload types pay for an additional heap allocation
when `std::any` spills out of its SBO. Either way, template-direct
should still be preferred in hot paths inside the host module;
plug-in / RPC / live-binding boundaries are the right place to pay
the type-erasure cost.

A cross-dylib smoke test (load a plug-in and operate on its
`IProperty*` from the host) is **not** shipped today. It is gated
on a real plug-in driver appearing — without one, building the
necessary CI matrix to validate libc++ ↔ libstdc++ ABI parity is
all cost and no signal. The interface is fully usable inside a
single binary today; cross-dylib will land when there is a real
customer for it.

The header lives at `modules/core/include/aria/i_property.hpp`;
the implementation is inline in
`modules/core/include/aria/reactive/property.hpp`; the bench is
`benchmark/bench_iproperty.cpp`; the tests are
`modules/core/tests/test_i_property.cpp`.

## Coroutine race model

`aria-async` ships several awaitable combinators that resolve the
parent coroutine from one of multiple signaller paths:

| Combinator | Signallers |
|---|---|
| `with_timeout(..., OnTimeout::Cancel)` | inner coroutine (cooperative; deadline only flips a token) |
| `with_timeout(..., OnTimeout::Fail)`   | inner coroutine **vs** deadline timer |
| `when_any(...)`                        | N input tasks, first wins |
| `when_any_cancellable(...)`            | N factories receiving tokens; winner cancels losers |

All race-style combinators share a single primitive — `detail::RaceSlot<R>`
in `modules/async/include/aria/async/detail/race_slot.hpp` — and a
**two-phase publication protocol** (hardened after a peer-review
found a publication race in the original single-atomic design):

1. **Phase 1 — CLAIM (writer-resource CAS).** Each signaller calls
   `slot.try_claim(code)`; the CAS targets a private `claimed_`
   atomic that the parent NEVER observes. Only the first signaller
   to flip it wins the writer slot. Late signallers silently drop.
2. **Phase 2 — WRITE then PUBLISH (winner-only, ordered).** The
   winner populates `slot.result` (a
   `std::variant<monostate, value, exception_ptr>`) and
   `slot.winner_index`, **then** calls `slot.publish(code)`, which
   release-stores the same code into the parent-observed `winner_`
   atomic. The parent's `await_ready` / `await_suspend` acquire-load
   `winner_`; observing a non-zero value synchronises-with the
   release-store and guarantees `result` is fully written.
3. **Phase 3 — RESUME (mu_-serialised handle handoff).** The winner
   finally calls `notify_winner_resume()`, which under `mu_` reads
   `parent_handle` and resumes (or no-ops if the parent has not yet
   stored its handle — the parent's `await_suspend` tail re-checks
   `winner_` under `mu_` and skips suspension).

Why two atomics instead of one: the original protocol stored the
winner code BEFORE `result` was written, so a parent observing
`winner_ != 0` via `await_ready()` (which does NOT take `mu_`) could
rush into `await_resume()` and read an unpublished `result` — UB.
Splitting into "claim" (writer-resource lock, internal) and "winner /
published" (release-store AFTER result is written, parent-observed
under acquire) closes the window without changing the public awaiter
API.

`mu_` does NOT serialise result publication — that is handled by
acquire/release on `winner_`. `mu_` serialises the orthogonal
handle-handoff race so exactly one of {publisher.resume,
parent.skip-suspend} fires.

`await_suspend` returns `false` (skip suspension) whenever it
re-checks `winner_` under `mu_` and finds the slot already published.
This is the standard C++ coroutine-protocol opt-out for "the work
is already done; do not park me".

### `when_all` is NOT race-style

`when_all` waits for ALL inputs to complete and lacks a winner CAS.
Its `await_suspend` publishes the parent handle through an atomic
(`detail::WhenAllParentHandle`, a `std::atomic<void*>` with
release-store / acquire-load) *before* spawning any driver. Drivers
load the handle only after the `remaining_` atomic counter hits zero,
so even a synchronously-completing single-task `when_all(...)` observes
the published handle. Because the handle now lives in an atomic, the
handoff is TSan-clean and its correctness no longer depends on the
ordering of the two halves of `await_suspend` — the store-before-spawn
order is retained purely as an optimisation.

### What this primitive does NOT solve

* **Non-cooperative inner work in `OnTimeout::Fail`**. The inner
  coroutine continues running detached after the timer wins.
  RaceSlot guarantees the parent is unblocked promptly and the
  late inner result is not delivered, but it cannot kill an
  uncooperative inner — that is a fundamentally cooperative
  property of the inner work.
* **`OnTimeout::Cancel` + no-token factory is observe-only.** When
  the factory does not accept a `CancellationToken`, the timer has
  no channel to ask the inner work to stop. Combined with the
  default `OnTimeout::Cancel`, the deadline can only OBSERVE the
  inner outcome and re-label it as `TimeoutError` AFTER the inner
  work finishes naturally — the caller does NOT get a prompt
  timeout. For real fail-fast deadlines, either pass a
  token-accepting factory (so the inner can cooperatively unwind)
  or use `OnTimeout::Fail`. This combination is preserved as a
  deliberate "best-effort observe" mode and is documented at the
  top of `aria/async/timeout.hpp`.
* **`when_all` parent-handle handoff** is now an atomic
  (`std::atomic<void*>` in `detail::WhenAllParentHandle`,
  release-store / acquire-load), so `when_all` IS TSan-clean and a
  candidate for TSan stress. The ordering invariant is enforced by the
  atomic rather than by program-logic statement ordering.

### Tracking

The race model is implemented as a single shared `RaceSlot<R>`
primitive plus the two-phase publication protocol described above.
All race-style awaiter `await_suspend` paths are audited for the
publication-window hazard and covered by `test_race_slot_publish`
plus the TSan stress harness.
