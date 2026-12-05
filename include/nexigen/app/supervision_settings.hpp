// nexigen::app — optional supervision settings (change
// add-supervised-application-runtime; spec app/settings, capability
// app/supervision).
//
// Cold-path settings value: a non-empty override field replaces the
// convention-derived channel name, an empty field falls back to the
// convention, and an empty claim block leaves identity claiming off. The type
// deliberately carries plain strings instead of `phm::ClaimConfig` so the
// app module's settings remain buildable without `NEXIGEN_ENABLE_COM`; the
// Application maps the claim block onto `phm::ClaimConfig` when supervision is
// constructed.
#pragma once

#include <chrono>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_paths.hpp>

namespace nexigen::app {

/// @brief Merged supervision configuration of one application.
///
/// Every channel override is an empty string by default, which means "derive
/// from application identity". `loaded` reports whether `supervision.json` was
/// present, not whether parsing succeeded. `diagnostics` records every rejected
/// field so the loader can return `InvalidArgument` while keeping the
/// best-effort values.
///
/// @note Spec `app/settings`, requirement "Supervision settings are
///       serializable".
/// @note Rendering, JSON and formatting follow project mandates 9, 10 and 11;
///       every operation is cold path only.
struct SupervisionSettings {
    /// @brief Optional identity-claim override.
    ///
    /// An empty `channel` (or `event`) leaves claim wiring off; a non-empty
    /// pair enables `phm::ClaimConfig` with the given re-claim interval.
    struct Claim {
        std::string channel{}; ///< Claim sample service; empty disables claiming.
        std::string event{};   ///< Paired wake event; empty disables claiming.
        std::chrono::milliseconds interval{1000}; ///< Re-claim period.

        /// @brief Render the claim override as a diagnostic string.
        ///
        /// @return Newly allocated `Claim(channel=..., event=...,
        ///         interval_ms=...)` text.
        /// @note Project mandate 9; cold path only.
        [[nodiscard]] std::string to_string() const;
    };

    std::string checkpoint_service{}; ///< Checkpoint channel override.
    std::string health_service{};     ///< Health channel override.
    Claim claim{};                    ///< Identity-claim override (off when empty).
    std::string function_group{};     ///< Function Group override.
    std::string trigger_service{};    ///< SM trigger service override.
    bool loaded{false};               ///< Whether `supervision.json` was present.
    std::vector<core::SettingsDiagnostic> diagnostics{}; ///< Every rejected field.

    /// @brief Render the merged supervision settings as a diagnostic string.
    ///
    /// @return Text naming every override, the claim block, the loaded flag and
    ///         every diagnostic.
    /// @note Spec `app/settings`, requirement "Supervision settings are
    ///       serializable"; project mandate 9.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic helper mirroring `SupervisionSettings::to_string()`.
///
/// @param settings Settings to render.
/// @return The same text the member returns.
/// @note Project mandate 9; cold path only.
[[nodiscard]] inline std::string to_string(const SupervisionSettings& settings) {
    return settings.to_string();
}

/// @brief Free diagnostic helper mirroring `Claim::to_string()`.
///
/// @param claim Claim override to render.
/// @return The same text the member returns.
/// @note Project mandate 9; cold path only.
[[nodiscard]] inline std::string to_string(const SupervisionSettings::Claim& claim) {
    return claim.to_string();
}

/// @brief Write the supervision settings as JSON (cold path).
///
/// @param j Output JSON object covering every override, the claim block, the
///        loaded flag and the diagnostics.
/// @param settings Settings to serialize.
/// @note Spec `app/settings`, requirement "Supervision settings are
///       serializable"; project mandate 10.
void to_json(nlohmann::json& j, const SupervisionSettings& settings);

/// @brief Write one claim override as JSON (cold path).
///
/// @param j Output JSON object with `channel`, `event` and `interval_ms`.
/// @param claim Claim override to serialize.
/// @note Project mandate 10.
void to_json(nlohmann::json& j, const SupervisionSettings::Claim& claim);

namespace detail {

/// @brief Read an optional string field into a staged target.
///
/// @param j JSON object to probe.
/// @param key Field name.
/// @param target Destination, untouched for an absent key.
/// @return `true` when absent or a string was stored; `false` for a wrong type.
[[nodiscard]] inline bool read_supervision_string(const nlohmann::json& j, const char* key,
                                                  std::string& target) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return false;
    }
    target = std::string(*text);
    return true;
}

/// @brief Read an optional `interval_ms` field into a staged target.
///
/// @param j JSON object to probe.
/// @param target Destination, untouched for an absent key.
/// @return `true` when absent or a non-negative integer was stored; `false`
///         for a wrong type or a value outside the `std::int64_t` range.
[[nodiscard]] inline bool read_claim_interval(const nlohmann::json& j,
                                              std::chrono::milliseconds& target) noexcept {
    const auto it = j.find("interval_ms");
    if (it == j.end()) {
        return true;
    }
    std::int64_t value = 0;
    if (const auto* const signed_value = it->get_ptr<const nlohmann::json::number_integer_t*>();
        signed_value != nullptr) {
        if (*signed_value < 0) {
            return false;
        }
        value = *signed_value;
    } else if (const auto* const unsigned_value =
                   it->get_ptr<const nlohmann::json::number_unsigned_t*>();
               unsigned_value != nullptr) {
        if (*unsigned_value >
            static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return false;
        }
        value = static_cast<std::int64_t>(*unsigned_value);
    } else {
        return false;
    }
    target = std::chrono::milliseconds{value};
    return true;
}

/// @brief Read a claim object into a staged target.
///
/// @param j JSON value to probe.
/// @param claim Destination, untouched unless every present field is valid.
/// @return `true` when absent or valid; `false` for a non-object or a mistyped
///         field.
[[nodiscard]] inline bool read_claim(const nlohmann::json& j,
                                     SupervisionSettings::Claim& claim) noexcept {
    const auto it = j.find("claim");
    if (it == j.end()) {
        return true;
    }
    if (!it->is_object()) {
        return false;
    }
    SupervisionSettings::Claim parsed = claim;
    if (!read_supervision_string(*it, "channel", parsed.channel) ||
        !read_supervision_string(*it, "event", parsed.event) ||
        !read_claim_interval(*it, parsed.interval)) {
        return false;
    }
    claim = std::move(parsed);
    return true;
}

} // namespace detail

/// @brief Read supervision settings from JSON (cold path, non-throwing).
///
/// A non-object value, a mistyped known field, or a malformed claim block leaves
/// the target unchanged; unknown fields are ignored. Never throws under
/// `JSON_NOEXCEPTION=1`.
///
/// @param j Input JSON value.
/// @param settings Destination updated only when every present known field is
///        valid.
/// @note Spec `app/settings`, requirement "Supervision settings are
///       serializable"; project mandate 10.
inline void from_json(const nlohmann::json& j, SupervisionSettings& settings) noexcept {
    if (!j.is_object()) {
        return;
    }
    SupervisionSettings parsed = settings;
    if (!detail::read_supervision_string(j, "checkpoint_service", parsed.checkpoint_service) ||
        !detail::read_supervision_string(j, "health_service", parsed.health_service) ||
        !detail::read_claim(j, parsed.claim) ||
        !detail::read_supervision_string(j, "function_group", parsed.function_group) ||
        !detail::read_supervision_string(j, "trigger_service", parsed.trigger_service)) {
        return;
    }
    settings = std::move(parsed);
}

/// @brief Read one claim override from JSON (cold path, non-throwing).
///
/// A non-object value or a mistyped field leaves the target unchanged; unknown
/// fields are ignored.
///
/// @param j Input JSON value.
/// @param claim Destination updated only when every present field is valid.
/// @note Project mandate 10.
inline void from_json(const nlohmann::json& j, SupervisionSettings::Claim& claim) noexcept {
    if (!j.is_object()) {
        return;
    }
    SupervisionSettings::Claim parsed = claim;
    if (!detail::read_supervision_string(j, "channel", parsed.channel) ||
        !detail::read_supervision_string(j, "event", parsed.event) ||
        !detail::read_claim_interval(j, parsed.interval)) {
        return;
    }
    claim = std::move(parsed);
}

/// @brief Load supervision settings from one explicit file.
///
/// A missing file leaves every field empty, `loaded = false`, and records no
/// diagnostic. A present file is merged best-effort: a rejected field keeps its
/// previous value and appends one diagnostic. Everything runs before workers
/// start; never call this from a tick.
///
/// @param path Explicit settings file; empty disables the file source.
/// @param out Destination reset and then populated best-effort.
/// @return OK when the file was absent or loaded cleanly; `SystemError` when a
///         present file could not be read; `InvalidArgument` when any
///         diagnostic was recorded.
/// @note Spec `app/settings`, requirement "Supervision settings are
///       serializable".
[[nodiscard]] core::Status load_supervision_settings(const core::SettingsPath& path,
                                                     SupervisionSettings& out) noexcept;

} // namespace nexigen::app

/// @brief `std::formatter` for the merged supervision settings.
///
/// @note Project mandate 11.
template <>
struct std::formatter<nexigen::app::SupervisionSettings> : std::formatter<std::string_view> {
    /// @brief Write the settings diagnostic into the format context.
    ///
    /// @tparam Ctx Format context type.
    /// @param settings Supervision settings to render.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx>
    auto format(const nexigen::app::SupervisionSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for one claim override.
///
/// @note Project mandate 11.
template <>
struct std::formatter<nexigen::app::SupervisionSettings::Claim> : std::formatter<std::string_view> {
    /// @brief Write the claim diagnostic into the format context.
    ///
    /// @tparam Ctx Format context type.
    /// @param claim Claim override to render.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx>
    auto format(const nexigen::app::SupervisionSettings::Claim& claim, Ctx& ctx) const {
        const std::string text = claim.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
