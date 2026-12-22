// nexigen-recd — construction-time configuration (change
// record-telemetry-sessions; spec recorder/telemetry-capture).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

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
    std::vector<std::string> event_services{};
    /// @brief Video topics whose frames are recorded into `.nxvid`.
    std::vector<std::string> video_services{};
    /// @brief Raw (uncompressed) video topics; recorded the same way.
    std::vector<std::string> video_raw_services{};
    /// @brief Discover every `Nexigen/<run_id>/Video/<name>` from schemas.
    bool video{false};
    /// @brief Largest accepted video sample (header plus bitstream).
    std::uint64_t video_frame_buffer_bytes{4ULL << 20U};
    /// @brief Optional run scope. When set, service names are derived as
    ///        `Nexigen/<run_id>/<stream>` and the configured service_* names are
    ///        ignored; when empty, the configured defaults apply.
    std::string run_id{};
    bool logs{true};
    bool metrics{true};
    bool traces{true};
    bool events{false};
    std::uint64_t max_segment_bytes{1ULL << 30U};
    std::uint64_t retention_bytes{0};

    [[nodiscard]] std::string to_string() const {
        return std::format(
            "RecorderDaemonConfig(root={}, log={}, metrics={}, traces={}, events={}, videos={}, "
            "video_discovery={}, run_id={}, max_segment_bytes={}, retention_bytes={})",
            session_root, service_log, service_metrics, service_traces, events,
            video_services.size() + video_raw_services.size(), video, run_id, max_segment_bytes,
            retention_bytes);
    }
};

[[nodiscard]] inline std::string to_string(const RecorderDaemonConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const RecorderDaemonConfig& config);

void from_json(const nlohmann::json& j, RecorderDaemonConfig& config) noexcept;

} // namespace nexigen::recorder

template <>
struct std::formatter<nexigen::recorder::RecorderDaemonConfig> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::recorder::RecorderDaemonConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
