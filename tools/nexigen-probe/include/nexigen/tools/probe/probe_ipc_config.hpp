// nexigen::tools::probe — ProbeIpcConfig (restricted local IPC endpoint configuration).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace nexigen::tools::probe {

/// @brief restricted local IPC endpoint configuration.
struct ProbeIpcConfig {
    bool enabled = true;                                       ///< enabled.
    std::string socket_path = "/run/nexigen-probe/probe.sock"; ///< socket_path.
    std::uint32_t client_group = 0U;                           ///< client_group.
    std::vector<std::uint32_t> allowed_peer_uids{};            ///< allowed_peer_uids.
    std::string auth_token_file{};                             ///< auth_token_file.
    std::uint32_t max_payload_bytes = 32768U;                  ///< max_payload_bytes.
    std::uint32_t max_queued_batches = 32U;                    ///< max_queued_batches.
    std::uint32_t max_clients = 4U;                            ///< max_clients.
    std::uint32_t max_points_per_envelope = 64U;               ///< max_points_per_envelope.
    std::uint32_t max_series_per_batch = 8U;                   ///< max_series_per_batch.
    std::uint32_t handshake_timeout_ms = 2000U;                ///< handshake_timeout_ms.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeIpcConfig& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeIpcConfig& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeIpcConfig& value) noexcept;

} // namespace nexigen::tools::probe
