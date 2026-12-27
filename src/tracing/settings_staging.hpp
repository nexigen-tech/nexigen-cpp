// nexigen::tracing — module-private best-effort staging for the settings
// loader (ADR 0121). Never installed or included from a public header.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::tracing::detail {

/// @brief Mutable best-effort staging committed to immutable tracing settings.
struct TracingSettingsStaging {
    nexigen::runtime::CpuSet background_cpus{};
    std::uint32_t max_tracers{16};
    std::uint64_t max_spans_per_window{0};
    std::uint64_t window_ns{0};
    std::uint32_t worker_poll_interval_us{nexigen::runtime::WorkerTuning::default_poll_interval_us};
    Iceoryx2TraceSinkSettings iceoryx2{};
    JsonFileTraceSinkConfig file{};
    bool loaded{false};
    std::vector<core::SettingsDiagnostic> diagnostics{};

    [[nodiscard]] Settings commit() const {
        Settings out;
        out.options_.background_cpus_ = background_cpus;
        out.options_.max_tracers_ = max_tracers;
        out.options_.max_spans_per_window_ = max_spans_per_window;
        out.options_.window_ns_ = window_ns;
        out.options_.worker_poll_interval_us_ = worker_poll_interval_us;
        out.sinks_.iceoryx2_ = iceoryx2;
        out.sinks_.file_ = file;
        out.loaded_ = loaded;
        out.diagnostics_ = diagnostics;
        return out;
    }
};

} // namespace nexigen::tracing::detail
