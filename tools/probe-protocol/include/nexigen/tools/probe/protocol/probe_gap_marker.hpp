// nexigen::tools::probe::protocol — ProbeGapMarker (explicit gap marker).
#pragma once

#include "probe_gap_reason.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief explicit gap marker.
struct ProbeGapMarker {
    std::int64_t start_mono_ns = 0;                         ///< start_mono_ns.
    std::int64_t end_mono_ns = 0;                           ///< end_mono_ns.
    std::uint64_t lost_count = 0;                           ///< lost_count.
    ProbeGapReason reason = ProbeGapReason::BufferOverflow; ///< reason.
    std::uint8_t reserved[7]{};                             ///< reserved.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeGapMarker) == 32, "ProbeGapMarker layout size must stay 32 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeGapMarker& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeGapMarker& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeGapMarker& value) noexcept;

} // namespace nexigen::tools::probe::protocol
