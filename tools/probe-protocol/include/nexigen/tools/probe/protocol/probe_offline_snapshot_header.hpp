// nexigen::tools::probe::protocol — ProbeOfflineSnapshotHeader (64-byte offline snapshot file
// header).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief 64-byte offline snapshot file header.
struct ProbeOfflineSnapshotHeader {
    std::uint32_t magic = 0x5050584EU; ///< magic.
    std::uint16_t format_version = 1;  ///< format_version.
    std::uint16_t header_size = 64;    ///< header_size.
    std::uint32_t schema_version = 1;  ///< schema_version.
    std::uint32_t flags = 0;           ///< flags.
    std::int64_t created_mono_ns = 0;  ///< created_mono_ns.
    std::uint64_t created_utc_ns = 0;  ///< created_utc_ns.
    std::uint64_t record_count = 0;    ///< record_count.
    std::uint64_t payload_bytes = 0;   ///< payload_bytes.
    std::uint64_t max_bytes = 0;       ///< max_bytes.
    std::uint32_t header_crc32c = 0;   ///< header_crc32c.
    std::uint8_t reserved[4]{};        ///< reserved.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeOfflineSnapshotHeader) == 64,
              "ProbeOfflineSnapshotHeader layout size must stay 64 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeOfflineSnapshotHeader& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeOfflineSnapshotHeader& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeOfflineSnapshotHeader& value) noexcept;

} // namespace nexigen::tools::probe::protocol
