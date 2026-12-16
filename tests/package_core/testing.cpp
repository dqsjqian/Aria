#include <aria/async/async_command.hpp>
#include <aria/binding/binding_engine.hpp>
#include <aria/binding/testing/fake_adapter.hpp>
#include <memory>

int main() {
    aria::binding::testing::FakeAdapter adapter;
    aria::binding::testing::FakeView view;
    int changed = 0;
    auto subscription = adapter.on_text_changed(view, [&](std::string_view text) {
        if (text == "installed SDK") ++changed;
    });
    adapter.set_text(view, "installed SDK");
    adapter.set_text(view, "installed SDK");
    if (changed != 1 || adapter.get_text(view) != "installed SDK") return 1;
    if (adapter.platform_name() != view.kind()) return 2;

    // A view can disappear without destroying its feature or command.
    using namespace aria::async;
    MainThreadExecutor owner, worker;
    auto load = std::make_shared<AsyncCommand<int>>(owner, worker,
        []() -> Task<int> { co_return 7; });
    aria::binding::BindingEngine engine(std::make_shared<aria::binding::testing::FakeAdapter>());
    {
        aria::binding::testing::FakeView child;
        engine.bind_view_lifetime(child, [weak = std::weak_ptr{load}] {
            if (auto action = weak.lock()) action->cancel_all_in_flight();
        });
        load->execute();
        owner.drain();
        worker.drain();
    }
    owner.drain();
    if (load->is_executing.get() || load->last_result.get() || load->last_error.get()) return 3;
    load->execute();
    owner.drain();
    worker.drain();
    owner.drain();
    return load->last_result.get() == 7 ? 0 : 4;
}
