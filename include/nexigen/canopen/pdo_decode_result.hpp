// nexigen::canopen — PDO decode result.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>
#include <nexigen/canopen/eds_data_kind.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::canopen {

/// @brief Outcome of unpacking one PDO.
enum class PdoDecodeStatus : std::uint8_t {
    Invalid,       ///< Not a PDO payload.
    Ok,            ///< Fully decoded.
    Partial,       ///< Payload ended before the mapping.
    UnknownObject, ///< Mapping references an object absent from the dictionary.
};

} // namespace nexigen::canopen

namespace nexigen::core {

/// @brief Vocabulary table for `PdoDecodeStatus`.
template <> struct EnumTraits<nexigen::canopen::PdoDecodeStatus> {
    /// @brief One value/name row.
    struct Entry {
        nexigen::canopen::PdoDecodeStatus value; ///< Enumerator.
        std::string_view name;                   ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 4> entries{{
        {nexigen::canopen::PdoDecodeStatus::Invalid, "Invalid"},
        {nexigen::canopen::PdoDecodeStatus::Ok, "Ok"},
        {nexigen::canopen::PdoDecodeStatus::Partial, "Partial"},
        {nexigen::canopen::PdoDecodeStatus::UnknownObject, "UnknownObject"},
    }};
};

} // namespace nexigen::core

// nexigen::canopen — one unpacked PDO signal.

namespace nexigen::canopen {

/// @brief One signal extracted from a PDO payload.
struct PdoSignal {
    std::uint16_t index{0};                 ///< Mapped object index.
    std::uint8_t subindex{0};               ///< Mapped object subindex.
    std::uint8_t bits{0};                   ///< Signal width in bits.
    EdsDataKind kind{EdsDataKind::Unknown}; ///< Interpretation from the dictionary.
    std::uint64_t raw{0};                   ///< Unsigned raw value.
    std::int64_t signed_value{0};           ///< Signed interpretation.
    double real{0.0};                       ///< REAL32/REAL64 interpretation.
    bool valid{false};                      ///< Whether extraction fit the payload.
    bool unknown_object{false};             ///< Mapping target absent from the dictionary.
    bool string_value{false};               ///< Payload bytes are textual/octet data.
    std::array<std::uint8_t, 64> bytes{};   ///< Extracted string/octet bytes.
    std::uint8_t byte_count{0};             ///< Valid bytes in `bytes`.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line signal summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("PdoSignal(index=0x{:04x}, sub={}, bits={}, kind={}, raw=0x{:x})", index,
                           subindex, bits, nexigen::canopen::to_string(kind), raw);
    }
};

/// @brief Free helper mirroring `PdoSignal::to_string`.
[[nodiscard]] inline std::string to_string(const PdoSignal& signal) {
    return signal.to_string();
}

/// @brief Serialize one PDO signal.
void to_json(nlohmann::json& j, const PdoSignal& signal);
/// @brief Parse one PDO signal without throwing.
void from_json(const nlohmann::json& j, PdoSignal& signal) noexcept;

} // namespace nexigen::canopen

namespace nexigen::canopen {

/// @brief Result of unpacking one PDO payload.
struct PdoDecodeResult {
    static constexpr std::size_t max_signals{16U};

    PdoDecodeStatus status{PdoDecodeStatus::Invalid}; ///< Decode outcome.
    std::array<PdoSignal, max_signals> signals{};     ///< Decoded signals.
    std::uint8_t count{0};                            ///< Valid signal entries.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line result summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("PdoDecodeResult(status={}, count={})", core::enum_name(status), count);
    }
};

/// @brief Free helper mirroring `PdoDecodeResult::to_string`.
[[nodiscard]] inline std::string to_string(const PdoDecodeResult& result) {
    return result.to_string();
}

/// @brief Serialize a PDO decode result.
void to_json(nlohmann::json& j, const PdoDecodeResult& result);
/// @brief Parse a PDO decode result without throwing.
void from_json(const nlohmann::json& j, PdoDecodeResult& result) noexcept;

/// @brief Canonical name of a PDO decode status.
[[nodiscard]] constexpr std::string_view to_string(PdoDecodeStatus value) noexcept {
    return core::enum_name(value);
}
/// @brief Parse a PDO decode status.
[[nodiscard]] constexpr bool from_string(std::string_view name, PdoDecodeStatus& out) noexcept {
    return core::enum_value(name, out);
}
/// @brief Write a PDO decode status as JSON.
void to_json(nlohmann::json& j, const PdoDecodeStatus value);
/// @brief Read a PDO decode status without throwing.
void from_json(const nlohmann::json& j, PdoDecodeStatus& value) noexcept;

} // namespace nexigen::canopen

// nexigen::canopen — bit-exact PDO unpacking.

namespace nexigen::canopen {

/// @brief Unpack one PDO payload using a mapping snapshot.
/// @param message Frame carrying the payload.
/// @param mapping Mapping for this PDO.
/// @param dictionary Bound dictionary, or `nullptr` for raw extraction.
/// @return Structured decode result; no presentation text is produced.
[[nodiscard]] PdoDecodeResult decode_pdo(const nexigen::wire::can::CanMessage& message,
                                         const EdsPdoMapping& mapping,
                                         const EdsDictionary* dictionary) noexcept;

} // namespace nexigen::canopen
