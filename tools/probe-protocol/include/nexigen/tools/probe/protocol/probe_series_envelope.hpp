// nexigen::tools::probe::protocol — ProbeSeriesEnvelope (bounded series envelope).
#pragma once

#include "probe_gap_marker.hpp"
#include "probe_series_labels.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief bounded series envelope.
struct ProbeSeriesEnvelope {
    std::uint32_t schema_version = 1; ///< schema_version.
    std::uint16_t point_count = 0;    ///< point_count.
    std::uint16_t gap_count = 0;      ///< gap_count.
    ProbeSeriesLabels labels{};       ///< labels.
    std::int64_t t_mono_ns[64]{};     ///< t_mono_ns.
    std::uint64_t t_utc_ns[64]{};     ///< t_utc_ns.
    std::uint64_t utc_valid_bits = 0; ///< utc_valid_bits.
    double values[64]{};              ///< values.
    ProbeGapMarker gaps[8]{};         ///< gaps.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeSeriesEnvelope) == 2136,
              "ProbeSeriesEnvelope layout size must stay 2136 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSeriesEnvelope& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeSeriesEnvelope& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeSeriesEnvelope& value) noexcept;

} // namespace nexigen::tools::probe::protocol
