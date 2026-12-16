/// @file
/// @brief Declaration-only compile-surface probe for `TelemetryCore`.
///
/// This translation unit includes only the public declaration surface and
/// never includes the definitions-support header; naming the templates and
/// calling the declared stop-state helpers must compile without pulling the
/// runtime implementation headers.
#include <type_traits>

#include <nexigen/app/telemetry_core.hpp>

namespace {

using PolicyName = nexigen::app::policies::ConsolePolicy;

static_assert(std::is_class_v<nexigen::app::TelemetryCore<PolicyName>>);
static_assert(nexigen::app::TelemetryCorePolicy<struct ProbePolicy> == false,
              "an incomplete policy must not satisfy TelemetryCorePolicy");

} // namespace

int telemetry_core_declaration_only_anchor() {
    return 0;
}
