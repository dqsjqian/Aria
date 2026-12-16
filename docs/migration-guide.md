# Migrating to Aria

Use the [changelog](../CHANGELOG.md) to identify the source and target versions. The dependency lock and [build instructions](dependencies.md) for the target version take precedence over historical examples.

## Existing 3.x applications

New code can include `aria/binding/feature.hpp`, `aria/binding/feature_scope.hpp` and `aria/app/feature_provider.hpp` in a checkout that provides them. `Feature`, `FeatureScope` and `FeatureProvider` share their predecessors' type identities. Old includes and `ViewModel`, `ViewModelScope`, `ViewModelProvider` still work. Existing code does not need a bulk rename. A plain feature using `aria::core` needs no base class or UI.

## From 2.x to 3.x

- Rebuild all modules and consumers with C++23. Remove lower language overrides. Validate individual facilities on the target compiler and standard library.
- Replace vendored dependencies and submodules with the verified `dependencies.json` selection. Keep fixed versions explicit; use [source overrides](dependencies.md) only for trusted code. CI and offline builds need the corresponding archives or prepared SDK.
- HTTP moved to Mira. Replace `native_server()` integrations with `register_command()` for application actions or keep custom HTTP routes on a separate host. This is not a transparent URL mapping. A static HTTP SDK needs the exact Mira version it was built with. Shared HTTP embeds Mira, but TLS dependencies still apply.
- Keep REST/SSE protocol 2. Use numeric bind addresses or `localhost` for IPv4 loopback. Static mounts supply `index.html` and content types, not ranges or directory listings. Do not relax peer verification. `tls_ca_file` requires client authentication.
- The HTTP worker setting is automatic at 0; explicit counts start at 2. Streaming connections have a separate `max_sse_clients` limit (0 selects the default). `SmartMarshal` or `AlwaysPost` dispatches input to the graph owner, so a successful POST can precede the state update. See [HTTP](guide/adapters/http.md) for the compiled example and limits.

## From 1.2.x to 2.x

- Rebuild app, plugins and adapters together. Do not mix ABI 1 and 2 in a graph. Exported targets link `aria::abi`. Deploy its library in shared builds. Compiler, standard library and build options must match. Independent static copies do not share graph state. C++20 was the 2.x minimum; 3.x requires C++23.
- `ListChange<T>::item` is an owning `shared_ptr<T>`. Retain it and the non-null Reset `snapshot` when queueing changes. Apply events in order to the receiver's mirror, not by re-reading the producer's final state. Stable sort can emit Move for equivalent keys. Repeated handles receive events per occurrence. See the [list contract](reference/list-diff-contract.md).
- Replace `Subscription::detach()` with `release()`. Callbacks not yet started are skipped; one already running may finish. Bags release in reverse order. Keep the `shared_ptr` returned by `main_dispatcher()` alive. Only the owner pumps `SimpleDispatcher`. Converters and factories retain state; `inplace_function` expects copyable targets.
- Upgrade the browser SDK with the host. Replace `subscribe("view.enabled", fn)` with `subscribe("view", fn, "enabled")`; read `getState("view", "enabled")`. Each subscription owns its own unsubscribe handle. Protocol 2 uses numbers for safe integers and decimal strings on the wire for larger ones. The SDK returns BigInt for the latter; convert it explicitly before JSON serialization. Never send an unsafe JS number.

## From another toolkit

| Existing idiom | Aria equivalent |
|---|---|
| Qt `NOTIFY`, `BehaviorSubject`, `INotifyPropertyChanged` | `Property<T>` with equality gating. Keep the `Subscription` from `bind()` or `on_changed()` alive. |
| Combined values, computed getters | `Computed<T>` for derived state. `debounce` and `throttle` need a scheduler. |
| Qt actions or WPF `ICommand` | `Command<>` tracks reads in its predicate; parameterized commands need explicit re-evaluation. |
| List models, `ObservableCollection`, collection views | `ObservableList<T>`, `FilteredList`, `SortedList`, `GroupedList`, `Selection` and `MultiSelection`. Keep platform-specific model types when the platform requires them. |
| Two-way conversion | `bind_text_converted` with `try_to_model`; use one-way bindings for read-only sources. |
| Dispatcher or `ObserveOn` | Marshal updates to the graph owner using `IDispatcher::post` or `schedule_on`. See [threading and teardown](reference/lifecycle.md). |
