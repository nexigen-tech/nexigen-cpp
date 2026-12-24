// nexigen::tools::probe::protocol — ProbeRequestKind vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeRequestKind shared protocol vocabulary.
enum class ProbeRequestKind : std::uint8_t {
    Status,      ///< health status.
    Subscribe,   ///< read-only subscription.
    Resync,      ///< bounded resync.
    Bye,         ///< disconnect.
    ListMetrics, ///< metric catalog.
    ListClients, ///< client list.
    QueryValues, ///< latest values page.
};

/// @brief Canonical name of a ProbeRequestKind enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeRequestKind value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeRequestKind name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ProbeRequestKind& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeRequestKind value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeRequestKind& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeRequestKind`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeRequestKind> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeRequestKind value; ///< Enumerator.
        std::string_view name;                                   ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 7> entries{{
        {nexigen::tools::probe::protocol::ProbeRequestKind::Status, "Status"},
        {nexigen::tools::probe::protocol::ProbeRequestKind::Subscribe, "Subscribe"},
        {nexigen::tools::probe::protocol::ProbeRequestKind::Resync, "Resync"},
        {nexigen::tools::probe::protocol::ProbeRequestKind::Bye, "Bye"},
        {nexigen::tools::probe::protocol::ProbeRequestKind::ListMetrics, "ListMetrics"},
        {nexigen::tools::probe::protocol::ProbeRequestKind::ListClients, "ListClients"},
        {nexigen::tools::probe::protocol::ProbeRequestKind::QueryValues, "QueryValues"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
