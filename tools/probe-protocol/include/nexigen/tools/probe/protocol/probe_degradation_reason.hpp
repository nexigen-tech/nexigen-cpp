// nexigen::tools::probe::protocol — ProbeDegradationReason vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeDegradationReason shared protocol vocabulary.
enum class ProbeDegradationReason : std::uint8_t {
    None,              ///< no degradation.
    DisabledByConfig,  ///< disabled by configuration.
    CapabilityMissing, ///< required capability missing.
    PermissionDenied,  ///< permission denied.
    HardwareMissing,   ///< hardware missing.
    KernelUnsupported, ///< kernel unsupported.
    ResourceExhausted, ///< resource exhausted.
    InternalError,     ///< internal error.
};

/// @brief Canonical name of a ProbeDegradationReason enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeDegradationReason value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeDegradationReason name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name,
                                         ProbeDegradationReason& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeDegradationReason value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeDegradationReason& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeDegradationReason`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeDegradationReason> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeDegradationReason value; ///< Enumerator.
        std::string_view name;                                         ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 8> entries{{
        {nexigen::tools::probe::protocol::ProbeDegradationReason::None, "None"},
        {nexigen::tools::probe::protocol::ProbeDegradationReason::DisabledByConfig,
         "DisabledByConfig"},
        {nexigen::tools::probe::protocol::ProbeDegradationReason::CapabilityMissing,
         "CapabilityMissing"},
        {nexigen::tools::probe::protocol::ProbeDegradationReason::PermissionDenied,
         "PermissionDenied"},
        {nexigen::tools::probe::protocol::ProbeDegradationReason::HardwareMissing,
         "HardwareMissing"},
        {nexigen::tools::probe::protocol::ProbeDegradationReason::KernelUnsupported,
         "KernelUnsupported"},
        {nexigen::tools::probe::protocol::ProbeDegradationReason::ResourceExhausted,
         "ResourceExhausted"},
        {nexigen::tools::probe::protocol::ProbeDegradationReason::InternalError, "InternalError"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
