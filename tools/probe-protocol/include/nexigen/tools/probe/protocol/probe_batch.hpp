// nexigen::tools::probe::protocol — ProbeBatch (bounded streaming batch).
#pragma once

#include "probe_series_envelope.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief bounded streaming batch.
struct ProbeBatch {
    std::uint32_t schema_version = 1; ///< schema_version.
    std::uint16_t series_count = 0;   ///< series_count.
    std::uint16_t flags = 0;          ///< flags.
    std::uint64_t batch_seq = 0;      ///< batch_seq.
    ProbeSeriesEnvelope series[8]{};  ///< series.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeBatch) == 17104, "ProbeBatch layout size must stay 17104 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeBatch& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeBatch& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeBatch& value) noexcept;

} // namespace nexigen::tools::probe::protocol
