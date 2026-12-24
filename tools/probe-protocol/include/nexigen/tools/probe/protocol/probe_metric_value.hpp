// nexigen::tools::probe::protocol — ProbeMetricValue (latest cached metric value).
#pragma once

#include "probe_gap_reason.hpp"
#include "probe_series_labels.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief latest cached metric value.
struct ProbeMetricValue {
    ProbeSeriesLabels labels{};                                 ///< labels.
    std::int64_t t_mono_ns = 0;                                 ///< t_mono_ns.
    std::uint64_t t_utc_ns = 0;                                 ///< t_utc_ns.
    double value = 0.0;                                         ///< value.
    std::uint8_t flags = 0;                                     ///< flags.
    ProbeGapReason gap_reason = ProbeGapReason::BufferOverflow; ///< gap_reason.
    std::uint8_t reserved[6]{};                                 ///< reserved.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeMetricValue) == 360, "ProbeMetricValue layout size must stay 360 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeMetricValue& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeMetricValue& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeMetricValue& value) noexcept;

} // namespace nexigen::tools::probe::protocol
