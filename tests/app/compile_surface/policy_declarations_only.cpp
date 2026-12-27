/// @file
/// @brief Compile-surface probe for the policy declaration headers.
///
/// Includes the public policy declaration headers in an unusual order without
/// any definitions-support header. The structs, nested aliases, formatters and
/// diagnostics must compile without pulling the concrete logger/sink/settings
/// headers or the JSON parser.
#include <type_traits>

#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/iceoryx2_policy.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>

namespace {

using Console = nexigen::app::policies::ConsolePolicy;
using File = nexigen::app::policies::FilePolicy;
using Null = nexigen::app::policies::NullPolicy;
using Iceoryx2 = nexigen::app::policies::Iceoryx2Policy<>;

static_assert(std::is_class_v<Console>);
static_assert(std::is_class_v<File>);
static_assert(std::is_class_v<Null>);
static_assert(std::is_class_v<Iceoryx2>);
static_assert(std::is_empty_v<Console>);
static_assert(std::is_empty_v<File>);
static_assert(std::is_empty_v<Null>);
static_assert(std::is_empty_v<Iceoryx2>);

} // namespace

int policy_declarations_only_anchor() {
    return 0;
}
