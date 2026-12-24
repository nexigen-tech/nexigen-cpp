// nexigen::tools::probe::protocol — ProbeResponse (correlated query response header).
#pragma once

#include "probe_error_code.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief correlated query response header.
struct ProbeResponse {
    std::uint64_t request_id = 0;              ///< request_id.
    ProbeErrorCode error = ProbeErrorCode::Ok; ///< error.
    std::uint16_t flags = 0;                   ///< flags.
    std::uint16_t reserved = 0;                ///< reserved.
    std::uint32_t payload_size = 0;            ///< payload_size.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeResponse& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeResponse& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeResponse& value) noexcept;

} // namespace nexigen::tools::probe::protocol
