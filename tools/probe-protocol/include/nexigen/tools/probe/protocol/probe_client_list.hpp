// nexigen::tools::probe::protocol — ProbeClientList (bounded client list response).
#pragma once

#include "probe_client_status.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief bounded client list response.
struct ProbeClientList {
    std::uint32_t schema_version = 1;  ///< schema_version.
    std::uint16_t count = 0;           ///< count.
    std::uint16_t self_index = 65535;  ///< self_index.
    std::uint32_t reserved = 0;        ///< reserved.
    std::uint32_t connected_total = 0; ///< connected_total.
    ProbeClientStatus clients[16]{};   ///< clients.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeClientList) == 2832, "ProbeClientList layout size must stay 2832 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeClientList& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeClientList& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeClientList& value) noexcept;

} // namespace nexigen::tools::probe::protocol
