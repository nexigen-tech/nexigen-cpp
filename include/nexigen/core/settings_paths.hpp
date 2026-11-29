// nexigen::core — explicit settings location for one subsystem (spec
// core/settings-vocabulary).
#pragma once

#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nexigen::core {

/// @brief Explicit settings location for one subsystem.
///
/// A single optional settings file per subsystem: an empty path disables the
/// file source. The loader never consults implicit locations such as `/etc`,
/// XDG directories, or the executable directory; environment overrides are a
/// separate documented layer. Cold-path configuration type only.
///
/// @note Spec `core/settings-vocabulary`, requirement "Settings location names
///       the single settings file".
struct SettingsPath {
    std::string file{}; ///< Settings JSON file; empty disables the file source.

    /// @brief Render the settings file path.
    ///
    /// @return Newly allocated `SettingsPath(file="...")` text.
    /// @note Spec `core/settings-vocabulary`, requirement "Settings location
    ///       names the single settings file"; mandate 9.
    [[nodiscard]] std::string to_string() const { return "SettingsPath(file=\"" + file + "\")"; }
};

/// @brief Free mirror of the member `to_string`.
///
/// @param path Location to render.
/// @return The same text as `path.to_string()`.
/// @note Spec `core/settings-vocabulary`, requirement "Settings location names
///       the single settings file"; mandate 9.
[[nodiscard]] inline std::string to_string(const SettingsPath& path) {
    return path.to_string();
}

/// @brief ADL JSON writer for the settings location.
///
/// @param j JSON value overwritten with the `file` member.
/// @param path Location to serialize.
/// @note Spec `core/settings-vocabulary`, requirement "Settings location names
///       the single settings file"; mandate 10. Cold path only.
inline void to_json(nlohmann::json& j, const SettingsPath& path) {
    j = nlohmann::json{{"file", path.file}};
}

/// @brief ADL JSON reader for the location, non-throwing under
///        `JSON_NOEXCEPTION=1`.
///
/// A non-object value, a mistyped `file` field, or a legacy `global_file` /
/// `local_file` key leaves the target unchanged.
///
/// @param j JSON value to read.
/// @param out Destination updated only from a valid string `file`.
/// @note Spec `core/settings-vocabulary`, requirement "Settings location names
///       the single settings file"; mandate 10.
inline void from_json(const nlohmann::json& j, SettingsPath& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto it = j.find("file");
    if (it == j.end()) {
        return;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text != nullptr) {
        out.file = *text;
    }
}

} // namespace nexigen::core

/// @brief `std::formatter` specialization: the location formats as its diagnostic
///        string.
///
/// @note Project mandate 11 (`std::formatter` for every public value type).
template <> struct std::formatter<nexigen::core::SettingsPath> : std::formatter<std::string_view> {
    /// @brief Write the location's diagnostic text into the format output.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param path Location to render.
    /// @param ctx Format context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(const nexigen::core::SettingsPath& path, Ctx& ctx) const {
        const std::string text = path.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
