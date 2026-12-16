#include <aria/app/app.hpp>
#include <aria/app/feature_provider.hpp>
#include <aria/app/view_model_provider.hpp>
#include <aria/binding/feature_scope.hpp>
#include <aria/binding/view_model_scope.hpp>
#include <aria/binding/view_model.hpp>
#include <type_traits>

struct Context {};
static_assert(std::is_same_v<aria::binding::Feature, aria::binding::ViewModel>);
static_assert(std::is_same_v<aria::binding::FeatureScope, aria::binding::ViewModelScope>);
static_assert(std::is_same_v<aria::app::FeatureProvider<Context>, aria::app::ViewModelProvider<Context>>);
int main() {
    Context context;
    aria::app::FeatureProvider<Context> provider{context};
    aria::binding::FeatureScope scope;
    {
        aria::binding::Feature feature;
        scope.attach(feature);
        feature.activate();
        if (!feature.is_active().get()) return 3;
    }
    if (!scope.is_cancelled()) return 4;
    auto registration = provider.add("sample", [](Context&) {
        return std::make_shared<aria::binding::ViewModel>();
    });
    auto primary = provider.get("sample");
    if (!primary || provider.get("sample") != primary || provider.create("sample") == primary) return 1;
    registration.release();
    return provider.get("sample") ? 2 : 0;
}
