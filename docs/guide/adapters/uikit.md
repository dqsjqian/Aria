# UIKit 适配器

将 Aria 与 iOS 原生 UIKit 应用集成。UIKit 适配器提供 `UIKitAdapter`（小部件绑定）和 `UIKitView`（视图包装器）。

**包含：** `#include "aria/adapters/uikit/UIKitAdapter.hpp"`

> **注意：** 此头文件仅适用于 `.mm` 文件 —— 它导入了 `<UIKit/UIKit.h>`。将使用该文件的源文件编译为 Objective-C++。CMake 目标为 INTERFACE，因为 UIKit 仅在 iOS 应用目标中链接；使用该 `.mm` 的应用程序直接编译该文件。

---

## 环境准备

### 初始化

```objc++
#import "aria/adapters/uikit/UIKitAdapter.hpp"

aria::adapters::uikit::UIKitAdapter adapter;
aria::binding::BindingEngine engine(adapter,
    aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);
```

---

## UIKitView — 包裹任意 UIView

```objc++
// Wrap a native UIView*
auto view = std::make_shared<aria::adapters::uikit::UIKitView>(textField);
```

`UIKitView` 通过 ARC (`__strong`) 保留 `UIView*`。在销毁时，`fire_destroy_()` 被调用，此时原生视图仍有效，允许 `BindingEngine` 清理订阅。

### 类型安全的转换

```objc++
auto* tf = view->as<UITextField>();
```

---

## 控件绑定

### 文本输入框（UITextField）

```objc++
aria::Property<std::string> query{""};

// Two-way: user typing → Property, Property → text field
auto tf_view = std::make_shared<aria::adapters::uikit::UIKitView>(searchField);
engine.bind_text(query, *tf_view);
```

内部，`on_text_changed` 使用一个 `AriaUITextTarget`，它绑定到 `UIControlEventEditingChanged`。

### 布尔值（UISwitch）

```objc++
aria::Property<bool> notifications_enabled{true};

auto sw_view = std::make_shared<aria::adapters::uikit::UIKitView>(toggleSwitch);
engine.bind_bool(notifications_enabled, *sw_view);
```

使用 `AriaUIToggleTarget` 绑定到 `UIControlEventValueChanged`。

### 整数（UIStepper）

```objc++
aria::Property<int> quantity{1};

auto stepper_view = std::make_shared<aria::adapters::uikit::UIKitView>(stepper);
engine.bind_int(quantity, *stepper_view);
```

使用 `AriaUIStepperTarget` 绑定到 `UIControlEventValueChanged`。

### 双精度浮点数（UISlider）

```objc++
aria::Property<double> brightness{0.5};

auto slider_view = std::make_shared<aria::adapters::uikit::UIKitView>(brightnessSlider);
engine.bind_double(brightness, *slider_view);
```

使用 `AriaUISliderTarget` 绑定到 `UIControlEventValueChanged`。

### 点击（UIButton）

```objc++
aria::Command<> submit_cmd{[&] { do_submit(); }};

auto btn_view = std::make_shared<aria::adapters::uikit::UIKitView>(submitButton);
engine.bind_command(submit_cmd, *btn_view);
```

使用 `AriaUIClickTarget` 绑定到 `UIControlEventTouchUpInside`。

### 可见 / 启用（任何 UIView）

```objc++
aria::Property<bool> has_results{false};

auto panel_view = std::make_shared<aria::adapters::uikit::UIKitView>(resultsContainer);
engine.bind_visible(has_results, *panel_view);
engine.bind_enabled(can_submit, *btn_view);
```

---

## 支持的控件

| Control | 绑定 | Direction |
| --------- | --------- | ----------- |
| `UITextField` | `bind_text` | 双向沟通/交流 |
| `UILabel` | `bind_text_oneway` | VM→View |
| `UISwitch` | `bind_bool` | 双向沟通/交流 |
| `UIStepper` | `bind_int` | 双向沟通/交流 |
| `UISlider` | `bind_double` | 双向沟通/交流 |
| `UIButton` | `bind_command` | View→VM |
| 任何`UIView` | `bind_visible` / `bind_enabled` | VM→View |

---

## 线程约束

UIKit 的控件必须从主线程访问。适配器假设所有方法都在主线程调用。如果你在后台线程写入 `Property`，请使用 `DispatchPolicy::SmartMarshal` 配合主线程分发器，确保 VM→View 的更新在主线程执行。

---

## 完整示例

```objc++
// ViewController.mm
#import "aria/adapters/uikit/UIKitAdapter.hpp"
#import "aria/binding/binding_engine.hpp"

@interface SearchViewController ()
@end

@implementation SearchViewController {
    aria::adapters::uikit::UIKitAdapter _adapter;
    std::unique_ptr<aria::binding::BindingEngine> _engine;
    SearchVm _vm;
}

- (void)viewDidLoad {
    [super viewDidLoad];

    _engine = std::make_unique<aria::binding::BindingEngine>(
        _adapter, aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);

    _engine->bind_text(_vm.query,
        *std::make_shared<aria::adapters::uikit::UIKitView>(self.searchField));
    _engine->bind_text_oneway(_vm.result,
        *std::make_shared<aria::adapters::uikit::UIKitView>(self.resultLabel));
    _engine->bind_command(_vm.search_cmd,
        *std::make_shared<aria::adapters::uikit::UIKitView>(self.searchBtn));
}

@end
```

---

## 延伸阅读

- [视图绑定 →](../binding.md) — BindingEngine API 参考
- [AppKit 适配器 →](appkit.md) — macOS 对应模块
- [AriaTools →](https://github.com/dqsjqian/AriaTools) — 主力跨平台应用（Qt、iOS、Android；Web 进行中）
