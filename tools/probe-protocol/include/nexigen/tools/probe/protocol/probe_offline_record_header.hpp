// nexigen::tools::probe::protocol — ProbeOfflineRecordHeader (16-byte offline snapshot record
// header).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief 16-byte offline snapshot record header.
struct ProbeOfflineRecordHeader {
    std::uint16_t record_type = 0;    ///< record_type.
    std::uint16_t flags = 0;          ///< flags.
    std::uint32_t payload_size = 0;   ///< payload_size.
    std::uint32_t payload_crc32c = 0; ///< payload_crc32c.
    std::uint32_t sequence = 0;       ///< sequence.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeOfflineRecordHeader) == 16,
              "ProbeOfflineRecordHeader layout size must stay 16 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeOfflineRecordHeader& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeOfflineRecordHeader& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeOfflineRecordHeader& value) noexcept;

} // namespace nexigen::tools::probe::protocol
