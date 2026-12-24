// nexigen::tools::probe::protocol — ProbeProtocolVersion (major/minor protocol version).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief major/minor protocol version.
struct ProbeProtocolVersion {
    std::uint16_t major = 1; ///< major.
    std::uint16_t minor = 0; ///< minor.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeProtocolVersion& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeProtocolVersion& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeProtocolVersion& value) noexcept;

} // namespace nexigen::tools::probe::protocol
