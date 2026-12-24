// nexigen::tools::probe::protocol — ProbeValueSnapshot (bounded paged latest-values snapshot).
#pragma once

#include "probe_metric_value.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief bounded paged latest-values snapshot.
struct ProbeValueSnapshot {
    std::uint32_t schema_version = 1; ///< schema_version.
    std::uint16_t count = 0;          ///< count.
    std::uint16_t flags = 0;          ///< flags.
    std::uint64_t next_cursor = 0;    ///< next_cursor.
    std::uint64_t total_matched = 0;  ///< total_matched.
    ProbeMetricValue entries[64]{};   ///< entries.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeValueSnapshot) == 23064,
              "ProbeValueSnapshot layout size must stay 23064 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeValueSnapshot& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeValueSnapshot& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeValueSnapshot& value) noexcept;

} // namespace nexigen::tools::probe::protocol
