// nexigen::observe — one admitted metric series view.
#pragma once

#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

namespace nexigen::observe {

/// @brief One admitted metric series tracked by the live model.
struct LiveSeriesView {
    std::uint32_t id{0};                             ///< Ring series id.
    std::string key{};                               ///< Canonical identity key.
    std::string meter{};                             ///< Meter name.
    std::string metric{};                            ///< Metric name.
    std::string unit{};                              ///< Unit name.
    std::string app_id{};                            ///< Publisher app id.
    std::string kind{};                              ///< MetricKind name.
    std::string labels_text{};                       ///< Bounded labels diagnostic text.
    nlohmann::json labels = nlohmann::json::array(); ///< Bounded labels array.
    std::string state{"fresh"};                      ///< fresh/stale/absent/unavailable/gap.
    std::uint64_t last_update_mono_ns{0};            ///< Last frame timestamp.
    std::int64_t last_update_utc_ns{INT64_MIN};      ///< Nullable UTC.
    double last_value{0.0};                          ///< Last scalar/last_value.
    bool has_statistics{false};                      ///< DescriptiveStatistics payload.
    double min_value{0.0};                           ///< Window min.
    double max_value{0.0};                           ///< Window max.
    double mean{0.0};                                ///< Window mean.
    double stddev{0.0};                              ///< Window stddev.
    std::uint64_t count{0};                          ///< Window count.
};

} // namespace nexigen::observe
