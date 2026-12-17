# 迁移到 Aria

先用[版本记录](../CHANGELOG.md)确认起始版本和目标版本。历史示例与目标版本不一致时，以目标版本的依赖锁和[构建说明](dependencies.md)为准。

## 已使用 3.x 的应用

如果当前版本提供 `aria/binding/feature.hpp`、`aria/binding/feature_scope.hpp` 和 `aria/app/feature_provider.hpp`，新代码可以直接引用。`Feature`、`FeatureScope`、`FeatureProvider` 与原有类型分别是同一类型。旧头文件和 `ViewModel`、`ViewModelScope`、`ViewModelProvider` 仍可使用，不必批量改名。只用 `aria::core` 实现普通业务功能，不需要基类或界面。

<a id="from-2x-to-3x"></a>

## 从 2.x 升级到 3.x

- 用 C++23 重新编译所有模块和使用方，移除指定较低语言标准的配置。逐项确认目标编译器和标准库支持所需特性。
- 用 `dependencies.json` 中已校验的依赖替代仓内副本和子模块。需要固定版本时显式声明；仅对可信代码使用[本地源码覆盖](dependencies.md)。持续集成和离线构建需要相应的归档或已准备好的 SDK。
- HTTP 层已改用 Mira。应用动作改用 `register_command()`，自定义 HTTP 路由放在独立宿主中，不再使用 `native_server()`。两者并非透明的 URL 映射。静态 HTTP SDK 必须搭配构建时完全相同的 Mira 版本。共享版 HTTP 内置 Mira，但仍有 TLS 依赖。
- REST/SSE 继续使用协议 2。绑定地址用数字形式，IPv4 回环也可用 `localhost`。静态挂载支持 `index.html` 和内容类型，不提供范围请求或目录列表。不要放宽对端验证；设置 `tls_ca_file` 就要求客户端进行身份认证。
- HTTP 工作线程数为 0 时自动选择，手动指定时至少为 2。流式连接另受 `max_sse_clients` 限制（0 使用默认值）。`SmartMarshal` 和 `AlwaysPost` 会将输入分发到依赖图所属线程，因此 POST 成功返回时，状态可能还没有更新。可编译的示例和限制见 [HTTP 指南](guide/adapters/http.md)。

<a id="from-12x-to-2x"></a>

## 从 1.2.x 升级到 2.x

- 同时重编应用、插件和适配器。不要在同一依赖图内混用 ABI 1 和 2。导出目标链接 `aria::abi`，共享构建还要部署对应的库。编译器、标准库和构建选项必须匹配。各自静态链接的副本不共享依赖图状态。2.x 最低要求为 C++20，3.x 要求 C++23。
- `ListChange<T>::item` 是持有所有权的 `shared_ptr<T>`。把变更放入队列时，保留它以及 Reset 事件的非空 `snapshot`。接收方应按顺序将事件应用到自己的镜像，不要重新读取生产方的最终状态。稳定排序可能对相等的键发出 Move。同一句柄出现多次时，每次出现都单独接收事件。见[列表契约](reference/list-diff-contract.md)。
- 将 `Subscription::detach()` 换成 `release()`。尚未开始的回调会跳过，已在运行的回调可以执行完。订阅容器按逆序释放资源。保留 `main_dispatcher()` 返回的 `shared_ptr`；只有所属线程才能驱动 `SimpleDispatcher` 处理事件。转换器和工厂会保留状态，`inplace_function` 的调用目标必须可复制。
- 浏览器 SDK 与宿主同步升级。把 `subscribe("view.enabled", fn)` 改为 `subscribe("view", fn, "enabled")`；读取时用 `getState("view", "enabled")`。每项订阅都有独立的取消句柄。协议 2 对安全整数使用数字，对更大的整数使用十进制字符串。SDK 将后者返回为 BigInt，序列化为 JSON 前需显式转换。切勿发送超出安全整数范围的 JS 数字。

## 从其他工具包迁移

| 原有写法 | 在 Aria 中的对应方式 |
|---|---|
| Qt `NOTIFY`、`BehaviorSubject`、`INotifyPropertyChanged` | `Property<T>` 在新旧值相等时抑制通知。保留 `bind()` 或 `on_changed()` 返回的 `Subscription`。 |
| 组合值、计算属性 | 用 `Computed<T>` 派生状态。`debounce` 和 `throttle` 需要调度器。 |
| Qt 动作或 WPF `ICommand` | `Command<>` 会跟踪判定条件中读取的值；带参数的命令需要显式重新求值。 |
| 列表模型、`ObservableCollection`、集合视图 | 使用 `ObservableList<T>`、`FilteredList`、`SortedList`、`GroupedList`、`Selection` 和 `MultiSelection`。平台强制使用原生模型类型时仍须保留。 |
| 双向转换 | `bind_text_converted` 配合 `try_to_model`；只读数据源使用单向绑定。 |
| 分发器或 `ObserveOn` | 通过 `IDispatcher::post` 或 `schedule_on` 将更新切换到依赖图所属线程。见[线程与资源销毁](reference/lifecycle.md)。 |
