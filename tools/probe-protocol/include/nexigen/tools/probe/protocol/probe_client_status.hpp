// nexigen::tools::probe::protocol — ProbeClientStatus (authenticated client session status).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief authenticated client session status.
struct ProbeClientStatus {
    char client_id[64]{};                 ///< client_id.
    std::uint32_t peer_pid = 0;           ///< peer_pid.
    std::uint32_t peer_uid = 0;           ///< peer_uid.
    std::uint32_t peer_gid = 0;           ///< peer_gid.
    std::uint32_t flags = 0;              ///< flags.
    std::uint16_t source_mask = 0;        ///< source_mask.
    std::uint16_t queue_depth = 0;        ///< queue_depth.
    std::uint16_t queue_capacity = 0;     ///< queue_capacity.
    std::uint16_t reserved = 0;           ///< reserved.
    std::uint64_t connected_since_ns = 0; ///< connected_since_ns.
    std::uint64_t last_activity_ns = 0;   ///< last_activity_ns.
    std::uint64_t last_send_ns = 0;       ///< last_send_ns.
    std::uint64_t batches_enqueued = 0;   ///< batches_enqueued.
    std::uint64_t batches_sent = 0;       ///< batches_sent.
    std::uint64_t batches_dropped = 0;    ///< batches_dropped.
    std::uint64_t bytes_enqueued = 0;     ///< bytes_enqueued.
    std::uint64_t bytes_sent = 0;         ///< bytes_sent.
    std::uint64_t bytes_dropped = 0;      ///< bytes_dropped.
    std::uint64_t gaps_sent = 0;          ///< gaps_sent.
    std::uint64_t resyncs = 0;            ///< resyncs.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeClientStatus) == 176,
              "ProbeClientStatus layout size must stay 176 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeClientStatus& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeClientStatus& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeClientStatus& value) noexcept;

} // namespace nexigen::tools::probe::protocol
