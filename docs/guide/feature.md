# 功能模块的生命周期

从一个普通的 C++ 类开始，如果只需要状态和命令，请使用 `aria::core`。当宿主需要启动、暂停或分组行为时，请使用 `aria::binding::Feature`。链接 `aria::binding`；无需控件或适配器。

`Feature`、`FeatureScope` 和 `FeatureProvider` 保留了 `ViewModel`、`ViewModelScope` 和 `ViewModelProvider` 在 3.x 版本中的类型身份。原有头文件仍可使用。有关旧版 SDK 的迁移信息，请参阅 [迁移指南](../migration-guide.md)。

## 激活和暂停子功能

通过 `track()` 注册的订阅将持续到销毁为止。取消激活不会释放它。在此示例中，第一个和第三个更新会被计数，但第二个更新是在子节点处于非活动状态时到达的。

```cpp
#include <aria/binding/feature.hpp>
#include <cassert>
#include <memory>

class Counter : public aria::binding::Feature {
public:
    aria::Property<int> input{0};
    int accepted = 0;

    Counter() {
        track(input.on_changed([this](int) {
            if (is_active().get()) ++accepted;
        }));
    }
};

int main() {
    aria::binding::Feature parent;
    auto child = std::make_shared<Counter>();
    parent.add_child(child);
    assert(!child->is_active().get());
    parent.activate();
    child->input.set(1);
    parent.deactivate();
    child->input.set(2);
    parent.activate();
    child->input.set(3);
    assert(child->accepted == 2);
}
```

在图所属线程上调用 `activate()` 和 `deactivate()`。观察 `is_active()` 而非自行设置：直接写入属性会绕过钩子和子节点转换。

| 切换操作 | 顺序 |
| --- | --- |
| 激活 | 调用 `on_activate()`，处理子节点，然后设置活动标志。 |
| 停用 | 先停用子节点，再调用 `on_deactivate()`，最后清除激活标志。 |
| 重复相同的转换 | 无操作。 |
| 钩子抛出异常 | 逆序回滚已完成的状态转换，然后重新抛出异常。失败的钩子必须自行清理已经产生的副作用。 |

状态转换是批量进行的。父节点保留其子节点。一个子节点可以由多个父节点共同持有，但 `add_child()` 拒绝空值、自引用和循环。对于向导，应将共享的草稿传递给各个步骤，而不是将字段复制到每个屏幕上。有关路由和缓存，请参阅 [应用装配](application-composition.md)。

## 选择资源清理时机

- **在激活期间：** 在 `on_activate()` 中开始工作，并在 `on_deactivate()` 中停止。如果销毁可能在未失活时发生，还应由持有资源的成员负责释放。析构不会自动调用 `deactivate()`。
- **直到销毁：** 使用 `track()` 来管理订阅。如果回调借用派生成员，请在这些成员消失前释放它。当需要先断开连接时，使用在这些成员声明之后的成员订阅。
- **基类销毁钩子：** `add_destroy_hook()` 按逆序执行钩子。派生成员已经不存在。通过值捕获独立拥有的资源，而非 `this`。钩子异常传递至回调失败接收器（L-34）。

## 用 FeatureScope 管理异步任务

声明作用域应在任务使用的状态之后。示例使用内联执行器来展示没有平台事件循环时的生命周期边界。

```cpp
#include <aria/binding/feature_scope.hpp>
#include <aria/async/executor.hpp>
#include <cassert>
#include <memory>

int main() {
    using namespace aria::async;
    InlineExecutor owner;
    aria::binding::FeatureScope work;
    auto updates = std::make_shared<int>(0);
    {
        aria::binding::Feature feature;
        work.attach(feature);
        work.launch([updates, &owner](CancellationToken token) -> Task<void> {
            co_await schedule_on(owner, token);
            token.throw_if_cancelled();
            ++*updates;
        });
        assert(*updates == 1 && !work.is_cancelled());
    }
    assert(work.is_cancelled());
}
```

成员作用域在其自身析构函数中取消并等待。`attach()` 也适用于如上所述的外部作用域。如果自定义析构函数提前释放资源，请在释放之前调用 `cancel_and_join()`。默认等待时间为五秒；超时报告资源泄漏，而非工作已停止的证明。在工作退出前保持借用资源的存活（L-35）。作用域拥有通过其启动的任务，而非类中的每个 `AsyncCommand`。

[命令与取消](async.md) · [视图绑定](binding.md) · [生命周期与线程](../reference/lifecycle.md)
