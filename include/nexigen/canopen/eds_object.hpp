// nexigen::canopen — one CiA 306 object dictionary entry.
#pragma once

#include <cstdint>
#include <array>
#include <string_view>
#include <nlohmann/json_fwd.hpp>
#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <format>
#include <string>

#include <nexigen/canopen/eds_access.hpp>
#include <nexigen/canopen/eds_numeric.hpp>

// nexigen::canopen — CiA 306 object type.

namespace nexigen::canopen {

/// @brief CiA 306 object type.
enum class EdsObjectType : std::uint8_t {
    Var,     ///< Single variable.
    Array,   ///< Array object.
    Record,  ///< Record object.
    Unknown, ///< Missing/unrecognised.
};

} // namespace nexigen::canopen

namespace nexigen::core {

/// @brief Vocabulary table for `EdsObjectType`.
template <> struct EnumTraits<nexigen::canopen::EdsObjectType> {
    /// @brief One value/name row.
    struct Entry {
        nexigen::canopen::EdsObjectType value; ///< Enumerator.
        std::string_view name;                 ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 4> entries{{
        {nexigen::canopen::EdsObjectType::Var, "Var"},
        {nexigen::canopen::EdsObjectType::Array, "Array"},
        {nexigen::canopen::EdsObjectType::Record, "Record"},
        {nexigen::canopen::EdsObjectType::Unknown, "Unknown"},
    }};
};

} // namespace nexigen::core

namespace nexigen::canopen {

/// @brief Canonical name of an EDS object type.
[[nodiscard]] constexpr std::string_view to_string(EdsObjectType value) noexcept {
    return core::enum_name(value);
}
/// @brief Parse an EDS object type.
[[nodiscard]] constexpr bool from_string(std::string_view name, EdsObjectType& out) noexcept {
    return core::enum_value(name, out);
}
/// @brief Write an EDS object type as JSON.
void to_json(nlohmann::json& j, const EdsObjectType value);
/// @brief Read an EDS object type without throwing.
void from_json(const nlohmann::json& j, EdsObjectType& value) noexcept;

} // namespace nexigen::canopen

namespace nexigen::canopen {

/// @brief One object dictionary entry.
struct EdsObject {
    std::uint16_t index{0};                     ///< Object index.
    std::uint8_t subindex{0};                   ///< Subindex.
    std::string name{};                         ///< Parameter name.
    EdsObjectType type{EdsObjectType::Unknown}; ///< Object type.
    std::uint16_t data_type{0};                 ///< CiA 301 data type code.
    EdsAccess access{EdsAccess::Unknown};       ///< Access type.
    bool pdo_mappable{false};                   ///< `PDOMapping=1`.
    bool has_default{false};                    ///< Numeric default value present.
    EdsNumeric default_value{};                 ///< Numeric default.
    bool has_cob_id{false};                     ///< `COB-ID` key present.
    EdsNumeric cob_id{};                        ///< COB-ID value.
    std::uint16_t sub_number{0};                ///< Declared subobject count.
    std::uint16_t compact_sub_obj{0};           ///< `CompactSubObj` count.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line object summary.
    [[nodiscard]] std::string to_string() const {
        return std::format(
            "EdsObject(index=0x{:04x}, sub={}, name={}, type={}, data_type=0x{:04x})", index,
            subindex, name, nexigen::canopen::to_string(type), data_type);
    }
};

/// @brief Free helper mirroring `EdsObject::to_string`.
[[nodiscard]] inline std::string to_string(const EdsObject& object) {
    return object.to_string();
}

} // namespace nexigen::canopen
