// nexigen::tools::probe::protocol — ProbeSourceHealth (per-source health counters).
#pragma once

#include "probe_degradation_reason.hpp"
#include "probe_source_kind.hpp"
#include "probe_source_state.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief per-source health counters.
struct ProbeSourceHealth {
    ProbeSourceKind source = ProbeSourceKind::Pmu;                ///< source.
    ProbeSourceState state = ProbeSourceState::Disabled;          ///< state.
    ProbeDegradationReason reason = ProbeDegradationReason::None; ///< reason.
    std::uint64_t samples_total = 0;                              ///< samples_total.
    std::uint64_t drops_total = 0;                                ///< drops_total.
    std::uint64_t gaps_total = 0;                                 ///< gaps_total.
    std::uint64_t collection_errors_total = 0;                    ///< collection_errors_total.
    std::uint64_t latest_values_dropped_total = 0;                ///< latest_values_dropped_total.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSourceHealth& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeSourceHealth& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeSourceHealth& value) noexcept;

} // namespace nexigen::tools::probe::protocol
