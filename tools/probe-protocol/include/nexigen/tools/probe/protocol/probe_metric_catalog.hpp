// nexigen::tools::probe::protocol — ProbeMetricCatalog (bounded metric catalog response).
#pragma once

#include "probe_degradation_reason.hpp"
#include "probe_metric_catalog_entry.hpp"
#include "probe_source_state.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief bounded metric catalog response.
struct ProbeMetricCatalog {
    std::uint32_t schema_version = 1;           ///< schema_version.
    std::uint16_t total = 0;                    ///< total.
    std::uint16_t count = 0;                    ///< count.
    ProbeSourceState source_states[5]{};        ///< source_states.
    ProbeDegradationReason source_reasons[5]{}; ///< source_reasons.
    std::uint8_t reserved[6]{};                 ///< reserved.
    ProbeMetricCatalogEntry entries[64]{};      ///< entries.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeMetricCatalog) == 4632,
              "ProbeMetricCatalog layout size must stay 4632 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeMetricCatalog& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeMetricCatalog& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeMetricCatalog& value) noexcept;

} // namespace nexigen::tools::probe::protocol
