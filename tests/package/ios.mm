#include <aria/adapters/uikit/UIKitAdapter.hpp>
#include <aria/binding/binding_engine.hpp>

#include <memory>
#include <string>

bool platform(int&, char**) {
    UITextField* field = [[UITextField alloc] initWithFrame:CGRectMake(0, 0, 100, 20)];
    aria::Property<std::string> name{"first"};
    aria::adapters::uikit::UIKitView view(field);
    aria::binding::BindingEngine engine(std::make_shared<aria::adapters::uikit::UIKitAdapter>());
    engine.bind_text(name, view);
    name.set("second");
    return [field.text isEqualToString:@"second"];
}
