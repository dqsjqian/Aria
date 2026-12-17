# AppKit 适配器

将 Aria 与 macOS 原生 AppKit 应用程序集成。AppKit 适配器提供 `AppKitAdapter`（小部件绑定）、`AppKitView`（视图包装器）和 `ObservableTableSource`（NSTableView 绑定）。

**包含:** `#include "aria/adapters/appkit/AppKitAdapter.hpp"`，`#include "aria/adapters/appkit/AppKitTableSource.hpp"`

> **注意：** 这些头文件仅适用于 `.mm` 文件 — 它们导入 `<Cocoa/Cocoa.h>`。将使用这些文件的源文件编译为 Objective-C++。

---

## 环境准备

### 初始化

```objc++
#import "aria/adapters/appkit/AppKitAdapter.hpp"

aria::adapters::appkit::AppKitAdapter adapter;
aria::binding::BindingEngine engine(adapter,
    aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);
```

---

## AppKitView — 包装任意 NSView

```objc++
// Wrap a native NSView*
auto view = std::make_shared<aria::adapters::appkit::AppKitView>(textField);
```

`AppKitView` 通过 ARC (`__strong`) 保留 `NSView*`。当包装器被销毁时，在原生视图仍有效的情况下调用 `fire_destroy_()`，允许 `BindingEngine` 清理订阅。

### 类型安全的转换

```objc++
auto* tf = view->as<NSTextField>();
```

---

## 控件绑定

### NSTextField 控件支持可编辑和不可编辑两种状态。

```objc++
aria::Property<std::string> name{"Alice"};

// Two-way: user typing → Property, Property → text field
auto tf_view = std::make_shared<aria::adapters::appkit::AppKitView>(nameField);
engine.bind_text(name, *tf_view);

// One-way: Property → label display only
auto lbl_view = std::make_shared<aria::adapters::appkit::AppKitView>(labelField);
engine.bind_text_oneway(name, *lbl_view);
```

内部，`on_text_changed` 使用一个符合 `NSTextFieldDelegate` 的 `AriaTextDelegate`，捕获 `textDidChange:` 通知。

### 布尔值（NSButton 与 NSSwitchButton 风格）

```objc++
aria::Property<bool> enabled{true};

auto sw_view = std::make_shared<aria::adapters::appkit::AppKitView>(switchButton);
engine.bind_bool(enabled, *sw_view);
```

使用 `AriaToggleTarget` 作为开关按钮的操作目标。

### 整数（NSStepper）

```objc++
aria::Property<int> count{0};

auto stepper_view = std::make_shared<aria::adapters::appkit::AppKitView>(stepper);
engine.bind_int(count, *stepper_view);
```

### 双值（NSSlider）

```objc++
aria::Property<double> brightness{0.5};

auto slider_view = std::make_shared<aria::adapters::appkit::AppKitView>(slider);
engine.bind_double(brightness, *slider_view);
```

### 点击（NSButton — 按钮）

```objc++
aria::Command<> save_cmd{[&] { do_save(); }};

auto btn_view = std::make_shared<aria::adapters::appkit::AppKitView>(saveButton);
engine.bind_command(save_cmd, *btn_view);
```

使用 `AriaClickTarget` 作为操作目标。

### 可见 / 启用（任何 NSView）

```objc++
aria::Property<bool> has_results{false};

auto panel_view = std::make_shared<aria::adapters::appkit::AppKitView>(resultsPanel);
engine.bind_visible(has_results, *panel_view);
engine.bind_enabled(can_save, *btn_view);
```

---

## 支持的控件

| Control | 绑定 | Direction |
| --------- | --------- | ----------- |
| `NSTextField`（可编辑） | `bind_text` | 双向沟通/交流 |
| `NSTextField`（不可编辑） | `bind_text_oneway` | VM→View |
| `NSButton`（开关/复选框） | `bind_bool` | 双向沟通/交流 |
| `NSStepper` | `bind_int` | 双向沟通/交流 |
| `NSSlider` | `bind_double` | 双向沟通/交流 |
| `NSButton`（推按钮） | `bind_command` | View→VM |
| 任何`NSView` | `bind_visible` / `bind_enabled` | VM→View |

---

## ObservableTableSource — 驱动 NSTableView

将任意 `ObservableList<T>`（或派生列表）桥接到 `NSTableView`：

```objc++
#import "aria/adapters/appkit/AppKitTableSource.hpp"

// Define render callback
auto render = [](NSTableView* tv, NSTableColumn* col,
                 std::shared_ptr<Task> item, NSInteger row) -> NSView* {
    NSTableCellView* cell = [tv makeViewWithIdentifier:@"TaskCell" owner:nil];
    cell.textField.stringValue =
        [NSString stringWithUTF8String:item->title.c_str()];
    return cell;
};

// Create bridge
aria::adapters::appkit::ObservableTableSource<Task> source{
    tableView, vm.tasks, render};
```

### 事件映射

| Aria 事件 | NSTableView Call |
| ------------ | ----------------- |
| `Insert` | `insertRowsAtIndexes:withAnimation:` |
| `Remove` | `removeRowsAtIndexes:withAnimation:` |
| `Replace` / `ItemChanged` | `reloadDataForRowIndexes:columnIndexes:` |
| `Move` | `moveRowAtIndex:toIndex:` |
| `Reset` | `reloadData` |

### 线程安全

如果源列表在后台线程发生变异，桥会通过 `dispatch_async(dispatch_get_main_queue(), ...)` 将变化分发到主线程。项在发出时解析以防止过时读取。

### 生命周期

桥持有一个非拥有 `__weak` 引用来 `NSTableView`。销毁时：

1. 取消订阅（停止接收事件）
2. 设置 `detached` 标志（在途队列块放弃处理）
3. 若 `dataSource` / `delegate` 仍指向桥接的 ObjC 对象，则将其置零

---

## 线程约束

AppKit 的控件必须从主线程访问。适配器假设所有方法都在主线程调用。如果你在后台线程写入一个 `Property`，请使用 `DispatchPolicy::SmartMarshal` 并搭配主线程分发器，以确保 VM→View 的更新在主线程执行。

---

## 完整示例

```objc++
// ViewController.mm
#import "aria/adapters/appkit/AppKitAdapter.hpp"
#import "aria/binding/binding_engine.hpp"

@interface MainWindowController ()
@end

@implementation MainWindowController {
    aria::adapters::appkit::AppKitAdapter _adapter;
    std::unique_ptr<aria::binding::BindingEngine> _engine;
    SearchVm _vm;
}

- (void)windowDidLoad {
    [super windowDidLoad];

    _engine = std::make_unique<aria::binding::BindingEngine>(
        _adapter, aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);

    _engine->bind_text(_vm.query,
        *std::make_shared<aria::adapters::appkit::AppKitView>(self.searchField));
    _engine->bind_text_oneway(_vm.result,
        *std::make_shared<aria::adapters::appkit::AppKitView>(self.resultLabel));
    _engine->bind_command(_vm.search_cmd,
        *std::make_shared<aria::adapters::appkit::AppKitView>(self.searchBtn));
}

@end
```

---

## 延伸阅读

- [视图绑定 →](../binding.md) — BindingEngine API 参考
- [集合 →](../collections.md) — 可观察列表及其派生视图
- [AriaTools →](https://github.com/dqsjqian/AriaTools) — 主力跨平台应用（Qt、iOS、Android；Web 进行中）
