#pragma once

#include "aria/error.hpp"
#include "aria/reactive/graph.hpp"

#include <exception>
#include <string>
#include <utility>

namespace aria::async::detail {

// Preserve the graph sentinel at async boundaries (E-23) without introducing
// a reactive-graph dependency in the generic exception converter (E-13).
[[nodiscard]] inline Error action_failure(const std::exception_ptr& cause, std::string source) {
    if (!cause) { return Error::from_exception(cause, std::move(source)); }
    try {
        std::rethrow_exception(cause);
    } catch (const reactive::CircularDependencyError& cycle) {
        return Error::graph_cycle(cycle.what(), cause);
    } catch (...) {
        return Error::from_exception(cause, std::move(source));
    }
}

}  // namespace aria::async::detail
