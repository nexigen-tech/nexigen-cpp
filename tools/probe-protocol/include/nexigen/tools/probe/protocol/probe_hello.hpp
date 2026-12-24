// nexigen::tools::probe::protocol — ProbeHello (client handshake message).
#pragma once

#include "probe_protocol_version.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief client handshake message.
struct ProbeHello {
    ProbeProtocolVersion version{}; ///< version.
    char client_id[64]{};           ///< client_id.
    std::uint64_t nonce = 0;        ///< nonce.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeHello& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeHello& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeHello& value) noexcept;

} // namespace nexigen::tools::probe::protocol
