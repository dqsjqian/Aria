# 快速开始

**先做一个能用的小应用。** 打开 [AriaTutorial](https://github.com/dqsjqian/AriaTutorial) 中的桌面示例 `ch15_qt6`，请编程助手把人数改成可编辑字段。试着修改人数，检查人均金额是否随之更新；再输入零，确认结算按钮被禁用。继续改需求前，先留一份能运行的副本。

已经使用 C++ 了？下面的说明将构建框架，然后 [在单独的应用程序中使用它](#use-aria-in-an-application)。

## 构建

Aria 要求使用 C++23。跨平台构建入口需要 Python 3.14+：

```bash
python -m pip install -r requirements-build.txt
python -m forgedeps init /path/to/shared-dependencies
python scripts/build.py --build-dir build/flavors/release --config Release --test
```

要显式选择 C++23，请在配置时添加 `-DCMAKE_CXX_STANDARD=23`。

```bash
cmake -B build/flavors/cxx23 -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=23
cmake --build build/flavors/cxx23 -j
ctest --test-dir build/flavors/cxx23 --no-tests=error --output-on-failure
```

CMake 通过 ForgeDeps 读取仓库中的依赖锁并管理共享依赖环境；ForgeRecipes 提供第三方构建配方。跨平台构建脚本通过读租约保护选定的依赖版本。依赖默认在首次解析时使用最新的稳定版本，之后保留该选择直至显式更新。有关显式版本、锁更新、离线构建和 `ARIA_PIN_<NAME>_SOURCE_DIR` 归档覆盖，请参见 [依赖版本](dependencies.md)。

<a id="use-aria-in-an-application"></a>

## 在应用中使用 Aria

将构建安装到您选择的前缀目录下，例如从 Aria 仓库根目录：

```bash
cmake --install build/flavors/release --prefix "$PWD/aria-install"
```

在单独的应用程序目录中，将以下示例保存为 `main.cpp`，并创建此 `CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.21)
project(greeting LANGUAGES CXX)
find_package(aria 3.0 CONFIG REQUIRED COMPONENTS core)
add_executable(greeting main.cpp)
target_link_libraries(greeting PRIVATE aria::core)
```

使用该安装的绝对路径配置应用程序：

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/absolute/path/to/Aria/aria-install
cmake --build build
```

导入的目标会自动提供 C++23 的最低要求。`aria/aria.hpp` 头文件包含核心 API；异步和平台适配器各自拥有自己的头文件和 CMake 目标。

请求使用的组件：`COMPONENTS core` 即使安装的 SDK 中存在 Qt 或 HTTP 适配器，也不需要 Qt 或 HTTP 依赖。在链接这些适配器目标之前，请将 `qt6` 或 `http` 添加到组件列表中。

使用 Aria 3.5 或更高版本，`find_package` 之后这两行标识了 SDK：

```cmake
message(STATUS "Aria ${aria_VERSION} from ${aria_DIR}")
message(STATUS "Installed components: ${aria_INSTALLED_COMPONENTS}")
```

库存清单列出的是未加载的封装组件。一个组件可以被安装但因自身依赖缺失而无法使用。请使用 `OPTIONAL_COMPONENTS` 请求它，并测试 `aria_qt6_FOUND` 或 `aria_http_FOUND`。如果版本或路径不符合预期，请使用 `-Daria_DIR=<prefix>/lib/cmake/aria` 配置一个新的构建目录，并使用匹配的标签示例。如果某个组件缺失，请重新构建并安装 SDK 并启用其构建选项；添加包含目录不会安装缺失的库。

使用带有 sanitizers 的 SDK 时，其运行时链接选项也会通过这些目标进行传播。在使用该 SDK 时，请使用兼容的编译器和 sanitizer 运行时。此功能不会对应用程序源代码进行插桩：请在应用程序的构建中启用相应的 sanitizers，以检查该代码。

## 第一个响应式属性

```cpp
#include "aria/aria.hpp"
#include <functional>
#include <iostream>
#include <string>
using namespace aria;

int main() {
    Property<std::string> name{"World"};

    auto sub = name.bind([](const std::string& v) {
        std::cout << "Hello, " << v << "!\n";
    });
    // → "Hello, World!"

    name = "Alice";  // → "Hello, Alice!"
    name = "Bob";    // → "Hello, Bob!"
}
```

`bind()` 会在当前值和每次变化时调用一次回调。返回的 `Subscription` 是 RAII 风格的 —— 让它超出作用域即可断开连接。

接下来的四个代码片段各自替换此程序中 `main()` 的函数体；保持其包含头文件和 `using namespace aria;` 声明。

## 派生属性 Computed

```cpp
Property<int> a{3}, b{4};

// No explicit dependency list needed — the engine auto-tracks every
// Property read inside the lambda on first evaluation.
Computed<int> sum([&]{ return a.get() + b.get(); });

std::cout << sum.get() << "\n";  // 7
a = 10;
std::cout << sum.get() << "\n";  // 14
```

## 命令与执行条件

```cpp
Property<bool> logged_in{false};

Command<> logout(
    []{ std::cout << "Signed out\n"; },
    [&]{ return logged_in.get(); }       // can_execute predicate
);

logout.execute();   // no-op (not logged in)
logged_in = true;
logout.execute();   // runs
```

一个按钮可以通过 `BindingEngine::bind_command()` 绑定到命令——按钮的 `enabled` 状态会自动跟踪 `can_execute`。

## ObservableList

```cpp
struct Todo {
    Property<bool> done{false};
    [[nodiscard]] Subscription on_changed(std::function<void(const Todo&)> fn) {
        return done.on_changed([this, fn](bool) { fn(*this); });
    }
};

ObservableList<Todo> list;
auto sub = list.observe([](const ListChange<Todo>& c) {
    if (c.kind == ListChangeKind::Insert) std::cout << "Inserted\n";
    if (c.kind == ListChangeKind::ItemChanged) std::cout << "Item changed\n";
    if (c.kind == ListChangeKind::Remove) std::cout << "Removed\n";
});

auto t = list.emplace_back();   // → Insert
t->done = true;                  // → ItemChanged
list.remove_at(0);               // → Remove
```

如果 `T` 提供一个返回 `Subscription` 的 `on_changed` 成员函数，则 `ItemChanged` 通知是自动的。

## 数据校验

```cpp
Property<std::string> email{""};
Validator<std::string> v(email);
v.must([](auto& s){ return !s.empty(); }, "Email is required")
 .must([](auto& s){ return s.find('@') != std::string::npos; }, "Email must contain @");

const auto& state = v.state().get();
if (!state.valid) {
    for (const auto& error : state.errors) {
        std::cerr << error.message << "\n";
    }
}
```

## 用协程执行异步任务

对于这个完整的控制台程序，请将 CMake 组件更改为 `async` 并链接 `aria::async`。一个 future 将结果带回控制台线程，而 `CoroutineScope` 拥有正在运行的任务。

```cpp
#include "aria/async/task.hpp"
#include "aria/async/executor.hpp"
#include "aria/async/scope.hpp"
#include <exception>
#include <future>
#include <iostream>
#include <utility>
#include <vector>
using namespace aria::async;

Task<int> compute_total(IExecutor& worker, std::vector<int> xs) {
    co_await schedule_on(worker);
    int sum = 0;
    for (auto x : xs) sum += x;
    co_return sum;
}

Task<void> complete_total(IExecutor& worker, std::vector<int> xs,
                          std::promise<int> completion) {
    try {
        const int total = co_await compute_total(worker, std::move(xs));
        completion.set_value(total);
    } catch (...) {
        completion.set_exception(std::current_exception());
    }
}

int main() {
    ThreadPoolExecutor pool{2};  // outlives the scope and its tasks
    CoroutineScope scope;
    std::promise<int> completion;
    auto result = completion.get_future();
    scope.launch_simple(complete_total(pool, {1, 2, 3, 4}, std::move(completion)));

    int status = 0;
    try {
        std::cout << result.get() << "\n";  // waits for the result: 10
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        status = 1;
    }
    if (!scope.cancel_and_join()) return 1;
    return status;
}
```

Promise 和输入向量由协程参数拥有；工作线程引用在任务完成前保持有效。`blocking_get()` 仅支持在单次同步 resume 中完成的任务，因此无法等待此线程池操作。

在GUI应用中，保持UI事件循环运行，并将视图模型的写操作调度回其所属线程。不要阻塞该线程等待需要相同事件循环的工作。参见[async指南](guide/async.md)和[Qt指南](guide/adapters/qt6.md)了解执行器和调度器的集成方法。

## 把功能模块接入原生界面

启用构建 Aria 时的 Qt 适配器（`-DARIA_BUILD_QT6=ON`），然后重新构建并重新安装它。CMake 必须能够找到您的 Qt 6 Core 和 Widgets 安装。对于应用程序，请在 CMake 文件中使用 `find_package(aria 2.0 CONFIG REQUIRED COMPONENTS qt6)` 并链接 `aria::qt6`。

这个完整的 Qt Widgets 程序将一个文本字段、一个派生标签和一个重置按钮进行绑定：

```cpp
#include "aria/aria.hpp"
#include "aria/binding/binding_engine.hpp"
#include "aria/binding/feature.hpp"
#include "aria/adapters/qt6/qt_adapter.hpp"
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>
#include <memory>
#include <string>
using namespace aria;

class GreetingFeature final : public binding::Feature {
public:
    Property<std::string> name{"World"};
    Computed<std::string> greeting{
        [this]{ return "Hello, " + name.get() + "!"; }
    };
    Command<> reset{[this]{ name = "World"; }};
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    GreetingFeature vm;
    QWidget window;
    auto* layout = new QVBoxLayout(&window);
    auto* name_edit = new QLineEdit(&window);
    auto* greeting_label = new QLabel(&window);
    auto* reset_button = new QPushButton("Reset", &window);
    layout->addWidget(name_edit);
    layout->addWidget(greeting_label);
    layout->addWidget(reset_button);

    auto adapter = std::make_shared<adapters::qt6::QtAdapter>();
    binding::BindingEngine engine(adapter);
    engine.bind_text(vm.name, adapter->view_for(name_edit));
    engine.bind_text_oneway(vm.greeting, adapter->view_for(greeting_label));
    engine.bind_command(vm.reset, adapter->view_for(reset_button));

    window.show();
    return app.exec();
}
```

`BindingEngine` 绑定一个 `IView&`。`QtAdapter::view_for()` 提供并拥有每个原生控件的包装器；返回的引用在该控件或适配器被销毁前保持有效。Qt 拥有子控件，上述声明顺序在销毁引擎前销毁适配器、控件和视图模型。

此示例在 Qt UI 线程上执行所有更新。其他实现的适配器可以重用视图模型，并使用其自身的原生视图绑定。SwiftUI 集成仍为路线图中的条件工作，在 [维护策略](ROADMAP.md) 中。

## 下一步

- 请参阅 [`docs/architecture.md`](architecture.md) 了解分层设计的原理。
- 请参阅 [Qt 指南](guide/adapters/qt6.md) 以获取更多 widget 绑定和 UI 分发信息。
- 浏览 `tests/acceptance/` 获取可执行框架契约，以及这些指南中聚焦的片段以了解单个概念。
- 当启用 `ARIA_BUILD_BENCHMARK=ON` 时，运行一个基准测试，例如 `./build/flavors/release/bin/aria_bench_command`（多配置生成器会添加一个配置目录，如 `bin/Release/`）。
