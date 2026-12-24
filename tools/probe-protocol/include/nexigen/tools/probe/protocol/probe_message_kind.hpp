// nexigen::tools::probe::protocol — ProbeMessageKind vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeMessageKind shared protocol vocabulary.
enum class ProbeMessageKind : std::uint8_t {
    Hello,    ///< client handshake.
    HelloAck, ///< server handshake ack.
    Request,  ///< query request.
    Response, ///< query response.
    Batch,    ///< series batch.
    Gap,      ///< gap marker.
    Health,   ///< health update.
    Bye,      ///< close.
};

/// @brief Canonical name of a ProbeMessageKind enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeMessageKind value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeMessageKind name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ProbeMessageKind& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeMessageKind value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeMessageKind& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeMessageKind`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeMessageKind> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeMessageKind value; ///< Enumerator.
        std::string_view name;                                   ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 8> entries{{
        {nexigen::tools::probe::protocol::ProbeMessageKind::Hello, "Hello"},
        {nexigen::tools::probe::protocol::ProbeMessageKind::HelloAck, "HelloAck"},
        {nexigen::tools::probe::protocol::ProbeMessageKind::Request, "Request"},
        {nexigen::tools::probe::protocol::ProbeMessageKind::Response, "Response"},
        {nexigen::tools::probe::protocol::ProbeMessageKind::Batch, "Batch"},
        {nexigen::tools::probe::protocol::ProbeMessageKind::Gap, "Gap"},
        {nexigen::tools::probe::protocol::ProbeMessageKind::Health, "Health"},
        {nexigen::tools::probe::protocol::ProbeMessageKind::Bye, "Bye"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
