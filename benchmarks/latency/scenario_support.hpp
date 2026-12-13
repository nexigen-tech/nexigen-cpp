// nexigen latency benchmark — shared measurement scaffolding.
//
// Internal to the opt-in benchmark tree (never installed). The helpers keep the
// scenarios within the CCN budget and make the warmup/repeat policy identical
// for all five rows (change latency-baseline, design D5).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "scenarios.hpp"
#include "stats.hpp"

namespace nexigen::latency {

/// @brief Untimed iterations that must precede one measured repeat.
[[nodiscard]] inline std::size_t warmup_samples(const RunConfig& config) noexcept {
    const double raw = config.warmup_fraction * static_cast<double>(config.samples);
    if (!(raw > 0.0)) {
        return 0;
    }
    return static_cast<std::size_t>(std::ceil(raw));
}

/// @brief Run every repeat through `repeat` and record its percentiles.
///
/// @param config Measurement parameters.
/// @param stats Receives one value per repeat in every percentile array.
/// @param repeat Invoked as `repeat(warmup, samples, measured)`; fills the last
///        `measured` entries and returns `false` when the repeat failed.
/// @return Success, or the failure reason.
template <class Repeat>
[[nodiscard]] ScenarioOutcome collect_repeats(const RunConfig& config, ScenarioStats& stats,
                                              Repeat&& repeat) {
    if (config.samples == 0U || config.repeats == 0U) {
        return {false, "samples and repeats must be positive"};
    }
    const std::size_t warmup = warmup_samples(config);
    SampleBuffer buffer(config.samples);
    stats.p50.reserve(config.repeats);
    stats.p99.reserve(config.repeats);
    stats.p99_9.reserve(config.repeats);
    stats.max.reserve(config.repeats);
    for (std::size_t repeat_index = 0; repeat_index < config.repeats; ++repeat_index) {
        if (!repeat(warmup, buffer.data(), config.samples)) {
            return {false, "repeat " + std::to_string(repeat_index) + " failed"};
        }
        const std::span<const std::uint64_t> samples = buffer.view();
        stats.p50.push_back(percentile(samples, 0.5));
        stats.p99.push_back(percentile(samples, 0.99));
        stats.p99_9.push_back(percentile(samples, 0.999));
        stats.max.push_back(*std::max_element(samples.begin(), samples.end()));
    }
    return {true, {}};
}

} // namespace nexigen::latency
