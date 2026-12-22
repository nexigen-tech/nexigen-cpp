// nexigen::logging — typed file-sink settings (spec
// logging/logger-options "File sink options live in a dedicated file-sink
// configuration").
//
// Cold-path value consumed by the nested `sinks.file` settings section. It
// carries only file-sink fields; provider and worker options stay in
// `LoggerOptions`.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::logging {

/// @brief File-sink configuration nested under `logging.json` `sinks.file`.
///
/// The value owns the output root and the size-based rotation threshold. Its
/// defaults match the historical logger options: `./logs` and a 100 MiB file
/// ceiling (`0` requests unlimited size). JSON parsing is strict under
/// `JSON_NOEXCEPTION=1`: a malformed known field leaves the destination
/// unchanged.
///
/// @note Spec `logging/logger-options`, requirement "File sink options live
///       in a dedicated file-sink configuration".
struct FileSinkSettings {
    /// @brief Root directory for log output (1..511 bytes, no NUL).
    std::string log_root_directory{"./logs"};
    /// @brief Size-based rotation threshold in bytes; `0` = unlimited.
    std::uint64_t max_file_size_bytes{104857600ULL};

    /// @brief Render the file-sink configuration for cold-path diagnostics.
    ///
    /// @return Text naming both fields and their values.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring `FileSinkSettings::to_string`.
///
/// @param settings File-sink settings to render.
/// @return Exactly `settings.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror.
[[nodiscard]] inline std::string to_string(const FileSinkSettings& settings) {
    return settings.to_string();
}

/// @brief Serialize the file-sink settings as a cold-path JSON object.
///
/// @param j Destination JSON value, overwritten with both fields.
/// @param settings Settings to serialize.
/// @note Project mandate 10; JSON body in `src/logging/file_sink_settings.cpp`.
void to_json(nlohmann::json& j, const FileSinkSettings& settings);

/// @brief Parse file-sink settings without throwing.
///
/// Absent fields keep their existing value. A non-object document is ignored;
/// a present field with the wrong type or outside the documented string/size
/// bounds leaves the whole destination unchanged.
///
/// @param j Source JSON value.
/// @param settings Destination, replaced only when the document is valid.
/// @note Project mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, FileSinkSettings& settings) noexcept;

} // namespace nexigen::logging

/// @brief `std::formatter` for `FileSinkSettings`.
///
/// Formats through `to_string()`, so `std::format("{}", settings)` equals the
/// member diagnostic output.
template <>
struct std::formatter<nexigen::logging::FileSinkSettings> : std::formatter<std::string_view> {
    /// @brief Format the file-sink settings.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param settings Settings to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::logging::FileSinkSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
