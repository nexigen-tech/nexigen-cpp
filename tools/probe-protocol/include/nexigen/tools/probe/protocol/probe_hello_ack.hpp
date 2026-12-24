// nexigen::tools::probe::protocol — ProbeHelloAck (server handshake acknowledgement).
#pragma once

#include "probe_protocol_version.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief server handshake acknowledgement.
struct ProbeHelloAck {
    ProbeProtocolVersion version{};            ///< version.
    std::uint64_t instance_id = 0;             ///< instance_id.
    std::uint64_t session_id = 0;              ///< session_id.
    std::uint16_t supported_source_mask = 0;   ///< supported_source_mask.
    std::uint32_t max_payload_bytes = 0;       ///< max_payload_bytes.
    std::uint16_t max_queued_batches = 0;      ///< max_queued_batches.
    std::uint16_t max_points_per_envelope = 0; ///< max_points_per_envelope.
    std::uint16_t max_series_per_batch = 0;    ///< max_series_per_batch.
    std::uint32_t sampling_interval_ms = 1000; ///< sampling_interval_ms.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeHelloAck& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeHelloAck& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeHelloAck& value) noexcept;

} // namespace nexigen::tools::probe::protocol
