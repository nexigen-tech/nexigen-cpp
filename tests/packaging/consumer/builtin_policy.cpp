// Out-of-tree consumer of a built-in application policy: links against the
// library's explicit instantiation, no impl header.
#include <cstddef>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/policies/console_policy.hpp>

int main() {
    using Runtime = nexigen::app::Application<nexigen::app::policies::ConsolePolicy>;
    static_assert(Runtime::max_subscriptions == 16U);
    const char* argv[] = {"builtin-consumer", "--help"};
    auto created = Runtime::create(2, argv, "builtin-consumer");
    return created.has_value() ? 0 : 1;
}
