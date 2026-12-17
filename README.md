<h1 align="center"><img src="docs/marketing/images/aria-banner.zh.svg" width="100%" alt="Aria · 同一套 C++23 内核，连接命令行、桌面、移动端与 Web"></h1>

<p align="center"><strong>让每个人都有能力创造属于自己的软件。</strong><br>我们的目标：打造全球最强的工业级 C++23 跨平台应用开发体系。</p>

[English](README.en.md)　·　[快速开始](docs/getting-started.md)　·　[运行示例](#从哪里开始)　·　[API](https://dqsjqian.github.io/Aria/)　·　[CI](https://github.com/dqsjqian/Aria/actions/workflows/ci.yml)　·　[MIT](LICENSE)

**[3.5 系列进入维护期](docs/ROADMAP.md)**：优先保证兼容性、可靠性和安全更新。

## 业务是内核，交互是入口

写一个命令行工具，不必先造一个窗口。再做桌面版、手机版，也不用重写规则。

- **输入意图**：终端参数、AI 工具调用和按钮点击可以触发同一个动作。
- **内核决策**：状态、校验、异步流程和失败恢复由共享 C++ 代码决定。
- **输出结果**：终端打印，脚本读取，原生界面呈现。没有界面，也能独立运行和测试。

## 从哪里开始

**想借助 AI 创作？** 可以把这句话交给编程助手：

> 从 [AriaTutorial](https://github.com/dqsjqian/AriaTutorial) 选一个最小示例。先问清我要解决的问题，再做一个能在本地运行的版本。保留源码和测试。第二次改需求时，先展示改动，确认旧数据仍能打开。

**自己写代码？** 试试用 `aria::core` 做一个购票小程序。每张票 21 元，购物车里已有一张。加票命令只修改数量，总价会自动更新，不需要界面或事件循环。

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

第一次加票，订阅回调打印 `42 CNY`。`subscription.release()` 取消的是通知，不是计算。第二次加票后，回调不再打印，结账时仍能通过 `total.get()` 读到 63 元。

将程序保存为 `main.cpp`。已安装 SDK 的项目只需声明所用组件：

```cmake
find_package(aria CONFIG REQUIRED COMPONENTS core)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE aria::core)
```

从源码构建并验证框架：准备 C++23 工具链和 Python 3.14+，在仓库根目录执行：

```sh
python scripts/build.py --test --dry-run
python scripts/build.py --test
```

首次构建可能下载固定版本的工具和依赖。[离线构建](docs/dependencies.md) · [更新与回退](docs/dependency-updates.zh.md) · [平台工具链](scripts/README.md)

## 只接入需要的部分

| 需要 | 入口 |
|---|---|
| 状态、派生值、动作、集合 | [响应式核心](docs/guide/reactive-core.md) |
| 激活、子功能、任务取消 | [Feature 生命周期](docs/guide/feature.md) · [异步](docs/guide/async.md) |
| 模块装配与多语言 | [可选组件](docs/guide/application-composition.md) |
| 桌面、移动端、浏览器 | [Qt](docs/guide/adapters/qt6.md) · [AppKit](docs/guide/adapters/appkit.md) · [UIKit](docs/guide/adapters/uikit.md) · [JNI](docs/guide/adapters/jni.md) · [HTTP](docs/guide/adapters/http.md) |

桌面支持 Windows、macOS、Linux。iOS 和 Android 保留各自的原生交互。Web 适配器通过 [Mira](https://github.com/dqsjqian/Mira) 提供 HTTP/SSE，C++ 运行在服务进程，不在浏览器内。

## 看真实应用

[AriaTools](https://github.com/dqsjqian/AriaTools) · [AriaAgent](https://github.com/dqsjqian/AriaAgent) · [AriaRead](https://github.com/dqsjqian/AriaRead)

![三个基于 Aria 的开源应用](docs/marketing/images/aria-eco.svg)

[文档索引](docs/index.md) · [架构](docs/architecture.md) · [性能实测](docs/reference/performance.md) · [维护策略](docs/ROADMAP.md) · [版本记录](CHANGELOG.md) · [参与贡献](CONTRIBUTING.md) · [第三方许可](THIRD_PARTY_NOTICES.md)
