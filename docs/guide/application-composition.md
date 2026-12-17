# 本地化与应用装配

两个可选模块在不引入UI、网络或JSON依赖项的情况下扩展Aria功能：

| 构建选项 | 已安装的目标 | 公共头文件 |
| --- | --- | --- |
| `ARIA_BUILD_I18N=ON` | `aria::i18n` | `<aria/i18n/i18n.hpp>` |
| `ARIA_BUILD_APP=ON` | `aria::app` | `<aria/app/app.hpp>` |

它们是独立的。`aria::aria` 聚合体仅继续包含基础图层。在构建 SDK 时启用选项，然后在应用程序中请求所需的组件：

```cmake
find_package(aria CONFIG REQUIRED COMPONENTS i18n app)
target_link_libraries(my_app PRIVATE aria::i18n aria::app)
```

## 语言环境的归属

对于实时语言或主题切换，保持选择在应用程序上下文中，并从其派生可见值。使用 `aria::batch` 将依赖变更分组，以便观察者从不渲染部分更新的组合。在宿主中保留原生字体和颜色；共享稳定键，而非控件。

为应用程序或窗口创建一个 `LocaleContext`，并将其共享指针传递给 Features。没有进程全局的翻译后端。

```cpp
auto catalog = std::make_shared<aria::i18n::XmlCatalog>(resource_directory, "zh-CN");
auto locale = std::make_shared<aria::i18n::LocaleContext>(catalog,
    aria::i18n::LocaleOptions{
        .language = "en", .default_language = "zh-CN", .common_domain = "common"});
aria::Property<std::string> title;
aria::i18n::TextBindings texts{locale, "notes"};
texts.text(title, "title");
locale->set_language("zh-CN");
```

`TextBindings` 持有订阅。销毁它或调用 `clear()` 即可解除订阅。它可以与现有的 `binding::Feature` 组合，不必派生子类或修改 Feature 的 ABI。`localize(fn)` 会跟踪回调读取的响应式值，包括语言、词典修订号和格式化参数。回调捕获的对象必须在绑定期间保持有效。`text()` 绑定还会在写入前检查目标属性的节点是否仍存活。

默认的 `DomainFirst` 查找顺序保留了 AriaTools 资源策略：请求域/当前语言，请求域/默认语言，公共域/当前语言，公共域/默认语言。`LanguageFirst` 会在回退到默认语言前检查公共域的当前语言。空字符串被视为存在的翻译。`lookup_exact()` 不进行回退；`find()` 返回 `expected<optional<string>, CatalogError>`，而 `tr()` 在键缺失时返回 `[domain/key]` 标记或在损坏资源时抛出异常。空域会跳过域特定的候选项并使用配置的公共域；若未配置公共域则视为未找到。

`XmlCatalog` 读取 `root/domain/strings.xml` 和 `root/domain/strings_<locale>.xml`。其文档说明的 XML 子集支持 UTF-8、实体（包括补充 Unicode 码位）、注释和 CDATA。重复的键、格式错误的 XML、DTD、嵌套标记和不支持的属性将作为错误报告。它不是 Android 资源编译器或通用 XML 解析器。复数形式、ICU 格式化、操作系统区域检测和打包资源提取仍由应用/后端负责。

资源按需加载。`reload()` 会在替换缓存数据之前验证该目录之前请求的所有表；失败时保留缓存和上下文版本。尚未请求的域保持按需加载。可用语言是资源文件名的集合，而非完整性的保证。自定义资源格式通过实现 `Catalog` 来遵循相同的精确查找契约。

在反应图的所属线程上使用 locale 上下文及其响应式绑定。`XmlCatalog` 同步其自身的缓存，这使得从 worker 线程读取 `LocaleContext` 不安全。在分发工作前捕获语言字符串，或在翻译 UI 状态前返回到 UI 执行器。

## 模块与功能实例的所有权

`ModuleRegistry<T>` 存储应用程序定义的模块对象，其包含一个 `ModuleDescriptor { id, order }`。`ordered()` 在优先级相等时保持稳定；重复的 ID 和空模块对象将被拒绝。模块不需要拥有页面或继承框架接口。应用程序保留业务元数据，如菜单标签、权限和平台视图构建器。

`FeatureProvider<Context>` 通过引用获取应用程序的上下文：

```cpp
aria::app::FeatureProvider<AppContext> views{context};
aria::SubscriptionBag registrations;
registrations += views.add("notes", [](AppContext& ctx) {
    return std::make_shared<NotesVm>(ctx.locale);
});
auto primary = views.get("notes");       // lazy, cached instance
auto page = views.create("notes");       // fresh instance
auto typed = views.get_as<NotesVm>("notes"); // checked dynamic cast
```

上下文必须比提供者活得更久。空工厂结果不会被缓存；异常也允许之后重试。未知ID返回null。相同ID的递归构造会抛出`logic_error`。移除注册会使其缓存实例失效；其他无关注册会保留其他缓存实例。现有的外部共享指针继续拥有其VM。在提供者销毁期间，`get()`和`create()`返回null，`add()`拒绝新的工厂。缓存的VM析构函数可以安全地查询正在关闭的提供者，而无需重建其缓存。

`ModuleLifecycle::start(steps)` 暂存各步骤返回的清理句柄。某一步抛出异常时，按逆序释放之前完成的步骤，之后可再次启动。步骤在返回句柄前必须自行用 RAII 保护尚未完成的工作。`stop()` 和析构都会按逆序释放成功完成的步骤。它不会撤销任意外部副作用，也不负责加载动态库插件。

## 扩展项、挂载槽与强类型导航目标

`ExtensionRegistry<Key, Value>` 提供每个键一个启用的贡献、重复检测、启用/禁用、快照和变更订阅。`add()` 返回一个 `aria::Subscription`；**保留句柄**，直到贡献应被注册。显式移除后重新使用相同键是安全的：释放旧句柄不会移除替换项。`snapshot()` 保留注册顺序。回调失败通过 Aria 现有的回调失败报告通道进行报告。

`MountRegistry<Context>` 基于此机制。`provide(slot, provider_id, factory)` 注册一个 VM 工厂；`resolve(slot)` 返回其 provider ID 和 VM。`resolve<Interface>(slot, payload)` 要求动态转换成功且 `Interface::on_mount(payload)` 返回 true。payload 类型不限制，不引入 JSON 依赖。缺失/禁用的 slot、空工厂结果、错误接口和被拒绝的 payload 不会触发挂载。工厂异常会传播至调用者。

解析时会先快照选定的注册信息，然后再调用用户代码。工厂可能会移除或替换自己；当前解析仍使用该快照，后续解析将看到新的状态。变更通知允许宿主在另一个模块切换或移除贡献时进行刷新。

`TypedRouteRegistry<Context>` 类似地通过接口类型解析工厂，并调用 `Interface::on_navigate(payload)`。应用程序随后将解析得到的 VM 通过现有的 `binding::Navigator` 推送出去，可选地包装业务或平台展示元数据。模块 ID、槽位名称、窗口展示和具体视图构造仍在此模块之外。

所有注册表、注册句柄和生命周期操作均属于一个应用程序线程。它们不提供线程安全的动态插件卸载功能。

## 导航与生命周期

CLI 可直接调用相同功能。对于基于栈的宿主，包含 `aria/binding/navigation.hpp` 并在其所属线程上保留一个 `Navigator`。

```cpp
aria::binding::Navigator stack;
auto child = std::make_shared<aria::binding::Feature>();
stack.push(child);
auto selected = stack.current.get();
stack.pop();
```

推送会替换当前的展示，而非存储的域状态。使用 `Presentation::Modal` 实现独立的关闭，使用 `pop_to_root()` 返回到根节点。调用者可以请求 `push_for_result<R>`；`dismiss_with` 提供结果，普通弹出则无值。绝不要阻塞事件循环等待结果。弹出的条目会独立于缓存特性所拥有的工作取消其 **entry** 令牌。`register_route` 和 `route` 将路径映射到工厂；在宿主边界保持解析、展示和授权。参见 [声明](../../modules/binding/include/aria/binding/navigation.hpp) 获取参数、重载和所有权信息。

## 迁移已有应用

1. 在应用程序服务组件中引入显式的共享区域设置上下文。保持资源路径、默认语言和回退顺序稳定。
2. 替换复制的 XML/翻译引擎为 `XmlCatalog` 和 `LocaleContext`。将 VM 特定的语言订阅替换为组合的 `TextBindings`。
3. 替换本地注册表/缓存容器为应用程序模块。保持应用拥有 JSON 负载或页面展示的薄桥。
4. 在模块/应用作用域中保留注册句柄，启动时使用回滚保护，并在服务销毁前销毁贡献。
5. 验证真实资源包和已安装 SDK 的使用情况，然后测试语言环境隔离、虚拟机销毁、启动失败/重试以及插槽移除。

消费者需要一个实际使用这些选项构建的 SDK。指向较旧 Aria 发布版的锁文件不会自动获取新组件。在开发期间，请使用显式的本地 SDK 前缀或源覆盖，并配合兼容的 ForgeRecipes 工具；仅在对应的框架和配方发布版存在时才更新发布锁。
