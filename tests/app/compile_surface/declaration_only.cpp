/// @file
/// @brief Builds one translation unit against the declaration-only fixture.
#include "declaration_only.hpp"

namespace {

[[maybe_unused]] constexpr std::size_t kMaximumSubscriptions =
    nexigen::app::Application<nexigen::app::policies::ConsolePolicy>::max_subscriptions;

} // namespace

int declaration_only_anchor() {
    return 0;
}
