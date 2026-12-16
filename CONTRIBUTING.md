# Contributing to Aria

Thanks for your interest in improving Aria. This guide covers how to set up,
build, test, and submit changes.

## Ground rules

- **Maintenance first.** Follow the [3.5 maintenance policy](docs/ROADMAP.md).
  Include a reproducer, the affected contract and a regression test. Preserve
  existing SDK consumers. Keep application-specific features in applications.
- **No new external runtime dependency** in the core/runtime/binding layers.
  Adapter dependencies must be versioned and SHA256-pinned through
  `cmake/ariaFetchPinned.cmake`.
- **Every change passes `ctest --output-on-failure`** on at least one of the
  supported toolchains before review.

## Prerequisites

- CMake >= 3.20
- A C++23 compiler: GCC >= 14, Clang >= 19 (AppleClang 21+), or
  MSVC v143 (VS 2022)
- *(optional)* Qt6 >= 6.4 for the Qt adapter

## Build & test

C++23 is the default and minimum for every module and consumer. Exported
CMake targets propagate this requirement to applications.

```bash
cmake -B build/flavors/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/flavors/release -j
ctest --test-dir build/flavors/release --output-on-failure
```

**Use one tree per flavor.** `build/` is a *container* for build trees, not a
build tree — never configure straight into it. Pick a flavor directory and
toggle features with `-D` options on that one directory rather than
spawning a parallel sibling tree (`build-foo/`, `build-ex/`, …) per feature
— a second tree doubles configure/build/test time and drifts out of sync.
To change what gets built, just re-run `cmake -B build/flavors/<name>` with
the option flipped; CMake updates the existing cache in place:

```bash
cmake -B build/flavors/dev -DARIA_BUILD_QT6=ON   # enable an adapter in the same tree
cmake --build build/flavors/dev -j
ctest --test-dir build/flavors/dev --output-on-failure
```

Common options (all default to the value shown; flip on the existing
`build/`):

| Option | Default | Effect |
|---|---|---|
| `ARIA_BUILD_TESTS` | `ON` | unit/fuzz suites + `ctest` |
| `ARIA_BUILD_BENCHMARK` | `ON` | `benchmark/` |
| `ARIA_BUILD_SHARED` | `ON` | runtime/binding as SHARED (required by the cross-dylib acceptance test) |
| `ARIA_BUILD_QT6` | `OFF` | Qt6 adapter |
| `ARIA_BUILD_HTTP` | `OFF` | HTTP/REST/SSE adapter |
| `ARIA_ENABLE_ASAN` / `_UBSAN` / `_TSAN` | `OFF` | sanitizer passes (use a *throwaway* tree only here, e.g. `build/flavors/asan/`, since the flags change the ABI) |

> The one legitimate reason to keep a second tree is a sanitizer/ABI-altering
> build (`-DARIA_ENABLE_ASAN=ON` etc.), because those flags are not safe to
> mix with a normal build in the same cache.

One-liners:

```bash
scripts/build.sh tests      # release + ctest          (macOS/Linux)
scripts/build.sh asan       # debug + ASan + UBSan
scripts/build.sh tsan       # debug + ThreadSanitizer
scripts\build.ps1 tests     # MSYS2 UCRT64             (Windows)
scripts\build-msvc.ps1 tests # MSVC / VS 2022           (Windows)
```

Run the fuzzers (lifecycle / re-entrancy invariants) before touching the
reactive core:

```bash
cmake -B build/flavors/asan -DARIA_ENABLE_ASAN=ON -DARIA_ENABLE_UBSAN=ON
cmake --build build/flavors/asan -j --target aria_fuzz
ARIA_FUZZ_ITERS=200000 ./build/flavors/asan/bin/aria_fuzz
```

## Code style

- Enforced by `.clang-format` and `.clang-tidy` — run both before pushing:

  ```bash
  clang-format -i $(git diff --name-only --diff-filter=ACM | grep -E '\.(hpp|cpp|h)$')
  clang-tidy -p build/flavors/release <changed files>
  ```

- Public symbols live in `aria::` (or `aria::reactive::` / `aria::async::` /
  `aria::binding::`). Users never qualify a constraint name with an
  implementation namespace (see `docs/reference/api-style.md`, S-1).
- Warnings are errors. Do not silence a warning without a one-line comment
  explaining why it is a false positive.

## Tests

- New behaviour requires tests in the matching `modules/*/tests/` suite.
- Behaviour that crosses a documented contract (lifecycle `L-N`, error
  `E-N`, list-diff `LD-N`, diagnostics `D-N`, api-style `S-N`,
  selection `SE-N`) must reference the contract ID in the test name or a
  comment.
- Performance-sensitive changes update `benchmark/` and, if they shift a
  baseline, `benchmark/thresholds.json` with justification.

## Submitting changes

1. Open an issue first for design changes. For a new module, cross-module
   protocol, ABI change or foundational dependency replacement, include a
   proposal with motivation, alternatives, compatibility, tests and rollback.
   Keep the accepted decision in the relevant guide or contract.
2. Keep PRs focused; one logical change per PR.
3. Ensure `ctest --output-on-failure` is green; note which toolchain(s) you
   ran.
4. Update the relevant doc(s) under `docs/` in the same PR.

## Layering rules (do not violate)

```
adapters  →  binding  →  runtime
                 │   ↘     ↙
                 ↓    core  →  abi
               async  →  core  →  abi
```

- `binding` depends on `async` (for `ViewModelScope` / `Navigation`
  cancellation), but `BindingEngine` and its `bind_*` methods stay
  async-agnostic: they operate purely on `Property<T>` and never name an
  `AsyncCommand` type. Wire the async→binding integration through primitives
  like `BindingEngine::bind_view_lifetime`; do NOT add an `AsyncCommand`
  parameter or overload to the engine itself.
- `core` and `abi` have zero external dependencies.

## License

By contributing you agree your contributions are licensed under the project's
MIT License.
