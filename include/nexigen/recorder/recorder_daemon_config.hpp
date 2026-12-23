// nexigen-recd — construction-time configuration (change
// record-telemetry-sessions; spec recorder/telemetry-capture).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::recorder {

/// @brief Configuration for the telemetry session collector.
///
/// Cold-path value aggregate: the collector copies it at startup. Service
/// names identify the suite-wide streams; the flags select which streams are
/// recorded.
///
/// @note Spec `recorder/telemetry-capture`, requirement "Collector
///       configuration serialization".
struct RecorderDaemonConfig {
    std::string session_root{"/var/log/nexigen/sessions"};
    std::string service_log{"Nexigen/Log/nexigen"};
    std::string service_metrics{"Nexigen/Metrics/nexigen"};
    std::string service_traces{"Nexigen/Tracing/nexigen"};
    /// @brief Optional application name used to report readiness to the EM.
    ///
    /// Supplied by `--app-name` or `NEXIGEN_APP_NAME`; empty disables readiness
    /// reporting.
    std::string app_name{};
    /// @brief Application identity accepted from the RootFG `--app-id` flag.
    std::string app_id{};
    std::vector<std::string> event_services{};
    /// @brief Video topics whose frames are recorded into `.nxvid`.
    std::vector<std::string> video_services{};
    /// @brief Raw (uncompressed) video topics; recorded the same way.
    std::vector<std::string> video_raw_services{};
    /// @brief Discover every `Nexigen/<run_id>/Video/<name>` from schemas.
    bool video{false};
    /// @brief Largest accepted video sample (header plus bitstream).
    std::uint64_t video_frame_buffer_bytes{4ULL << 20U};
    /// @brief Suite run scope. When non-empty (or when `NEXIGEN_RUN_ID` is
    ///        present), service names derive strictly as `Nexigen/<run_id>/<stream>`
    ///        and configured service_* names outside that prefix fail validation.
    ///        An empty id with no environment scope keeps standalone defaults.
    std::string run_id{};
    /// @brief The collected streams (log, metric, trace, event) are enabled by default.
    bool logs{true};
    bool metrics{true};
    bool traces{true};
    /// @brief Event capture is enabled by default; `--no-events` opts out.
    bool events{true};
    /// @brief Time-base POSIX segment used for late attach; empty disables.
    std::string time_base_segment{};
    std::uint64_t max_segment_bytes{1ULL << 30U};
    std::uint64_t retention_bytes{0};

    /// @brief Main-thread placement applied before session creation.
    ///
    /// Defaults to an empty spec that preserves inherited placement. A
    /// `required` failure aborts startup before a session directory exists;
    /// a `best_effort` partial failure is logged and startup continues.
    nexigen::runtime::ThreadSpec main_thread{};
    /// @brief Background placement fallback for auxiliary workers.
    ///
    /// Defaults to an empty spec (inherited placement).
    nexigen::runtime::ThreadSpec bg_thread{};
    /// @brief Whether startup attempts `mlockall` before session creation.
    ///
    /// Defaults to `false`; failure logs `event=mlockall_failed` and is
    /// non-fatal.
    bool lock_memory{false};

    /// @brief Validate configuration values that cannot be repaired at runtime.
    ///
    /// Rejects empty roots/service names, unsafe run ids, zero budgets, video
    /// discovery without a run id, and invalid `main_thread`/`bg_thread`
    /// specifications with `InvalidArgument`.
    ///
    /// @return Success or `InvalidArgument`.
    [[nodiscard]] core::Status validate() const noexcept;

    [[nodiscard]] std::string to_string() const {
        return std::format(
            "RecorderDaemonConfig(root={}, log={}, metrics={}, traces={}, events={}, videos={}, "
            "video_discovery={}, run_id={}, time_base_segment={}, max_segment_bytes={}, "
            "retention_bytes={}, main_thread={}, bg_thread={}, lock_memory={})",
            session_root, service_log, service_metrics, service_traces, events,
            video_services.size() + video_raw_services.size(), video, run_id, time_base_segment,
            max_segment_bytes, retention_bytes, main_thread.to_string(), bg_thread.to_string(),
            lock_memory);
    }
};

[[nodiscard]] inline std::string to_string(const RecorderDaemonConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const RecorderDaemonConfig& config);

void from_json(const nlohmann::json& j, RecorderDaemonConfig& config) noexcept;

/// @brief Load and strictly validate a recorder daemon configuration JSON file.
///
/// Missing or malformed files and wrong-typed or invalid values (including
/// invalid `main_thread`/`bg_thread` specifications such as priority 200) fail
/// with `NotFound`/`InvalidArgument` and leave `config` untouched.
[[nodiscard]] core::Status load_recorder_daemon_config(const std::string& path,
                                                       RecorderDaemonConfig& config) noexcept;

} // namespace nexigen::recorder

template <>
struct std::formatter<nexigen::recorder::RecorderDaemonConfig> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::recorder::RecorderDaemonConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
