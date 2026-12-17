# HTTP、REST 与 SSE 适配器

HTTP 适配器通过REST和Server-Sent Events将已注册的逻辑视图暴露给浏览器。它实现了与原生UI适配器相同的`IViewAdapter`契约，使用[Mira](https://github.com/dqsjqian/Mira)作为传输层（协程原生C++23网络；构建时自动哈希绑定）。使用`-DARIA_BUILD_HTTP=ON`进行构建；添加`-DARIA_HTTP_ENABLE_TLS=OFF`以生成纯HTTP开发构建。使用`SimpleDispatcher`时，将应用程序链接到`aria::http`和`aria::runtime`。

使用捆绑 OpenSSL 构建的已安装 SDK 必须使用该 SDK 的 OpenSSL 目标。如果应用程序已经导入了另一个 OpenSSL 安装，HTTP 组件将在配置期间被拒绝；`OPTIONAL_COMPONENTS http` 仍可以使核心可用。要使用应用程序的 OpenSSL，应重新构建 Aria 以使用这些目标，而不是混合独立构建的 TLS 依赖项。

## 可编译运行的最小示例

CTest 会编译并运行完整示例 `http_guide_example`。示例启动服务器后立即停止。实际应用应保持服务器运行，并在响应式依赖图所属线程上驱动调度器，或接入宿主已有的 `IDispatcher`。绑定也应在该线程上销毁。

<!-- BEGIN COMPILED HTTP EXAMPLE -->
```cpp
#include "aria/adapters/http/http_adapter.hpp"
#include "aria/binding/binding_engine.hpp"
#include "aria/runtime/dispatcher.hpp"
#include <memory>
#include <string>

int main() {
    aria::adapters::http::HttpAdapterConfig config;
    config.port = 0;
    config.worker_threads = 4;
    auto http = std::make_shared<aria::adapters::http::HttpAdapter>(config);
    auto dispatcher = std::make_shared<aria::runtime::SimpleDispatcher>();
    aria::Property<std::string> query("hello");
    aria::binding::BindingEngine engine(http, dispatcher,
        aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);
    auto& search = http->register_view("search_query", "text");
    engine.bind_text(query, search);
    if (!http->start()) return 1;
    // A real host repeatedly pumps this dispatcher on the graph owner thread.
    dispatcher->pump();
    http->stop();
    return http->actual_port() == 0 ? 0 : 1;
}
```
<!-- END COMPILED HTTP EXAMPLE -->

`start()` 等待监听就绪并在失败或已运行时返回 false。`actual_port()` 报告所选端口并在停止时重置为零。`stop()` 关闭流并中断心跳等待。从宿主生命周期线程调用 start/stop，且不在 HTTP 回调中调用。

支持的视图类型：`text`, `bool`, `int`, `int64`, `uint64`, `float`, `double`, `click`。使用 `bind_command(command, click_view)` 绑定命令。注册已有的 ID 会替换其视图，丢弃旧的订阅和自定义命令，并清除其阴影状态。原有对该视图的引用将失效；绑定通过 `register_view` 返回的替换视图。

## 端点与协议 2

所有端点均使用 `config.api_prefix`，默认为 `/aria`。

| 方法和路径 | 用途 |
| --- | --- |
| `GET /aria/health` | 就绪状态和协议版本 |
| `GET /aria/views` | `{ "views": [{"id":"…", "kind":"…"}] }` |
| `GET /aria/state?view=X` | `{view, kind, value, visible, enabled}` |
| `POST /aria/state` | `{view, field, value}` |
| `POST /aria/click` | `{view}` 用于点击视图 |
| `POST /aria/command` | `{view, command, args}` 用于自定义处理程序 |
| `GET /aria/stream` | SSE流 |

服务器仅在 `static_root` 指向目录时才在 `/` 提供文件服务。没有内置仪表盘或自动 SDK 挂载功能。

SSE 消息包含在 `data:` 行上的 JSON。初始发送为 `hello`，随后发送已注册视图的当前值（除点击视图外）、可见性及启用状态。未设置的值为 null；可见性与启用状态默认为 true。初始快照在该连接后续状态变化之前发送。

```json
{"type":"hello","platform":"http","protocol":2}
{"type":"state","view":"search_query","field":"text","value":"hello"}
{"type":"visibility","view":"search_query","value":true}
{"type":"enabled","view":"search_query","value":true}
```

`int64` 和 `uint64` 超出 JavaScript 安全整数范围 [-9007199254740991, 9007199254740991] 时，保留字段标签，用精确的十进制字符串传输。范围内仍用 JSON 数字。SDK 将超出范围的值返回为 `BigInt`。显示时用 `String(value)`，序列化为 JSON 前要把 BigInt 显式转成十进制字符串。若协议 1 客户端假定所有数字字段都是 Number，就必须与服务器一起升级。

服务器接受范围检查的整数 JSON 标记，对于 64 位字段，接受十进制字符串。SDK 接受安全的 Number、bigint 或十进制字符串用于 `setInt64` / `setUInt64`；它拒绝已经四舍五入的不安全 Number。分数整数、布尔值作为数字、负的无符号值以及超出范围的数字会收到 400。不良的 JSON/模式或与视图不匹配的字段也会收到 400；未知视图/命令收到 404。错误携带 `{ "error": "…" }`。变异端点要求一个单一的 `Content-Type: application/json` 头（媒体类型大小写和参数如 `charset=utf-8` 被接受）。缺少、模糊或其他媒体类型在任何状态更改或回调之前收到 415。这会阻止在 CORS 关闭时的跨域简单表单/文本 POST 请求；它不会替代应用认证。

## 浏览器 SDK

复制 `modules/adapters/http/web-sdk/aria_client.js` 到你的静态根目录并作为 ES 模块导入。无需 npm 依赖。

```html
<script type="module">
import { AriaClient } from './aria_client.js';
const client = new AriaClient(location.origin);
client.onOpen(() => console.log('connected'));
client.onError(error => console.error(error));
client.subscribe('search_query', value => {
    document.getElementById('result').textContent = value ?? '';
});
await client.connect();
await client.setText('search_query', 'hello world');
// On component/application teardown: client.close();
</script>
```

连接错误会使 `isConnected()` 返回 false；EventSource 可自动重连，每个新的 hello 会触发 `onOpen`。关闭时会拒绝待处理的连接。获取帮助函数会拒绝非成功的 HTTP 状态码。状态订阅也可以使用显式的通道：`client.subscribe(viewId, callback, "visibility")` 或 `client.getState(viewId, "enabled")`。视图 ID 永远不会在点号处分割。每个返回的取消订阅函数拥有一个注册项，是幂等的，并且会取消尚未开始的回调。

## 线程与扩展机制

状态和点击订阅在服务器工作线程上运行。它们的通知批次按照更新进入注册表的顺序进行序列化；重入更新会在当前批次之后排队。释放订阅会取消尚未开始的回调，抛出的回调会报告但不会停止兄弟回调。自定义命令处理程序可以在不同的工作线程上并发执行。使用带有调度器的 `BindingEngine` 和 `SmartMarshal` 或 `AlwaysPost` 将绑定的 Property 和 Command 工作路由到图所属线程。成功的 POST 确认了验证和分发；排队的模型工作可能仍处于挂起状态。直接适配器订阅和自定义处理程序必须自行显式地进行图访问的marshal操作。

当接受另一个状态或点击更新前，待处理通知数达到限制将返回 503。一个排队的通知可以在交付前通过移除其视图或销毁适配器来取消。请从宿主生命周期线程调用 `start()` 和 `stop()`；从适配器工作线程的回调中调用它们将引发 `std::logic_error`。从回调中销毁适配器会关闭适配器并允许保留的工作线程状态完成销毁。

注册表映射和影子状态由互斥锁保护；获取函数返回副本。设置函数将SSE数据入队，无需等待套接字写入。返回的视图引用不绑定生命周期：在图所属线程上绑定和使用原生视图时，需序列化注册/替换/移除操作。避免在另一线程解除引用视图时移除它。

`register_command(view_id, name, handler)` 接收一个 JSON 参数字符串并返回一个 JSON 响应字符串。调用时视图必须已存在。

传输层使用 [Mira](https://github.com/dqsjqian/Mira)：一个事件循环线程为每个连接提供协程服务，因此 SSE 流不会占用工作线程。同步路由逻辑和用户回调在适配器的工作线程池中运行。阻塞的自定义命令处理程序会延迟线程池中的其他请求，但不会阻塞网络循环。

## 配置

| 字段 | 默认值 | 含义 |
| --- | --- | --- |
| `host` | `127.0.0.1` | 绑定地址 |
| `port` | `9090` | 0 选择一个可用端口 |
| `api_prefix` | `/aria` | REST/SSE 路径前缀 |
| `static_root` | 空 | 可选的静态文件目录；使用一个客户端无法写入的受信任目录 |
| `StaticFileOptions::max_bytes`（可选的第二个构造函数参数） | 16 MiB | 按文件缓冲限制；较大资源返回 500（服务器端限制，不是请求错误） |
| `worker_threads` | `0` | 固定池；0 检测 CPU 数量，最小 2；显式计数必须 ≥2 |
| `max_sse_clients` | `64` | 最大并发流数，与工作线程无关；0 表示使用默认值 64 |
| `max_pending_sse_bytes` | `4194304` | 正向每个客户端设置的队列字节数限制；当流数据溢出时，流将关闭并可重新连接以获取新的快照。 |
| `max_pending_notifications` | `1024` | 正向限制已排队的状态/点击通知批次；超出部分的更新将返回 503 |
| `heartbeat_sec` | `25` | 正区间，单位为秒 |
| `enable_cors` | `false` | 当启用时添加宽松的 CORS 头部 |
| `tls_cert_file`, `tls_key_file` | 空 | TLS 启用构建的 PEM 对 |
| `tls_ca_file` | 空 | 可选的客户端证书验证CA |
| `tls_min_version` | `1.2` | `1.2` 或 `1.3` |

过多的SSE连接会收到503错误，因为已达到绑定的并发流资源限制。初始快照超过每个客户端队列限制时也会收到503错误。这是连接数限制，而非事件速率限制。长时间运行的自定义REST处理程序仍可能消耗工作线程池。默认地址为本地；外部部署必须自行提供认证/网络边界。

原始 RFC 0001 描述了协议 1。当前行为请使用此编译示例、[绑定指南](../binding.md) 和 [协议头文件](../../../modules/adapters/http/include/aria/adapters/http/wire_protocol.hpp)。原生宿主拥有资源；浏览器通过 REST 和 SSE 交换状态和动作。这不是一个出站客户端或浏览器内的 C++ 运行时。
