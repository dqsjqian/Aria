#pragma once

#include "aria/abi/export.hpp"
#include "aria/property.hpp"
#include "aria/subscription.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace aria::binding {

/// Optional lifecycle for a unit of application logic. No view is required.
/// New code uses Feature; the original class name preserves the 3.x ABI.
/// For task cancellation on teardown see `aria/binding/feature_scope.hpp`.
///
/// The dtor / activate / deactivate / add_child / add_destroy_hook impls
/// live out-of-line in feature.cpp so the vtable is emitted exactly once
/// inside the binding library (matters on Windows DLL builds, reduces code
/// size, and speeds compilation of every TU that only uses the interface).
///
/// MSVC C4251: enable_shared_from_this<ViewModel> contains a weak_ptr whose
/// layout is guaranteed by the C++ Standard Library ABI. All other STL
/// members have been moved into the Impl. Suppression is safe.
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4251)
#endif
class ARIA_BINDING_API ViewModel : public std::enable_shared_from_this<ViewModel> {
public:
    ViewModel();
    virtual ~ViewModel();

    /// Activation state (Property<bool>). Returns a reference so consumers
    /// can call `.get()`, `.set(v)`, `.on_changed(...)` etc. as before.
    /// The backing store lives in Impl, keeping the DLL interface clean.
    [[nodiscard]] Property<bool>& is_active();
    [[nodiscard]] const Property<bool>& is_active() const;

    virtual void on_activate() {}
    virtual void on_deactivate() {}

    void activate();
    void deactivate();

    void add_child(std::shared_ptr<ViewModel> child);

    /// Add a subscription that will be released on destruction.
    void track(Subscription sub);

    void add_destroy_hook(std::function<void()> hook);

protected:
    /// Access the subscription bag. Subclass VMs use this to attach
    /// subscriptions for the VM lifetime. Deactivation does not clear the bag;
    /// use an active-state guard for callbacks that must pause.
    [[nodiscard]] SubscriptionBag& bag();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif

/// Public name for a unit of logic that needs activation, children or cleanup.
/// This is the same concrete type, not a second base or a second lifetime.
using Feature = ViewModel;
/// Source compatibility only; this type is not an abstract interface.
using IViewModel = ViewModel;

}  // namespace aria::binding
