// Uses every published component from an independent project.
#include <aria/abi/version.hpp>
#include <aria/app/view_model_provider.hpp>
#include <aria/aria.hpp>
#include <aria/binding/view_model.hpp>
#include <aria/i18n/i18n.hpp>
#include <nlohmann/json.hpp>

#include <iostream>
#include <memory>
#include <string>

// Checks the adapters available on this platform.
bool platform(int& argc, char** argv);

namespace {

class Catalog final : public aria::i18n::Catalog {
public:
    aria::i18n::LookupResult lookup_exact(std::string_view locale, std::string_view, std::string_view key) const override {
        if (key != "title") return std::optional<std::string>{};
        return std::optional<std::string>{locale == "en" ? "Title" : "Titel"};
    }
    std::vector<std::string> available_languages() const override { return {"en", "de"}; }
    std::expected<void, aria::i18n::CatalogError> reload() override { return {}; }
};

bool core() {
    aria::Property<int> count{20};
    aria::Computed<int> doubled{[&] { return count.get() * 2; }};
    count.set(21);
    return doubled.get() == 42;
}

bool i18n() {
    auto context = std::make_shared<aria::i18n::LocaleContext>(
        std::make_shared<Catalog>(), aria::i18n::LocaleOptions{.language = "en", .default_language = "en"});
    aria::Property<std::string> title;
    aria::i18n::TextBindings bindings{context, "sample"};
    bindings.text(title, "title");
    const bool initial = title.get() == "Title";
    context->set_language("de");
    return initial && title.get() == "Titel";
}

bool app() {
    struct Context {} context;
    aria::app::ViewModelProvider<Context> provider{context};
    const auto registration = provider.add("sample", [](Context&) { return std::make_shared<aria::binding::ViewModel>(); });
    return provider.get("sample") != nullptr;
}

bool check(bool passed, const char* name) {
    std::cout << (passed ? "ok      " : "FAILED  ") << name << '\n';
    return passed;
}

}  // namespace

int main(int argc, char** argv) {
    bool passed = check(aria::abi::abi_matches_headers(), "headers match the library");
    passed = check(core(), "core") && passed;
    passed = check(i18n(), "i18n") && passed;
    passed = check(app(), "app") && passed;
    passed = check(nlohmann::json::parse("[1,2]").size() == 2, "json") && passed;
    passed = check(platform(argc, argv), "platform adapters") && passed;
    return passed ? 0 : 1;
}
