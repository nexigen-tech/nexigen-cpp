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

#include <nlohmann/json_fwd.hpp>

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
    std::string function_group{};     ///< Function Group override; non-empty enables supervision
                                      ///< and takes precedence over `NEXIGEN_FUNCTION_GROUP`.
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

class ValidatedSupervisionSettings;

/// @brief Write validated supervision settings as JSON (cold path).
///
/// Produces the same object shape as `SupervisionSettings` with an empty
/// diagnostics array.
///
/// @param j Output JSON object.
/// @param settings Validated settings to serialize.
/// @note Project mandate 10.
void to_json(nlohmann::json& j, const ValidatedSupervisionSettings& settings);

/// @brief Write one claim override as JSON (cold path).
///
/// @param j Output JSON object with `channel`, `event` and `interval_ms`.
/// @param claim Claim override to serialize.
/// @note Project mandate 10.
void to_json(nlohmann::json& j, const SupervisionSettings::Claim& claim);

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
///       serializable"; project mandate 10. The body lives in
///       `src/app/supervision_settings.cpp`.
void from_json(const nlohmann::json& j, SupervisionSettings& settings) noexcept;

/// @brief Read one claim override from JSON (cold path, non-throwing).
///
/// A non-object value or a mistyped field leaves the target unchanged; unknown
/// fields are ignored.
///
/// @param j Input JSON value.
/// @param claim Destination updated only when every present field is valid.
/// @note Project mandate 10. The body lives in
///       `src/app/supervision_settings.cpp`.
void from_json(const nlohmann::json& j, SupervisionSettings::Claim& claim) noexcept;

/// @brief Immutable validated supervision settings.
///
/// Constructible through the nested `Builder`, static validated `from_json`,
/// `make_validated_supervision_settings()` or the strict
/// `load_validated_supervision_settings()` boundary; the best-effort
/// `SupervisionSettings` loader DTO remains a separate exception. Every
/// override is copied into private immutable storage and exposed through
/// read-only accessors. The factory rejects non-empty diagnostics, a negative
/// claim interval and a Function Group longer than `kSmStatusNameBytes`;
/// run-scoped
/// override validation remains in `resolve_supervision_channels` because it
/// needs the suite run id and standalone explicit names must stay accepted.
///
/// @note Spec `app/validated-settings`, requirement "App and supervision
///       settings get immutable validated values".
class ValidatedSupervisionSettings {
public:
    /// @brief Fluent staged construction of immutable supervision settings.
    class Builder {
    public:
        Builder() = default;

        Builder& set_checkpoint_service(std::string value) noexcept;
        Builder& set_health_service(std::string value) noexcept;
        Builder& set_claim(SupervisionSettings::Claim value) noexcept;
        Builder& set_function_group(std::string value) noexcept;
        Builder& set_trigger_service(std::string value) noexcept;
        Builder& set_loaded(bool value) noexcept;
        [[nodiscard]] core::Result<ValidatedSupervisionSettings>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string checkpoint_service_{};
        std::string health_service_{};
        SupervisionSettings::Claim claim_{};
        std::string function_group_{};
        std::string trigger_service_{};
        bool loaded_{false};

        friend class ValidatedSupervisionSettings;
    };

    ValidatedSupervisionSettings(const ValidatedSupervisionSettings&) = default;
    ValidatedSupervisionSettings& operator=(const ValidatedSupervisionSettings&) = default;
    ValidatedSupervisionSettings(ValidatedSupervisionSettings&&) noexcept = default;
    ValidatedSupervisionSettings& operator=(ValidatedSupervisionSettings&&) noexcept = default;

    /// @brief Parse and validate supervision settings from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedSupervisionSettings>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated checkpoint channel override.
    [[nodiscard]] std::string_view checkpoint_service() const noexcept {
        return checkpoint_service_;
    }
    /// @brief Validated health channel override.
    [[nodiscard]] std::string_view health_service() const noexcept { return health_service_; }
    /// @brief Validated identity-claim override.
    [[nodiscard]] const SupervisionSettings::Claim& claim() const noexcept { return claim_; }
    /// @brief Validated Function Group override.
    [[nodiscard]] std::string_view function_group() const noexcept { return function_group_; }
    /// @brief Validated State Manager trigger service override.
    [[nodiscard]] std::string_view trigger_service() const noexcept { return trigger_service_; }
    /// @brief Whether the source snapshot file was present.
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }

    /// @brief Cold-path diagnostic rendering matching `SupervisionSettings`.
    ///
    /// @return The same field order and spelling as
    ///         `SupervisionSettings::to_string()` for clean settings.
    /// @note Project mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedSupervisionSettings() noexcept = default;

    std::string checkpoint_service_;
    std::string health_service_;
    SupervisionSettings::Claim claim_{};
    std::string function_group_;
    std::string trigger_service_;
    bool loaded_{false};

    friend class ValidatedAppSettings;
    friend class Builder;
    friend core::Result<ValidatedSupervisionSettings>
    make_validated_supervision_settings(const SupervisionSettings&, std::string_view*) noexcept;
    friend core::Status load_validated_supervision_settings(const core::SettingsPath&,
                                                            ValidatedSupervisionSettings&) noexcept;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedSupervisionSettings::to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedSupervisionSettings& settings) {
    return settings.to_string();
}

/// @brief Validate best-effort supervision settings into an immutable value.
///
/// Rejects non-empty diagnostics, a negative claim interval and an over-long
/// Function Group in canonical order. Failure returns
/// `ErrorCode::InvalidArgument` with no partially validated value.
///
/// @param settings Raw settings aggregate to validate.
/// @param failure_field Optional sink receiving the offending field token
///        (`"claim.interval"`, `"function_group"`, the first diagnostic field
///        or `"supervision"` when that field is empty).
/// @return The immutable validated settings, or `InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedSupervisionSettings>
make_validated_supervision_settings(const SupervisionSettings& settings,
                                    std::string_view* failure_field = nullptr) noexcept;

/// @brief Load and strictly validate supervision settings from one file.
///
/// Runs the preserved best-effort loader into a temporary local value, then
/// validates through `make_validated_supervision_settings()` before assigning
/// `out`. Missing files keep documented default/empty semantics with
/// `loaded = false`; malformed or unreadable files return their original
/// error; diagnosed or invariant-failing values return `InvalidArgument`
/// without modifying `out` (no partial validated output).
///
/// @param path Explicit settings file; empty disables the file source.
/// @param out Destination assigned only on success.
/// @return OK, `SystemError`, or `InvalidArgument`.
/// @note Spec `app/validated-settings`, requirement "Strict validation boundary
///       sits on top of best-effort loaders"; cold path only.
[[nodiscard]] core::Status
load_validated_supervision_settings(const core::SettingsPath& path,
                                    ValidatedSupervisionSettings& out) noexcept;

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

/// @brief `std::formatter` for validated supervision settings.
///
/// @note Project mandate 11; cold path only.
template <>
struct std::formatter<nexigen::app::ValidatedSupervisionSettings>
    : std::formatter<std::string_view> {
    /// @brief Write the validated supervision diagnostic into the format context.
    ///
    /// @tparam Ctx Format context type.
    /// @param settings Validated settings to render.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx>
    auto format(const nexigen::app::ValidatedSupervisionSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
