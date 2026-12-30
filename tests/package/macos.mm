#include <aria/adapters/appkit/AppKitAdapter.hpp>
#include <aria/binding/binding_engine.hpp>

#include <memory>
#include <string>

bool appkit() {
    NSTextField* field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 100, 20)];
    aria::Property<std::string> name{"first"};
    aria::adapters::appkit::AppKitView view(field);
    aria::binding::BindingEngine engine(std::make_shared<aria::adapters::appkit::AppKitAdapter>());
    engine.bind_text(name, view);
    name.set("second");
    return [field.stringValue isEqualToString:@"second"];
}
