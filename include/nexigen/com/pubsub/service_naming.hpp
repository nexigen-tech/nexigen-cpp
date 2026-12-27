// nexigen::com — per-suite service naming (change
// recorder-producer-schema-publication).
//
// Producers and daemons derive their telemetry service names from the run
// identity so a run-scoped recorder subscribes to exactly one run's data. The
// run id arrives via the `NEXIGEN_RUN_ID` environment variable, which the
// Execution Manager injects into every supervised process before `main`.
#pragma once

#include <cstdlib>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/core/result.hpp>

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

// nexigen::com — shared identifier validator (change video-streams).
//
// The project uses one identifier vocabulary for every value that is embedded
// in a service name or a file name: ASCII alphanumerics plus '.', '_' and '-',
// non-empty, no "..", bounded length. `app` owns the original run/instance
// identity check; this header promotes the same contract to `com` so a video
// producer fails before it opens a service whose stream name cannot be
// addressed unambiguously.

namespace nexigen::com {

/// @brief Maximum accepted length of a `safe_id` in bytes.
///
/// Matches the `app` identity contract (`NEXIGEN_RUN_ID` and instance ids).
inline constexpr std::size_t kSafeIdMaxBytes = 128U;

/// @brief Whether one character is allowed in a `safe_id`.
/// @param c Character to test.
/// @return `true` for ASCII alphanumerics, '.', '_' and '-'.
/// @note Defined in `src/com/pubsub/safe_id.cpp`.
[[nodiscard]] bool is_safe_id_char(char c) noexcept;

/// @brief Validate an identifier embedded in a service or file path.
///
/// A `safe_id` is non-empty, at most `kSafeIdMaxBytes` bytes, contains only
/// `[A-Za-z0-9._-]`, is not `.` or `..`, and contains no `..` substring. The
/// alphabet excludes `/`, so the value embeds in `Nexigen/<run_id>/Video/<name>`
/// without ambiguity.
///
/// @param id Candidate identifier.
/// @return `true` when `id` satisfies the contract.
/// @note Allocation-free; usable on the cold service-creation path. Defined in
///       `src/com/pubsub/safe_id.cpp`.
[[nodiscard]] bool is_safe_id(std::string_view id) noexcept;

/// @brief Validate a video stream name.
///
/// Stream names use exactly the shared `safe_id` vocabulary; the alias exists
/// so call sites read as what they validate.
///
/// @param name Candidate stream name.
/// @return `true` when `name` is a valid `safe_id`.
/// @note Defined in `src/com/pubsub/safe_id.cpp`.
[[nodiscard]] bool is_safe_stream_name(std::string_view name) noexcept;

} // namespace nexigen::com
