// nexigen::tools::probe::protocol — ProbeRequest (read-only query request).
#pragma once

#include "probe_request_kind.hpp"
#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief read-only query request.
struct ProbeRequest {
    std::uint64_t request_id = 0;                     ///< request_id.
    ProbeRequestKind kind = ProbeRequestKind::Status; ///< kind.
    std::uint16_t source_mask = 0;                    ///< source_mask.
    std::uint16_t limit = 0;                          ///< limit.
    std::uint64_t cursor = 0;                         ///< cursor.
    std::uint32_t schema_version = 1;                 ///< schema_version.
    char entity[64]{};                                ///< entity.
    char cgroup[128]{};                               ///< cgroup.
    char device[64]{};                                ///< device.
    char metric[48]{};                                ///< metric.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeRequest& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeRequest& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeRequest& value) noexcept;

} // namespace nexigen::tools::probe::protocol
