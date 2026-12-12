// nexigen::exec — settings-file digest entry (change verify-settings-digests).
#pragma once

#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::exec {

/// @brief One verified settings file: absolute path plus expected SHA-256.
///
/// @note Spec `exec/app-suite`, requirement "Settings files are
///       digest-verified before launch".
struct SettingsDigest {
    std::string path{};   ///< Absolute settings-file path.
    std::string sha256{}; ///< Expected 64-character hex digest.

    /// @brief Cold-path diagnostic rendering.
    ///
    /// @return Human-readable text with the path and digest.
    [[nodiscard]] std::string to_string() const {
        return std::format("SettingsDigest(path={}, sha256={})", path, sha256);
    }
};

/// @brief Free helper mirroring `SettingsDigest::to_string()` (mandate 9).
[[nodiscard]] inline std::string to_string(const SettingsDigest& digest) {
    return digest.to_string();
}

/// @brief ADL JSON writer for one settings digest.
void to_json(nlohmann::json& j, const SettingsDigest& digest);

/// @brief ADL JSON reader for one settings digest (non-throwing).
void from_json(const nlohmann::json& j, SettingsDigest& digest) noexcept;

} // namespace nexigen::exec

/// @brief `std::formatter` for a settings digest (project mandate 11).
template <>
struct std::formatter<nexigen::exec::SettingsDigest> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::exec::SettingsDigest& digest, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(digest.to_string(), ctx);
    }
};
