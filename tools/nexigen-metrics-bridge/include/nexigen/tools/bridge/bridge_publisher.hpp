// nexigen::tools::bridge — publish-tick conversion and explicit gap frames
// (change nexigen-metrics-bridge; design D4b/D5).
#pragma once

#include <cstdint>
#include <span>
#include <string>

#include <nexigen/core/result.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/tools/bridge/metric_catalog.hpp>

namespace nexigen::tools::bridge {

/// @brief Type-erased explicit-frame sink used for gap/unavailable frames.
struct FrameSink {
    void* context{nullptr}; ///< Opaque sink pointer.
    /// @brief Publish a batch of explicit frames, returning the sink status.
    core::Status (*publish_batch)(void*, std::span<const metrics::MetricFrame>) noexcept {nullptr};
};

/// @brief Serialized publish loop over the catalog and provider.
///
/// `collect_now()` delivers the window batch through the provider's bound
/// sink; pending explicit gap frames are then published through the supplied
/// `FrameSink` (normally `Iceoryx2MetricSink::publish_batch`).
class BridgePublisher {
public:
    /// @brief Create the catalog and optional self instrumentation.
    /// @param host_meter Meter `host`/`1`.
    /// @param self_meter Meter `bridge`/`1`.
    /// @param max_series Shared user series budget.
    /// @param publish_interval_ms Publish tick interval for fallback gap bounds.
    /// @param lifetime_stats Whether `.lifetime` summaries are enabled.
    /// @param detail Whether opt-in detail families are enabled.
    BridgePublisher(metrics::Meter* host_meter, metrics::Meter* self_meter,
                    std::uint32_t max_series, std::uint32_t publish_interval_ms,
                    bool lifetime_stats, bool detail, std::string self_prefix = "bridge.") noexcept;

    /// @brief Register fixed `bridge.*` instruments on the self meter.
    [[nodiscard]] core::Status register_self_instruments() noexcept;
    /// @brief Catalog accessor.
    [[nodiscard]] MetricCatalog& catalog() noexcept { return catalog_; }
    /// @brief Catalog const accessor.
    [[nodiscard]] const MetricCatalog& catalog() const noexcept { return catalog_; }

    /// @brief Collect and publish one window, then explicit gap frames.
    /// @param provider Provider bound to the metric sink.
    /// @param gap_sink Optional explicit frame sink.
    /// @return The `collect_now()` status (publish failures are counted).
    [[nodiscard]] core::Status publish_tick(metrics::MetricProvider& provider,
                                            FrameSink* gap_sink = nullptr) noexcept;

    /// @brief Last publish fallback stamp in monotonic nanoseconds.
    [[nodiscard]] std::uint64_t last_publish_stamp_ns() const noexcept {
        return last_publish_stamp_ns_;
    }

    /// @brief Diagnostic rendering.
    [[nodiscard]] std::string to_string() const;

private:
    [[nodiscard]] core::Status publish_gaps(FrameSink* gap_sink, std::uint64_t fallback_start,
                                            std::uint64_t fallback_end) noexcept;

    MetricCatalog catalog_;
    std::uint64_t publish_interval_ns_{5'000'000'000ULL};
    std::uint64_t last_publish_stamp_ns_{0};
};

} // namespace nexigen::tools::bridge
