// Link probe for one built-in application policy.
//
// The probe references a non-template facade member, so it fails unless the
// library's explicit instantiation for the selected policy is present. CMake
// builds one executable per built-in policy with one of the NEXIGEN_PROBE_*
// definitions.
#include <nexigen/app/application.hpp>

#if defined(NEXIGEN_PROBE_CONSOLE)
#include <nexigen/app/policies/console_policy.hpp>
using Policy = nexigen::app::policies::ConsolePolicy;
#elif defined(NEXIGEN_PROBE_FILE)
#include <nexigen/app/policies/file_policy.hpp>
using Policy = nexigen::app::policies::FilePolicy;
#elif defined(NEXIGEN_PROBE_ICEORYX2)
#include <nexigen/app/policies/iceoryx2_policy.hpp>
using Policy = nexigen::app::policies::Iceoryx2Policy<>;
#elif defined(NEXIGEN_PROBE_NULL)
#include <nexigen/app/policies/null_policy.hpp>
using Policy = nexigen::app::policies::NullPolicy;
#else
#error "select a built-in policy probe"
#endif

int main() {
    using Runtime = nexigen::app::Application<Policy>;
    static_assert(Runtime::max_subscriptions == 16U);
    const char* argv[] = {"builtin-policy-probe", "--help"};
    auto created = Runtime::create(2, argv, "builtin-policy-probe");
    return created.has_value() ? 0 : 1;
}
