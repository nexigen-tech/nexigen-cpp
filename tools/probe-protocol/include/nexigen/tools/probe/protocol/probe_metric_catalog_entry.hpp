// nexigen::tools::probe::protocol — ProbeMetricCatalogEntry (fixed metric catalog descriptor).
#pragma once

#include "probe_source_kind.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief fixed metric catalog descriptor.
struct ProbeMetricCatalogEntry {
    ProbeSourceKind source = ProbeSourceKind::Pmu; ///< source.
    std::uint8_t flags = 0;                        ///< flags.
    std::uint16_t scope_bits = 0;                  ///< scope_bits.
    std::uint32_t reserved = 0;                    ///< reserved.
    char metric[48]{};                             ///< metric.
    char unit[16]{};                               ///< unit.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeMetricCatalogEntry) == 72,
              "ProbeMetricCatalogEntry layout size must stay 72 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeMetricCatalogEntry& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeMetricCatalogEntry& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeMetricCatalogEntry& value) noexcept;

} // namespace nexigen::tools::probe::protocol
