// nexigen::tools::probe::protocol — ProbeHealthStatus (probe health and client aggregate status).
#pragma once

#include "probe_lifecycle_state.hpp"
#include "probe_placement_status.hpp"
#include "probe_resource_limits_status.hpp"
#include "probe_source_health.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief probe health and client aggregate status.
struct ProbeHealthStatus {
    ProbeLifecycleState lifecycle = ProbeLifecycleState::Disabled; ///< lifecycle.
    std::uint8_t privileges_dropped = 0;                           ///< privileges_dropped.
    ProbePlacementStatus placement{};                              ///< placement.
    ProbeResourceLimitsStatus resources{};                         ///< resources.
    ProbeSourceHealth sources[5]{};                                ///< sources.
    std::uint32_t connected_clients = 0;                           ///< connected_clients.
    std::uint64_t client_batches_enqueued = 0;                     ///< client_batches_enqueued.
    std::uint64_t client_batches_sent = 0;                         ///< client_batches_sent.
    std::uint64_t client_batches_dropped = 0;                      ///< client_batches_dropped.
    std::uint64_t client_bytes_sent = 0;                           ///< client_bytes_sent.
    std::uint64_t client_bytes_dropped = 0;                        ///< client_bytes_dropped.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeHealthStatus& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeHealthStatus& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeHealthStatus& value) noexcept;

} // namespace nexigen::tools::probe::protocol
