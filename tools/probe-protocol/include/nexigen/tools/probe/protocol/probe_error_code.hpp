// nexigen::tools::probe::protocol — ProbeErrorCode vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeErrorCode shared protocol vocabulary.
enum class ProbeErrorCode : std::uint8_t {
    Ok,              ///< success.
    InvalidRequest,  ///< invalid request.
    Unauthorized,    ///< unauthorized.
    VersionMismatch, ///< version mismatch.
    Unsupported,     ///< unsupported.
    Overloaded,      ///< overloaded.
    Unavailable,     ///< unavailable.
    InvalidPayload,  ///< invalid payload.
    InternalError,   ///< internal error.
};

/// @brief Canonical name of a ProbeErrorCode enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeErrorCode value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeErrorCode name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ProbeErrorCode& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeErrorCode value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeErrorCode& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeErrorCode`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeErrorCode> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeErrorCode value; ///< Enumerator.
        std::string_view name;                                 ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 9> entries{{
        {nexigen::tools::probe::protocol::ProbeErrorCode::Ok, "Ok"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::InvalidRequest, "InvalidRequest"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::Unauthorized, "Unauthorized"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::VersionMismatch, "VersionMismatch"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::Unsupported, "Unsupported"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::Overloaded, "Overloaded"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::Unavailable, "Unavailable"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::InvalidPayload, "InvalidPayload"},
        {nexigen::tools::probe::protocol::ProbeErrorCode::InternalError, "InternalError"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
