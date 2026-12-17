# Aria 3.5 维护策略

**让每个人都有能力创造属于自己的软件。业务是内核，交互是入口。**

自 2026 年 12 月 16 日起，Aria 3.5 进入维护期。公开架构已稳定，不再安排新功能。具体变化见[版本记录](../CHANGELOG.md)，兼容性说明见[迁移指南](migration-guide.md)。

## 支持范围

- 命令行和批处理程序可以单独使用 `aria::core`，无需窗口、适配器、AI 运行时、网络栈或事件循环。不同宿主共享业务规则，不共享控件树。
- `Feature`、`FeatureScope`、`FeatureProvider` 均可按需选用。原有 3.x 类型名和头文件仍然有效，二进制 ABI 保持为 2。暂停功能不会丢弃与对象同寿命的订阅。
- 原生界面由适配器接入，Web 宿主通过 [Mira](https://github.com/dqsjqian/Mira) 提供 HTTP/SSE 服务。客户端网络、持久化和部署由应用负责。完整示例放在 [AriaTutorial](https://github.com/dqsjqian/AriaTutorial)，集成验证使用 [AriaTools](https://github.com/dqsjqian/AriaTools)。

## 维护与发布条件

接受正确性、安全性、兼容性、打包、文档方面的修复，以及有测量依据的性能改进。先复现问题，再补回归测试。遵守[生命周期](reference/lifecycle.md)、[错误](reference/error-model.md)、[集合](reference/list-diff-contract.md)和[诊断](reference/diagnostics.md)契约，确保旧数据可读、已有 API 身份不变。破坏性变更必须单独评估并决定是否升级主版本，不能混入维护补丁。

在源码树外验证已安装的 SDK，运行无界面命令，检查可选组件及受影响的适配器。覆盖全新构建与增量构建、依赖离线复用、跨库 ABI、运行时检测、文档和下游回归。宿主机、模拟器和真机的结果分别报告。性能结论以[同条件实测](reference/performance.md)为准。

## 已确定的设计取舍

本系列不另建一套 SwiftUI 框架、全局运行时或生命周期层次，不引入按出现次数区分身份的机制，不扩大 ABI 范围，也不默认追踪每次写入。继续使用稳定行句柄和代表项选择（PD-3）。要重新讨论这些设计，需要给出当前方案可复现的问题和兼容性分析。用户研究和开发效率估算既不是发布承诺，也不是维护修复的前置条件。
