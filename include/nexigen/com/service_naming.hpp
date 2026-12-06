// nexigen::com — per-suite service naming (change
// recorder-producer-schema-publication).
//
// Producers and daemons derive their telemetry service names from the run
// identity so a run-scoped recorder subscribes to exactly one run's data. The
// run id arrives via the `NEXIGEN_RUN_ID` environment variable, which the
// Execution Manager injects into every supervised process before `main`.
#pragma once

#include <cstdlib>
#include <string>
#include <string_view>

namespace nexigen::com {

/// @brief `NEXIGEN_RUN_ID` from the environment, or empty when unset.
///
/// @return The run id as a view over the process environment, or an empty view
///         when the variable is absent. The view stays valid until the next
///         environment mutation; callers that retain it must copy it first.
/// @note Cold path: read once at configuration construction, not per message.
[[nodiscard]] inline std::string_view run_id_from_env() noexcept {
    const char* id = std::getenv("NEXIGEN_RUN_ID");
    return id != nullptr ? std::string_view{id} : std::string_view{};
}

/// @brief Effective service name for one stream under the current run.
///
/// `Nexigen/<run_id>/<stream>` when `NEXIGEN_RUN_ID` is set and non-empty, else
/// the caller's current default. Producers and daemons use the same stream
/// spelling as the recorder (`Log`, `Metrics`, `Tracing`, `Events`, `Schema`),
/// so a run-scoped recorder observes the suite's data.
///
/// @param stream Run-scoped stream name (e.g. `"Log"`, `"Metrics"`).
/// @param fallback Service name used when no run id is set.
/// @return The run-scoped name, or the fallback when unscoped.
/// @note Cold path; allocates the returned `std::string`.
[[nodiscard]] inline std::string run_scoped_service(std::string_view stream,
                                                    std::string_view fallback) {
    const std::string_view run_id = run_id_from_env();
    if (run_id.empty()) {
        return std::string{fallback};
    }
    std::string name = "Nexigen/";
    name += run_id;
    name += '/';
    name += stream;
    return name;
}

} // namespace nexigen::com
