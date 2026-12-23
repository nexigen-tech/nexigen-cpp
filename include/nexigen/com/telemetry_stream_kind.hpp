// nexigen::com — telemetry stream kind stored in spool records and used by the
// recorder sequence table.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>

namespace nexigen::com {

/// @brief Kind of telemetry frame stored in one spool record.
///
/// @note Spec `com/telemetry-spool`, requirement "Spool diagnostics and
///       serialization".
enum class TelemetryStreamKind : std::uint8_t {
    Log = 1,    ///< Rendered log frame.
    Metric = 2, ///< Harvested metric frame.
    Trace = 3,  ///< Span/trace frame.
};

} // namespace nexigen::com

namespace nexigen::core {

/// @brief Canonical name table for `TelemetryStreamKind`.
template <> struct EnumTraits<nexigen::com::TelemetryStreamKind> {
    /// @brief One value/name pair.
    struct Entry {
        nexigen::com::TelemetryStreamKind value; ///< Enumerator.
        std::string_view name;                   ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 3> entries{{
        {nexigen::com::TelemetryStreamKind::Log, "Log"},
        {nexigen::com::TelemetryStreamKind::Metric, "Metric"},
        {nexigen::com::TelemetryStreamKind::Trace, "Trace"},
    }};
};

} // namespace nexigen::core

namespace nexigen::com {

/// @brief Canonical name of a stream kind.
/// @param value Kind to render.
/// @return Canonical name.
[[nodiscard]] constexpr std::string_view to_string(TelemetryStreamKind value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical stream-kind name.
/// @param name Candidate name.
/// @param out Destination, unchanged on failure.
/// @return `true` when the name matched.
[[nodiscard]] constexpr bool from_string(std::string_view name, TelemetryStreamKind& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer for a stream kind.
/// @param j Destination JSON value.
/// @param value Kind to serialize.
/// @note Mandate 10; defined in `src/com/telemetry_stream_kind.cpp`.
void to_json(nlohmann::json& j, TelemetryStreamKind value);

/// @brief ADL JSON reader for a stream kind, strictly non-throwing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on failure.
/// @note Mandate 10; defined in `src/com/telemetry_stream_kind.cpp`.
void from_json(const nlohmann::json& j, TelemetryStreamKind& value) noexcept;

} // namespace nexigen::com

/// @brief Formats a stream kind as its canonical name.
template <>
struct std::formatter<nexigen::com::TelemetryStreamKind> : std::formatter<std::string_view> {
    /// @brief Write the kind name into the format context.
    /// @tparam Ctx Format context type.
    /// @param value Kind to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::TelemetryStreamKind value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::com::to_string(value), ctx);
    }
};
