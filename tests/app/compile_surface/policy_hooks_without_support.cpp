// Negative probe: taking the address of a COM-free policy hook without the
// definitions support header must fail to link (the hook is declared in the
// policy header and defined inline in detail/policies_impl.hpp).
#include <nexigen/app/policies/console_policy.hpp>

volatile decltype(&nexigen::app::policies::ConsolePolicy::emplace_metrics_sink) g_hook =
    &nexigen::app::policies::ConsolePolicy::emplace_metrics_sink;

int main() {
    return g_hook == nullptr ? 1 : 0;
}
