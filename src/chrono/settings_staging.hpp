// nexigen::chrono — module-private best-effort staging for the settings
// loader (ADR 0121). Never installed or included from a public header.
#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/chrono/settings.hpp>

namespace nexigen::chrono::detail {

/// @brief Mutable best-effort staging committed to immutable chrono settings.
struct ChronoSettingsStaging {
    std::chrono::nanoseconds collect_interval{0};
    nexigen::runtime::ThreadSpec worker_thread{};
    ProviderKind kind{ProviderKind::daemon};
    std::string segment_name{"/nexigen-timebase"};
    std::vector<std::uint16_t> required_domains{};
    std::chrono::nanoseconds stale_after{std::chrono::seconds{1}};
    std::chrono::nanoseconds holdover{std::chrono::seconds{2}};
    bool loaded{false};
    std::vector<core::SettingsDiagnostic> diagnostics{};

    [[nodiscard]] Settings commit() const {
        Settings out;
        out.options_.collect_interval_ = collect_interval;
        out.options_.worker_thread_ = worker_thread;
        out.options_.kind_ = kind;
        out.segment_name_ = segment_name;
        out.required_domains_ = required_domains;
        out.stale_after_ = stale_after;
        out.holdover_ = holdover;
        out.loaded_ = loaded;
        out.diagnostics_ = diagnostics;
        return out;
    }
};

} // namespace nexigen::chrono::detail
