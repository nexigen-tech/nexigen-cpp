// nexigen::tools::probe::protocol — ProbeFrameHeader (fixed 32-byte little-endian frame header).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief fixed 32-byte little-endian frame header.
struct ProbeFrameHeader {
    std::uint32_t magic = 0x3150584EU; ///< magic.
    std::uint16_t kind = 0;            ///< kind.
    std::uint16_t flags = 0;           ///< flags.
    std::uint32_t schema_version = 1;  ///< schema_version.
    std::uint32_t payload_size = 0;    ///< payload_size.
    std::uint64_t sequence = 0;        ///< sequence.
    std::uint64_t request_id = 0;      ///< request_id.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeFrameHeader) == 32, "ProbeFrameHeader layout size must stay 32 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeFrameHeader& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeFrameHeader& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeFrameHeader& value) noexcept;

} // namespace nexigen::tools::probe::protocol
