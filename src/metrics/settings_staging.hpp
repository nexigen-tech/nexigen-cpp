// nexigen::metrics — module-private best-effort staging for the settings
// loader (ADR 0121). Never installed or included from a public header.
#pragma once

#include <chrono>
#include <cstdint>
#include <utility>
#include <vector>

#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/metrics/metrics_settings.hpp>

namespace nexigen::metrics::detail {

/// @brief Mutable best-effort staging committed to immutable metrics settings.
struct MetricsSettingsStaging {
    std::chrono::nanoseconds collect_interval{0};
    nexigen::runtime::CpuSet background_cpus{};
    std::uint32_t max_meters{16};
    std::uint32_t max_counters{64};
    std::uint32_t max_gauges{64};
    std::uint32_t max_states{16};
    std::uint32_t max_statistics{32};
    std::uint32_t max_explicit_histograms{16};
    std::uint32_t max_exponential_histograms{8};
    std::uint32_t max_observable_counters{64};
    bool publish_unchanged{true};
    Iceoryx2MetricSinkSettings iceoryx2{};
    JsonFileMetricSinkConfig file{};
    bool loaded{false};
    std::vector<core::SettingsDiagnostic> diagnostics{};

    [[nodiscard]] Settings commit() const {
        Settings out;
        out.options_.collect_interval_ = collect_interval;
        out.options_.background_cpus_ = background_cpus;
        out.options_.capacity_.max_meters_ = max_meters;
        out.options_.capacity_.max_counters_ = max_counters;
        out.options_.capacity_.max_gauges_ = max_gauges;
        out.options_.capacity_.max_states_ = max_states;
        out.options_.capacity_.max_statistics_ = max_statistics;
        out.options_.capacity_.max_explicit_histograms_ = max_explicit_histograms;
        out.options_.capacity_.max_exponential_histograms_ = max_exponential_histograms;
        out.options_.capacity_.max_observable_counters_ = max_observable_counters;
        out.options_.publish_unchanged_ = publish_unchanged;
        out.sinks_.iceoryx2_ = iceoryx2;
        out.sinks_.file_ = file;
        out.loaded_ = loaded;
        out.diagnostics_ = diagnostics;
        return out;
    }
};

} // namespace nexigen::metrics::detail
