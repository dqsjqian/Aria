# Qt 6 适配器

将 Aria 与 Qt 6.x 桌面应用程序集成。Qt6 适配器提供 `QtAdapter`（控件绑定）、`QtView`（视图包装器）、`ObservableListModel`（列表绑定）、`bind_combo_box_selection`（稳定 ID 选择）和 `QtDispatcher`（事件循环桥接器）。

**包含:** `#include "aria/adapters/qt6/qt_adapter.hpp"`，等。

---

## 环境准备

### 包含和链接

```cmake
find_package(aria REQUIRED COMPONENTS qt6)
target_link_libraries(myapp PRIVATE aria::qt6)
```

### 初始化

```cpp
#include "aria/adapters/qt6/qt_adapter.hpp"
#include "aria/adapters/qt6/qt_dispatcher.hpp"
#include "aria/binding/binding_engine.hpp"

// In main():
QApplication app(argc, argv);

auto dispatcher = std::make_shared<aria::adapters::qt6::QtDispatcher>(&app);
aria::runtime::set_main_dispatcher(dispatcher);

auto adapter = std::make_shared<aria::adapters::qt6::QtAdapter>();
aria::binding::BindingEngine engine(adapter, dispatcher,
    aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);
```

---

## QtView — 包裹任意控件

```cpp
#include "aria/adapters/qt6/qt_view.hpp"

// Wrap a native QWidget*
auto view = std::make_shared<aria::adapters::qt6::QtView>(lineEdit);
```

`QtView` 内部使用 `QPointer` — 如果控件被销毁，指针会安全地置为 null。无悬空引用。

### 类型安全的转换

```cpp
auto* line_edit = view->as<QLineEdit>();
```

---

## 控件绑定

### 文本（QLabel / QLineEdit / QPlainTextEdit / QTextEdit / QComboBox）

对于可编辑文本，适配器在写入前会比较控件当前的纯文本。在一行中间输入时，必须更新绑定属性，而不会替换相同文本、移动光标或清除原生撤销历史。一个真正不同的模型值仍会替换编辑器内容。绑定表示纯文本，而非富文本或选中状态。

```cpp
aria::Property<std::string> name{"Alice"};

// Two-way: user typing → Property, Property → widget text
auto line_edit_view = std::make_shared<aria::adapters::qt6::QtView>(lineEdit);
engine.bind_text(name, *line_edit_view);

// One-way: Property → QLabel display only
auto label_view = std::make_shared<aria::adapters::qt6::QtView>(label);
engine.bind_text_oneway(name, *label_view);
```

### 布尔值（QCheckBox / QRadioButton）

```cpp
aria::Property<bool> dark_mode{false};

auto checkbox_view = std::make_shared<aria::adapters::qt6::QtView>(checkbox);
engine.bind_bool(dark_mode, *checkbox_view);
```

### 整数（QSpinBox / QSlider / QDial）

```cpp
aria::Property<int> volume{50};

auto slider_view = std::make_shared<aria::adapters::qt6::QtView>(slider);
engine.bind_int(volume, *slider_view);
```

### 双精度浮点数（QDoubleSpinBox）

```cpp
aria::Property<double> price{9.99};

auto spinbox_view = std::make_shared<aria::adapters::qt6::QtView>(doubleSpinbox);
engine.bind_double(price, *spinbox_view);
```

### 可见 / 启用（任何 QWidget）

```cpp
aria::Property<bool> has_results{false};

auto container_view = std::make_shared<aria::adapters::qt6::QtView>(resultsPanel);
engine.bind_visible(has_results, *container_view);
engine.bind_enabled(can_save, *save_button_view);
```

### 点击（QPushButton / QToolButton）

```cpp
aria::Command<> save_cmd{[&] { do_save(); }};

auto btn_view = std::make_shared<aria::adapters::qt6::QtView>(saveButton);
engine.bind_command(save_cmd, *btn_view);
// Button click → save_cmd.execute()
// save_cmd.can_execute() drives button->setEnabled()
```

---

## 支持的控件

| 控件 | 绑定 | Direction |
| -------- | --------- | ----------- |
| `QLabel` | `bind_text_oneway` | VM→View |
| `QLineEdit` | `bind_text` | 双向沟通/交流 |
| `QPlainTextEdit` / `QTextEdit` | `bind_text` | 双向沟通/交流 |
| `QComboBox` 显示的文本 | `bind_text` | 双向沟通/交流 |
| `QComboBox` 固定选项索引 | `bind_int` / `bind_int_converted` | 双向沟通/交流 |
| `QComboBox` 稳定项 ID | `bind_combo_box_selection` | 模型 → 视图；用户激活 → 模型 |
| `QCheckBox` / `QRadioButton` | `bind_bool` | 双向沟通/交流 |
| `QSpinBox` / `QSlider` / `QDial` | `bind_int` | 双向沟通/交流 |
| `QDoubleSpinBox` | `bind_double` | 双向沟通/交流 |
| `QPushButton` / `QToolButton` | `bind_command` | View→VM |
| 任何`QWidget` | `bind_visible` / `bind_enabled` | VM→View |

---

## ObservableListModel — 驱动 QListView / QTableView

将任意 `ObservableList<T>`（或派生列表）桥接到 `QAbstractListModel`：

```cpp
#include "aria/adapters/qt6/qt_list_model_adapter.hpp"

// Define roles
QHash<int, QByteArray> roles;
roles[Qt::DisplayRole] = "display";
roles[256] = "priority";

// Define role accessor
auto role_fn = [](const Task& t, int role) -> QVariant {
    switch (role) {
        case Qt::DisplayRole: return QString::fromStdString(t.title);
        case 256: return t.priority;
        default: return {};
    }
};

// Create model
aria::adapters::qt6::ObservableListModel<Task> model{
    vm.tasks, roles, role_fn};

// Assign to QListView
listView->setModel(&model);
```

### 与派生列表配合

```cpp
auto active = std::make_shared<aria::FilteredList<Task>>(
    vm.tasks_shared(), [](const Task& t) { return !t.done; });

aria::adapters::qt6::ObservableListModel<Task> model{
    *active, roles, role_fn};
```

源列表的更改会自动传播到派生列表 → 模型 → 视图。

### 事件映射

| Aria 事件 | Qt Model Signal |
| ------------ | ----------------- |
| `Insert` | `beginInsertRows` / `endInsertRows` |
| `Remove` | `beginRemoveRows` / `endRemoveRows` |
| `Replace` / `ItemChanged` | `dataChanged` |
| `Move` | `beginMoveRows` / `endMoveRows` |
| `Reset` | `beginResetModel` / `endResetModel` |

### 线程安全

如果源列表从后台线程发生变异，模型会通过 `QMetaObject::invokeMethod` 自动将更改排队到 Qt 事件循环。每个排队的更改保留其 item 或 Reset 快照，并按顺序重放；模型不会重新读取可能已被后续变异更改的源索引。

---

## QComboBox — 选项和选择

当显示的文本即为值时使用文本绑定。对于固定选项位置，`bind_int` 映射到 `currentIndex()`（`-1` 表示未选择）。`bind_int_converted` 保持 ViewModel 枚举类型并验证索引：

```cpp
enum class Category { Temperature, Length, Weight };
aria::Property<Category> category{Category::Temperature};
aria::binding::Converter<Category, int> category_index{
    [](const Category& value) { return static_cast<int>(value); },
    {},
    [](const int& index) -> std::optional<Category> {
        if (index < 0 || index > 2) return std::nullopt;
        return static_cast<Category>(index);
    }
};
engine.bind_int_converted(category, adapter->view_for(categoryBox), category_index);
```

转换器定义映射；非连续枚举值需要显式表或switch。无效输入保留模型值并通过正常的`binding.converter`诊断通道报告。固定索引绑定观察`currentIndexChanged`，包括程序性索引更改。不要同时将索引和稳定ID绑定到同一个控件。

### 使用稳定 ID 修改选项

`ObservableListModel` 通过 `setModel()` 已为 QComboBox 提供插入、删除、移动、替换和标签更新。选择辅助功能添加了模型 ID 与选中行之间的缺失链接：

```cpp
#include "aria/adapters/qt6/qt_combo_box_binding.hpp"
#include "aria/adapters/qt6/qt_list_model_adapter.hpp"

struct ThemeOption { std::string id; std::string label; };
aria::ObservableList<ThemeOption> options;
aria::Property<std::optional<std::string>> selected{std::string{"dark"}};

options.push_back(std::make_shared<ThemeOption>(ThemeOption{"light", "Light"}));
options.push_back(std::make_shared<ThemeOption>(ThemeOption{"dark", "Dark"}));
aria::adapters::qt6::ObservableListModel<ThemeOption> model{
    options, {{Qt::DisplayRole, "label"}, {Qt::UserRole, "id"}},
    [](const ThemeOption& option, int role) -> QVariant {
        if (role == Qt::DisplayRole) return QString::fromStdString(option.label);
        if (role == Qt::UserRole) return QString::fromStdString(option.id);
        return {};
    }};

QComboBox picker;
picker.setModel(&model);
auto selection_binding = aria::adapters::qt6::bind_combo_box_selection(
    selected, picker,
    [](const QVariant& data) { return data.toString().toStdString(); });

options.move(1, 0);        // "dark" remains selected, now at index 0
selected.set("light");  // select by identity, independently of its position
```

默认的 ID 角色是 `Qt::UserRole`，因此 `currentData()` 暴露的标识与绑定使用的标识相同。如果模型使用了不同的 ID 角色，请将另一个角色作为最后一个参数传递。`Key` 从 `Property<std::optional<Key>>` 推导得出；提供的可调用对象将项目数据转换为该键类型。字符串、整数和枚举 ID 使用相同的辅助函数。

| 变化 | 选择行为 |
| -------- | -------------------- |
| 初始绑定 / ViewModel 写入 | ViewModel ID 决定所选行。 |
| `std::nullopt` | `currentIndex()` 变为 `-1`；没有行被选中。 |
| 列表中暂时没有该 ID | 显示无选择并保留待定 ID；当其到达时进行选择。 |
| 插入、移动或移除另一个 ID | 保持所选 ID；其索引可能会变化。 |
| 标签更改/替换并保留ID | 保持选择项，包括重复的显示标签。 |
| 选定的 ID 消失 | 清除选择为 `std::nullopt`。 |
| 用户选择一个选项 | 将它的 ID 写入属性。 |

IDs必须在模型内唯一且稳定；标签可能重复或随本地化而改变。用户输入遵循Qt的`activated`信号，避免在选项变化时将控件的自动回退选择写入ViewModel。程序化选择更改必须通过Property进行；单独调用`setCurrentIndex()`不会更改该Property。参见[Qt信号契约](https://doc.qt.io/qt-6/qcombobox.html#signals)。

保持返回的 Subscription 活着，或将其传递给 `BindingEngine::adopt`。释放会断开两个方向的连接；先销毁 widget 是安全的。源、模型和 Property 必须在绑定的生命周期内存在。在 Qt GUI/graph 线程上进行构造、更新和释放。该辅助函数支持不可编辑的单列列表和一个安装的模型；在替换模型后需先释放再绑定。派生列表通过相同的 `ObservableListModel` 实现。

---

## QtDispatcher — 事件循环桥接器

将 Qt 的事件循环连接到 Aria 的 `IDispatcher` 接口：

```cpp
#include "aria/adapters/qt6/qt_dispatcher.hpp"

auto dispatcher = std::make_shared<aria::adapters::qt6::QtDispatcher>(&app);
```

| 方法 | 实现 |
| -------- | --------------- |
| `post(fn)` | `QMetaObject::invokeMethod(Qt::QueuedConnection)` |
| `post_delayed(ms, fn)` | `QTimer::singleShot(ms, fn)` |
| `is_main_thread()` | `QThread::currentThread() == context->thread()` |

能力：`Post | Delay | MainThread | Autonomous`（Qt 自行驱动事件循环，无需手动处理消息）。

---

## 完整示例

```cpp
#include "aria/adapters/qt6/qt_adapter.hpp"
#include "aria/adapters/qt6/qt_view.hpp"
#include "aria/adapters/qt6/qt_dispatcher.hpp"
#include "aria/binding/binding_engine.hpp"

class MainWindow : public QMainWindow {
public:
    MainWindow(QWidget* parent = nullptr) : QMainWindow(parent) {
        setupUi(this);

        auto disp = std::make_shared<aria::adapters::qt6::QtDispatcher>(this);
        aria::runtime::set_main_dispatcher(disp);

        engine_ = std::make_unique<aria::binding::BindingEngine>(
            adapter_, disp,
            aria::binding::BindingEngine::DispatchPolicy::SmartMarshal);

        // Wire up
        engine_->bind_text(vm_.query, adapter_->view_for(searchInput));
        engine_->bind_text_oneway(vm_.result, adapter_->view_for(resultLabel));
        engine_->bind_command(vm_.search_cmd, adapter_->view_for(searchBtn));
    }

private:
    SearchVm vm_;
    std::shared_ptr<aria::adapters::qt6::QtAdapter> adapter_ =
        std::make_shared<aria::adapters::qt6::QtAdapter>();
    std::unique_ptr<aria::binding::BindingEngine> engine_;
};
```

---

## 延伸阅读

- [视图绑定 →](../binding.md) — BindingEngine API 参考
- [集合 →](../collections.md) — 可观察列表及其派生视图
- [AriaTools →](https://github.com/dqsjqian/AriaTools) — 主力跨平台应用（Qt、iOS、Android；Web 进行中）
