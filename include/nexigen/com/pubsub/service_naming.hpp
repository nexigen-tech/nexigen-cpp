// nexigen::com — per-suite service naming (change
// recorder-producer-schema-publication).
//
// Producers and daemons derive their telemetry service names from the run
// identity so a run-scoped recorder subscribes to exactly one run's data. The
// run id arrives via the `NEXIGEN_RUN_ID` environment variable, which the
// Execution Manager injects into every supervised process before `main`.
#pragma once

#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/safe_id.hpp>

namespace nexigen::com {

/// @brief `NEXIGEN_RUN_ID` from the environment, or empty when unset.
///
/// Compatibility helper for standalone/default telemetry configuration. It
/// cannot distinguish an absent variable from a present-but-empty one; suite
/// components that must fail fast on invalid suite context use
/// `run_scope_from_env()` or `run_scope_from_env_if_present()` instead.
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

/// @brief Service name of one named video stream under a run.
///
/// Yields `Nexigen/<run_id>/Video/<stream_name>`. Both segments must be valid
/// `safe_id` values so the name embeds without ambiguity; an empty or malformed
/// run id or stream name is rejected with `Error::InvalidArgument`.
///
/// @param run_id Run identity embedded in the service path.
/// @param stream_name Producer-declared stream name.
/// @return The per-stream service name, or `Error::InvalidArgument`.
/// @note Cold path; allocates the returned `std::string`. Defined in
///       `src/com/pubsub/service_naming.cpp`.
[[nodiscard]] Result<std::string> video_stream_service(std::string_view run_id,
                                                       std::string_view stream_name);

/// @brief Service name of one named video stream for the current run.
///
/// Convenience over `video_stream_service` using `NEXIGEN_RUN_ID`.
///
/// @param stream_name Producer-declared stream name.
/// @return The per-stream service name, or `Error::InvalidArgument` when the
///         environment carries no valid run id or the name is malformed.
/// @note Defined in `src/com/pubsub/service_naming.cpp`.
[[nodiscard]] Result<std::string> video_stream_service_for_env(std::string_view stream_name);

} // namespace nexigen::com
