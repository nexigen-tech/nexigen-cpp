// nexigen::observe — overview source summary entry (read-only).
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief One read-only source state row in the overview `sources` summary.
struct SourceSummary {
    std::string
        id{}; ///< Source id (EM, PHM, SM, Recorder, Metrics, TimeBase, HostL1, Bridge, Probe).
    std::string state{"unavailable"}; ///< fresh/stale/absent/unavailable/degraded/conflict/offline.
    bool fresh{false};                ///< Whether the source is fresh.
    std::uint64_t last_update_mono_ns{0};       ///< Last update monotonic timestamp.
    std::int64_t last_update_utc_ns{INT64_MIN}; ///< Nullable UTC timestamp.
    std::uint64_t age_ns{0};                    ///< Server-computed age.
    std::uint64_t ttl_ns{0};                    ///< Freshness TTL.
    std::string degradation{};                  ///< Optional degradation reason.
    bool read_only{true};                       ///< Always true; no control fields.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const SourceSummary& summary) {
    return summary.to_string();
}

/// @brief Serialize a source summary entry.
void to_json(nlohmann::json& j, const SourceSummary& summary);
/// @brief Parse a source summary entry without throwing.
void from_json(const nlohmann::json& j, SourceSummary& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::SourceSummary> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::SourceSummary& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
