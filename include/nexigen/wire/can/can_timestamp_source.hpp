#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::wire::can {

/// @brief Origin of a CAN message timestamp.
enum class CanTimestampSource : std::uint8_t {
    Hardware,       ///< Driver-supplied hardware timestamp in nanoseconds.
    DriverFallback, ///< Driver-supplied fallback timestamp.
    Simulated,      ///< Virtual-bus timestamp.
};

} // namespace nexigen::wire::can

namespace nexigen::core {

/// @brief Vocabulary table for `CanTimestampSource`.
template <> struct EnumTraits<nexigen::wire::can::CanTimestampSource> {
    /// @brief One value/name row.
    struct Entry {
        nexigen::wire::can::CanTimestampSource value; ///< Enumerator.
        std::string_view name;                        ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 3> entries{{
        {nexigen::wire::can::CanTimestampSource::Hardware, "Hardware"},
        {nexigen::wire::can::CanTimestampSource::DriverFallback, "DriverFallback"},
        {nexigen::wire::can::CanTimestampSource::Simulated, "Simulated"},
    }};
};

} // namespace nexigen::core

namespace nexigen::wire::can {

/// @brief Canonical name of a timestamp source.
/// @param source Source to render.
/// @return Canonical name or `Unknown`.
[[nodiscard]] constexpr std::string_view to_string(CanTimestampSource source) noexcept {
    return core::enum_name(source);
}

/// @brief Parse a canonical timestamp-source name.
/// @param name Candidate name.
/// @param out Destination, unchanged on a miss.
/// @return `true` when a name matched.
[[nodiscard]] constexpr bool from_string(std::string_view name, CanTimestampSource& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief Write a timestamp source as JSON.
/// @param j Destination.
/// @param source Source to serialize.
void to_json(nlohmann::json& j, const CanTimestampSource source);

/// @brief Read a timestamp source from JSON without throwing.
/// @param j Source.
/// @param source Destination, unchanged on failure.
void from_json(const nlohmann::json& j, CanTimestampSource& source) noexcept;

} // namespace nexigen::wire::can

/// @brief `std::formatter` for `CanTimestampSource`.
template <>
struct std::formatter<nexigen::wire::can::CanTimestampSource> : std::formatter<std::string_view> {
    /// @brief Format the source through its canonical name.
    /// @tparam Ctx Format context.
    /// @param source Source to render.
    /// @param ctx Context.
    /// @return Iterator past the text.
    template <class Ctx>
    auto format(const nexigen::wire::can::CanTimestampSource source, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::wire::can::to_string(source), ctx);
    }
};
