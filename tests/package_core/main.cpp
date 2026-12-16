#include <aria/aria.hpp>
#include <aria/abi/version.hpp>

#if defined(_MSVC_LANG)
static_assert(_MSVC_LANG > 202002L, "aria::core must propagate C++23 to consumers");
#else
static_assert(__cplusplus > 202002L, "aria::core must propagate C++23 to consumers");
#endif

#include <charconv>
#include <iostream>
#include <string_view>

// The installed core is sufficient for a headless command. No adapter or event loop.
int main(int argc, char** argv) {
    if (!aria::abi::abi_matches_headers() ||
        std::string_view{aria::abi::runtime_version_string()} != aria::abi::version_string) return 3;
    if (argc != 2) return 64;
    const std::string_view input{argv[1]};
    int number = 0;
    const auto [end, error] = std::from_chars(input.data(), input.data() + input.size(), number);
    if (error != std::errc{} || end != input.data() + input.size() || number < 0 || number > 1000) return 64;
    aria::Property<int> source{21};
    aria::Computed<int> doubled{[&] { return source.get() * 2; }};
    if (doubled.get() != 42) return 1;
    int changes = 0;
    auto sub = doubled.on_changed([&](int value) { ++changes; std::cout << value << '\n'; });
    aria::Command<int> update{[&](int next) { source.set(next); }};
    update.execute(number);
    update.execute(number);
    return doubled.get() == number * 2 && changes == (number == 21 ? 0 : 1) ? 0 : 2;
}
