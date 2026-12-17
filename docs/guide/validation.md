# 数据校验

使用 `Validator<T>` 在一个 `Property<T>` 上用于单个字段。当多个字段决定某个操作是否被允许时，添加 `FormValidator`。在提交之前，无论调用者是 CLI 还是 widget，都要检查 **两者** 的有效性及待处理工作。

## 单字段校验

链接 `aria::core`。保持订阅：`bind()` 会发送初始值，但丢弃其句柄将停止后续通知。

```cpp
#include <aria/validator.hpp>
#include <cassert>
#include <string>

int main() {
    aria::Property<std::string> email{""};
    aria::Validator<std::string> check{email, "email"};
    check.must([](const std::string& s) { return !s.empty(); },
               "Email is required", "required");
    std::string message;
    auto watch = check.state().bind([&](const aria::ValidationState& s) {
        message = s.first_error_message().value_or("");
    });
    assert(message == "Email is required");
    email.set("reader@example.org");
    const auto state = check.state().get();
    assert(message.empty() && state.valid && state.dirty);
    check.reset_dirty();
    assert(!check.state().get().dirty);
}
```

| 需求 | 用法 |
| --- | --- |
| 拒绝一个值或建议而不阻塞 | `must(predicate, message, id)` 添加一个错误；`should(...)` 添加一个警告。 |
| 请提供需要转换为消息的输入内容。 | `rule(fn, id)` 接受一个返回 `std::optional<std::string>` 的函数；`std::nullopt` 表示传递。`rules({...})` 安装一组规则。 |
| 在适当的时候显示反馈。 | 调用 `touch()` 来标记交互，调用 `reset_touched()` 来清除标记。`reset_dirty()` 使当前值成为基准值。 |
| 找到特定的失败原因。 | 检查状态上的 `errors`、`warnings`、`first_error()`、`errors_for(path)` 或 `has_error_with_rule(id)`。 |
| 支持旧版消费者 | `result().get()` 返回一个 `ValidationResult`，包含 `valid`、`errors` 和 `error_messages()`，不包含 pending、touched 或 dirty 标志。 |

## 跨字段校验

链接 `aria::binding`。跟踪规则读取的每个字段。在这些字段之后声明表单，使得其存储的谓词的生命周期永远不会长于它借用的值。

```cpp
#include <aria/binding/form.hpp>
#include <aria/computed.hpp>
#include <cassert>

int main() {
    aria::binding::FormField<int> start{"start", 3}, end{"end", 2};
    aria::binding::FormValidator form;
    form.track(start);
    form.track(end);
    form.rule([&] { return start.value.get() <= end.value.get(); },
              "End precedes start", "ordered");
    aria::Computed<bool> can_submit{[&] {
        return form.is_valid.get() && !form.is_pending.get();
    }};
    assert(!can_submit.get());
    end.value.set(4);
    assert(can_submit.get());
    end.validator.begin_pending();
    assert(!can_submit.get());
    end.validator.end_pending();
    assert(can_submit.get());
}
```

## 异步校验

远程校验使用 `aria/async/async_validator.hpp` 中的 `AsyncValidator<T>`，并链接 `aria::async`。工厂先接收待校验的值，**再**接收取消令牌。示例使用内联执行器和本地规则，便于复现结果。

```cpp
#include <aria/async/async_validator.hpp>
#include <cassert>
#include <string>

int main() {
    using namespace aria::async;
    InlineExecutor owner, worker;
    aria::Property<std::string> name{"reserved"};
    aria::Validator<std::string> check{name, "username"};
    AsyncValidator<std::string> availability{owner, worker,
        [](std::string value, CancellationToken token) -> Task<AsyncRuleResult> {
            token.throw_if_cancelled();
            if (value == "reserved")
                co_return AsyncRuleResult::failed({"username", "taken"}, "Name taken");
            co_return AsyncRuleResult::passed();
        }};
    auto connection = availability.attach_to(check, name);
    assert(check.state().get().has_error_with_rule("taken"));
    name.set("available");
    assert(check.state().get().valid && !check.state().get().pending);
}
```

`attach_to` 会立即检查当前值。新输入会取消之前的运行并丢弃过时结果（V-1）。待处理状态持续到结算（V-2）。取消操作不会添加错误（V-3）；失败会携带一个字段和规则键（V-4）。重复的相同值不会启动另一次运行（V-5）。释放连接或销毁驱动会取消其当前工作（V-6）。

在依赖图线程上进行附加和分离。执行器必须存活于已排队的工作之后。仅在应用程序拥有检查权时（包括拒绝过期结果），才手动使用 `begin_pending()` 和 `end_pending()`。当 `AsyncValidator` 拥有检查时，不要手动驱动相同的检查。

[响应式状态](reactive-core.md) · [异步执行](async.md) · [错误模型](../reference/error-model.md)
