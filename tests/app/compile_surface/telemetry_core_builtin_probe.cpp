// Link probe for one built-in TelemetryCore policy.
//
// The probe includes only the public declaration header (no definitions
// support) and calls the declared factory; it links only when the library's
// compiled instantiation for the selected policy is present.
#include <nexigen/app/telemetry_core.hpp>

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
#error "select a built-in TelemetryCore policy probe"
#endif

int main() {
    auto created = nexigen::app::make_telemetry_core<Policy, 256, 8>();
    if (!created.has_value()) {
        return 1;
    }
    return (*created)->shutdown().has_value() ? 0 : 1;
}
