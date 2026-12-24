// nexigen::tools::probe::protocol — ProbeGapReason vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeGapReason shared protocol vocabulary.
enum class ProbeGapReason : std::uint8_t {
    BufferOverflow,    ///< buffer overflow.
    SourceUnavailable, ///< source unavailable.
    CounterReset,      ///< counter reset.
    Backpressure,      ///< backpressure.
    Resync,            ///< resync.
};

/// @brief Canonical name of a ProbeGapReason enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeGapReason value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeGapReason name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ProbeGapReason& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeGapReason value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeGapReason& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeGapReason`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeGapReason> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeGapReason value; ///< Enumerator.
        std::string_view name;                                 ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 5> entries{{
        {nexigen::tools::probe::protocol::ProbeGapReason::BufferOverflow, "BufferOverflow"},
        {nexigen::tools::probe::protocol::ProbeGapReason::SourceUnavailable, "SourceUnavailable"},
        {nexigen::tools::probe::protocol::ProbeGapReason::CounterReset, "CounterReset"},
        {nexigen::tools::probe::protocol::ProbeGapReason::Backpressure, "Backpressure"},
        {nexigen::tools::probe::protocol::ProbeGapReason::Resync, "Resync"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
