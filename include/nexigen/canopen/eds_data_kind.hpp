// nexigen::canopen — CiA 301 data-kind vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::canopen {

/// @brief Kind of a CiA 301 data type.
enum class EdsDataKind : std::uint8_t {
    Boolean,  ///< BOOLEAN.
    Integer,  ///< Signed integer.
    Unsigned, ///< Unsigned integer.
    Real,     ///< REAL32/REAL64.
    String,   ///< VISIBLE/OCTET/UNICODE string.
    Time,     ///< TIME_OF_DAY/TIME_DIFFERENCE.
    Domain,   ///< DOMAIN.
    Unknown,  ///< Missing or unrecognised.
};

} // namespace nexigen::canopen

namespace nexigen::core {

/// @brief Vocabulary table for `EdsDataKind`.
template <> struct EnumTraits<nexigen::canopen::EdsDataKind> {
    /// @brief One value/name row.
    struct Entry {
        nexigen::canopen::EdsDataKind value; ///< Enumerator.
        std::string_view name;               ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 8> entries{{
        {nexigen::canopen::EdsDataKind::Boolean, "Boolean"},
        {nexigen::canopen::EdsDataKind::Integer, "Integer"},
        {nexigen::canopen::EdsDataKind::Unsigned, "Unsigned"},
        {nexigen::canopen::EdsDataKind::Real, "Real"},
        {nexigen::canopen::EdsDataKind::String, "String"},
        {nexigen::canopen::EdsDataKind::Time, "Time"},
        {nexigen::canopen::EdsDataKind::Domain, "Domain"},
        {nexigen::canopen::EdsDataKind::Unknown, "Unknown"},
    }};
};

} // namespace nexigen::core

namespace nexigen::canopen {

/// @brief Canonical name of a data kind.
[[nodiscard]] constexpr std::string_view to_string(EdsDataKind value) noexcept {
    return core::enum_name(value);
}
/// @brief Parse a data kind.
[[nodiscard]] constexpr bool from_string(std::string_view name, EdsDataKind& out) noexcept {
    return core::enum_value(name, out);
}
/// @brief Write a data kind as JSON.
void to_json(nlohmann::json& j, const EdsDataKind value);
/// @brief Read a data kind without throwing.
void from_json(const nlohmann::json& j, EdsDataKind& value) noexcept;

} // namespace nexigen::canopen

// nexigen::canopen — CiA 301 data-type descriptor.

namespace nexigen::canopen {

/// @brief One CiA 301 data type descriptor.
struct EdsDataTypeInfo {
    std::uint16_t code{0};                  ///< EDS data type code.
    std::string_view name{};                ///< Canonical name.
    std::uint8_t bits{0};                   ///< Bit width; zero for variable-length strings.
    EdsDataKind kind{EdsDataKind::Unknown}; ///< Interpretation.
    bool signed_value{false};               ///< Signed integer.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line data-type summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("EdsDataTypeInfo(code=0x{:04x}, name={}, bits={}, kind={})", code, name,
                           bits, nexigen::canopen::to_string(kind));
    }
};

/// @brief Free helper mirroring `EdsDataTypeInfo::to_string`.
[[nodiscard]] inline std::string to_string(const EdsDataTypeInfo& info) {
    return info.to_string();
}

/// @brief Resolve a CiA 301 data type code.
/// @param code EDS data type code.
/// @return Descriptor; an unknown code returns the `Unknown` entry.
[[nodiscard]] const EdsDataTypeInfo& eds_data_type(std::uint16_t code) noexcept;

} // namespace nexigen::canopen
