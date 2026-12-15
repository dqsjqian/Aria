#include "aria/binding/view_model.hpp"
#include "aria/callback_boundary.hpp"

#include <ranges>
#include <utility>
#include <vector>
#include <stdexcept>
#include <unordered_set>

namespace aria::binding {

struct ViewModel::Impl {
    SubscriptionBag bag;
    Property<bool> is_active{false};
    std::vector<std::shared_ptr<ViewModel>> children;
    std::vector<std::function<void()>> on_destroy_hooks;
    bool transitioning = false;
    struct Transition;
    static void transition(ViewModel& root, bool active);
};

namespace {
struct LifecycleTransition {
    bool* active;
    explicit LifecycleTransition(bool& flag) : active(&flag) { *active = true; }
    ~LifecycleTransition() { *active = false; }
    LifecycleTransition(const LifecycleTransition&) = delete;
    LifecycleTransition& operator=(const LifecycleTransition&) = delete;
    LifecycleTransition(LifecycleTransition&&) = delete;
    LifecycleTransition& operator=(LifecycleTransition&&) = delete;
};
}

ViewModel::ViewModel() : impl_(std::make_unique<Impl>()) {}

ViewModel::~ViewModel() {
    while (!impl_->on_destroy_hooks.empty()) {
        auto hook = std::move(impl_->on_destroy_hooks.back());
        impl_->on_destroy_hooks.pop_back();
        try {
            if (hook) hook();
        } catch (...) {
            // Funnel hook failures through the unified callback-boundary
            // sink so they show up in diagnostics. Earlier revisions
            // silently swallowed every exception, which made debugging
            // a misbehaving destroy hook impossible. The destructor
            // itself stays noexcept by routing through the (noexcept)
            // sink rather than re-throwing.
            ::aria::report_callback_failure(
                std::string_view{"vm.destroy_hook"},
                std::current_exception());
        }
    }
}

Property<bool>& ViewModel::is_active()       { return impl_->is_active; }
const Property<bool>& ViewModel::is_active() const { return impl_->is_active; }

SubscriptionBag& ViewModel::bag() { return impl_->bag; }

// Keep one journal for the whole DAG. Re-traversing children on rollback
// would also change descendants that already had the requested state.
struct ViewModel::Impl::Transition {
    bool active;
    std::vector<ViewModel*> changed;

    static void invoke_hook(ViewModel& vm, bool activating) {
        if (activating) {
            vm.on_activate();
        } else {
            vm.on_deactivate();
        }
    }

    void apply_hook(ViewModel& vm) {
        // Reserve the journal entry before the hook can have side effects.
        changed.push_back(&vm);
        try {
            invoke_hook(vm, active);
        } catch (...) {
            changed.pop_back();
            throw;
        }
    }

    void visit(ViewModel& vm) {
        auto& state = *vm.impl_;
        if (state.is_active.get() == active || state.transitioning) { return; }
        LifecycleTransition guard{state.transitioning};
        if (active) { apply_hook(vm); }
        const auto child_snapshot = state.children; // hooks may append children
        for (const auto& child : child_snapshot) { visit(*child); }
        if (!active) { apply_hook(vm); }
        state.is_active.set(active);
    }

    void rollback() {
        for (auto* vm : std::views::reverse(changed)) {
            LifecycleTransition guard{vm->impl_->transitioning};
            try {
                invoke_hook(*vm, !active);
            } catch (...) {
                ::aria::report_callback_failure("vm.rollback", std::current_exception());
            }
            vm->impl_->is_active.set(!active);
        }
    }
};

void ViewModel::Impl::transition(ViewModel& root, bool active) {
    if (root.impl_->is_active.get() == active || root.impl_->transitioning) { return; }
    auto keep_alive = root.weak_from_this().lock();
    Transition change{.active = active, .changed = {}};
    ::aria::reactive::batch([&] {
        try {
            change.visit(root);
        } catch (...) {
            change.rollback();
            throw;
        }
    });
}

void ViewModel::activate() { Impl::transition(*this, true); }
void ViewModel::deactivate() { Impl::transition(*this, false); }

void ViewModel::add_child(std::shared_ptr<ViewModel> child) {
    if (!child || child.get() == this) {
        throw std::invalid_argument("ViewModel::add_child: child must be a distinct non-null ViewModel");
    }
    // A shared child graph may be a DAG, but a back edge would both leak
    // shared ownership and make lifecycle traversal recurse indefinitely.
    std::vector<ViewModel*> pending{child.get()};
    std::unordered_set<ViewModel*> visited;
    while (!pending.empty()) {
        auto* node = pending.back();
        pending.pop_back();
        if (node == this) {
            throw std::invalid_argument("ViewModel::add_child: child would create an ownership cycle");
        }
        if (!visited.insert(node).second) { continue; }
        for (const auto& descendant : node->impl_->children) {
            pending.push_back(descendant.get());
        }
    }
    impl_->children.push_back(std::move(child));
}

void ViewModel::track(Subscription sub) {
    impl_->bag.add(std::move(sub));
}

void ViewModel::add_destroy_hook(std::function<void()> hook) {
    if (hook) impl_->on_destroy_hooks.push_back(std::move(hook));
}

}  // namespace aria::binding
