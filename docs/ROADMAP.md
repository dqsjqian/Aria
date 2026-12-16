# Aria 3.5 maintenance policy

**让每个人都有能力创造属于自己的软件。业务是内核，交互是入口。**

Starting December 16, 2026, Aria 3.5 is in maintenance. The public architecture
is stable. There is no scheduled feature backlog. See the [changelog](../CHANGELOG.md)
for changes and [migration guide](migration-guide.md) for compatibility.

## Supported boundaries

- A CLI or batch process can use `aria::core` without a window, adapter, AI
  runtime, network stack or event pump. Hosts share rules, not widget trees.
- `Feature`, `FeatureScope` and `FeatureProvider` are optional. The original
  3.x names and includes remain valid. Compiled ABI stays at 2. Pausing a
  feature does not discard lifetime subscriptions.
- Native UI remains in adapters. The Web host serves HTTP/SSE with [Mira](https://github.com/dqsjqian/Mira).
  Client networking, persistence and deployment belong to applications.
  [AriaTutorial](https://github.com/dqsjqian/AriaTutorial) owns full examples;
  [AriaTools](https://github.com/dqsjqian/AriaTools) exercises integration.

## Maintenance and release criteria

Accept correctness, security, compatibility, packaging, documentation and
measured performance fixes. Start with a reproducer, then a regression test.
Protect [lifetime](reference/lifecycle.md), [error](reference/error-model.md),
[collection](reference/list-diff-contract.md) and [diagnostic](reference/diagnostics.md)
contracts. Preserve existing data and API identities. Breaking changes require
an explicit major-version decision, not a maintenance patch.

Verify an installed SDK outside the source tree, a headless command, optional
components and the affected adapters. Check clean and incremental builds,
offline dependency reuse, cross-library ABI, sanitizers, documentation and
consumer regressions. Report host, simulator and device evidence separately.
Use [matched measurements](reference/performance.md), not speculative speedups.

## Closed design decisions

No parallel SwiftUI framework, new global runtime, second lifetime hierarchy,
per-occurrence identity layer, expanded ABI surface or always-on write tracing
is planned for this line. Retain stable row handles and representative selection
(PD-3). A new design needs a reproducible failure of the supported approach
and a compatibility analysis. User studies and developer productivity estimates
are not release claims or prerequisites for a maintenance fix.
