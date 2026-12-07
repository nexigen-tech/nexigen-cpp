// nexigen-videoview — viewer-owned logger and meter (change video-streams).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nexigen/logging/console_logger.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>

namespace nexigen::videoview {

/// @brief Metrics and error logging owned by the viewer process.
///
/// Registers one counter/gauges per observable event at startup and records
/// wait-free thereafter. The tool is the single owner: `com` and `logging`
/// counters are not duplicated.
class ViewerTelemetry {
public:
    /// @brief Register instruments and start the console logger.
    ViewerTelemetry();
    ~ViewerTelemetry();

    ViewerTelemetry(const ViewerTelemetry&) = delete;
    ViewerTelemetry& operator=(const ViewerTelemetry&) = delete;

    void record_received(std::uint64_t count = 1U) noexcept;
    void record_dropped(std::uint64_t count = 1U) noexcept;
    void record_rejections(std::uint64_t count = 1U) noexcept;
    void record_transport_errors(std::uint64_t count = 1U) noexcept;
    void set_handoff_depth(std::int64_t depth) noexcept;
    void set_decode_latency_ns(std::int64_t latency) noexcept;

    void log_transport_error(std::string_view text) noexcept;
    void log_decode_rejection(std::string_view text) noexcept;

    [[nodiscard]] std::uint64_t received() const noexcept;
    [[nodiscard]] std::uint64_t dropped() const noexcept;
    [[nodiscard]] std::uint64_t rejections() const noexcept;
    [[nodiscard]] std::uint64_t transport_errors() const noexcept;
    [[nodiscard]] std::int64_t handoff_depth() const noexcept;
    [[nodiscard]] std::int64_t decode_latency_ns() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable telemetry snapshot.
    [[nodiscard]] std::string to_string() const;

private:
    using Counter = nexigen::metrics::Counter<nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                                              nexigen::metrics::AccessPolicy::Readable>;
    using Gauge =
        nexigen::metrics::Gauge<std::int64_t, nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                                nexigen::metrics::AccessPolicy::Readable>;

    nexigen::metrics::NullMetricSink sink_{};            ///< Discarding sink.
    nexigen::metrics::MetricProvider provider_;          ///< Instrument factory.
    Counter* received_{nullptr};                         ///< `videoview_frames_received_total`.
    Counter* dropped_{nullptr};                          ///< `videoview_frames_dropped_total`.
    Counter* rejections_{nullptr};                       ///< `videoview_decode_rejections_total`.
    Counter* transport_errors_{nullptr};                 ///< `videoview_transport_errors_total`.
    Gauge* handoff_depth_{nullptr};                      ///< `videoview_handoff_depth`.
    Gauge* decode_latency_ns_{nullptr};                  ///< `videoview_decode_latency_ns`.
    nexigen::logging::ConsoleLogger<128, 256> logger_{}; ///< Transport/error log owner.
    bool logger_ready_{false};                           ///< Logger initialized.
};

/// @brief Free diagnostic mirror of `ViewerTelemetry::to_string`.
/// @param telemetry Telemetry to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const ViewerTelemetry& telemetry) {
    return telemetry.to_string();
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `ViewerTelemetry`.
template <>
struct std::formatter<nexigen::videoview::ViewerTelemetry> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::ViewerTelemetry& telemetry, Ctx& ctx) const {
        const std::string text = telemetry.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
