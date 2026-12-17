<h1 align="center"><img src="docs/marketing/images/aria-banner.svg" width="100%" alt="Aria · One C++23 core for CLI, desktop, mobile and web"></h1>

<p align="center"><strong>Give everyone the power to build software of their own.</strong><br>Our goal: build the world’s most powerful industrial-grade C++23 toolkit for cross-platform apps.</p>

[简体中文](README.md)　·　[Get started](docs/getting-started.md)　·　[Run the example](#start-here)　·　[API](https://dqsjqian.github.io/Aria/)　·　[CI](https://github.com/dqsjqian/Aria/actions/workflows/ci.yml)　·　[MIT](LICENSE)

**[3.5 is a maintenance line](docs/ROADMAP.md)** focused on compatibility, reliability and security fixes.

## One core. Many ways in.

Build a command-line tool without creating a window. Add desktop and mobile interfaces without rewriting the rules.

- **Intent in:** a terminal argument, an AI tool call and a button can trigger the same action.
- **Decisions in C++:** keep state, validation, asynchronous work and recovery in the shared core.
- **Results out:** print a value, return data to a script or update a native control. No screen is required to run or test the logic.

## Start here

**Working with AI?** Give your coding assistant a concrete request:

> Start with a minimal example in [AriaTutorial](https://github.com/dqsjqian/AriaTutorial). Ask what I want to do, build a local version, and leave me the source and tests. On the next change, show the diff and check that existing data still opens.

**Writing code?** Build a ticket cart with `aria::core`. Tickets cost 21 CNY each, and the cart starts with one. The command changes only the quantity. The total updates automatically, without a UI or an event loop.

```cpp
#include <aria/aria.hpp>
#include <iostream>

int main() {
    constexpr int ticket_price = 21;
    aria::Property<int> quantity{1};
    aria::Computed<int> total{[&quantity] {
        return ticket_price * quantity.get();
    }};
    aria::Command<> add_ticket{[&quantity] {
        quantity.set(quantity.get() + 1);
    }};

    auto subscription = total.on_changed([](int amount) {
        std::cout << amount << " CNY\n";
    });
    add_ticket.execute();
    subscription.release();
    add_ticket.execute();

    std::cout << "Total: " << total.get() << " CNY\n";
    return 0;
}
```

```text
42 CNY
Total: 63 CNY
```

The first addition triggers the callback, which prints `42 CNY`. Calling `subscription.release()` stops notifications, not the calculation. Adding another ticket no longer prints an update, but `total.get()` still returns 63 at checkout.

Save the program as `main.cpp`. With an installed SDK, request only what you use:

```cmake
find_package(aria CONFIG REQUIRED COMPONENTS core)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE aria::core)
```

To build and test the framework from source, use a C++23 toolchain and Python 3.14+ in the repository root:

```sh
python scripts/build.py --test --dry-run
python scripts/build.py --test
```

The first build may fetch pinned tools and dependencies. [Offline builds, updates and rollback](docs/dependencies.md) · [Toolchains](scripts/README.md)

## Add capabilities as needed

| Need | Entry point |
|---|---|
| State, derived values, commands and collections | [Reactive core](docs/guide/reactive-core.md) |
| Activation, child features or cancellation | [Feature lifecycle](docs/guide/feature.md) · [Async](docs/guide/async.md) |
| Modules and localization | [Optional components](docs/guide/application-composition.md) |
| Desktop, mobile or web interfaces | [Qt](docs/guide/adapters/qt6.md) · [AppKit](docs/guide/adapters/appkit.md) · [UIKit](docs/guide/adapters/uikit.md) · [JNI](docs/guide/adapters/jni.md) · [HTTP](docs/guide/adapters/http.md) |

Target Windows, macOS, Linux, iOS and Android with platform-specific views. The optional web adapter uses [Mira](https://github.com/dqsjqian/Mira) for HTTP/SSE. C++ runs in the server process, not the browser.

## Built with Aria

[AriaTools](https://github.com/dqsjqian/AriaTools) · [AriaAgent](https://github.com/dqsjqian/AriaAgent) · [AriaRead](https://github.com/dqsjqian/AriaRead)

![Three open-source apps built with Aria](docs/marketing/images/aria-eco.en.svg)

[Docs](docs/index.md) · [Architecture](docs/architecture.md) · [Measurements](docs/reference/performance.md) · [Maintenance policy](docs/ROADMAP.md) · [Changelog](CHANGELOG.md) · [Contribute](CONTRIBUTING.md) · [Notices](THIRD_PARTY_NOTICES.md)
