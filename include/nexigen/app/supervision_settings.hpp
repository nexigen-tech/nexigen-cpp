// nexigen::app — optional supervision settings (change
// add-supervised-application-runtime; spec app/settings, capability
// app/supervision).
//
// Cold-path settings value: immutable snapshots with private storage,
// read-only accessors, nested builders and static JSON factories. The type
// deliberately carries plain strings instead of `phm::ClaimConfig` so the app
// module's settings remain buildable without `NEXIGEN_ENABLE_COM`.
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
/// Immutable best-effort snapshot: private storage, read-only accessors and a
/// nested `Builder`. `loaded` reports whether `supervision.json` was present.
///
/// @note Spec `app/settings`, requirement "Supervision settings are
///       serializable".
class SupervisionSettings {
public:
    /// @brief Optional identity-claim override.
    ///
    /// Immutable value: empty `channel` or `event` leaves claim wiring off.
    class Claim {
    public:
        /// @brief Fluent staged construction of an immutable claim override.
        class Builder {
        public:
            Builder() = default;
            explicit Builder(const Claim& seed) noexcept;

            Builder& set_channel(std::string value) noexcept;
            Builder& set_event(std::string value) noexcept;
            Builder& set_interval(std::chrono::milliseconds value) noexcept;
            [[nodiscard]] core::Result<Claim>
            build(std::string_view* failure_field = nullptr) const noexcept;

        private:
            std::string channel_{};
            std::string event_{};
            std::chrono::milliseconds interval_{1000};

            friend class Claim;
        };

        Claim() noexcept = default;
        Claim(const Claim&) = default;
        Claim& operator=(const Claim&) = default;
        Claim(Claim&&) noexcept = default;
        Claim& operator=(Claim&&) noexcept = default;

        /// @brief Lenient static JSON factory matching historical field-wise parse.
        [[nodiscard]] static core::Result<Claim>
        from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

        /// @brief Claim sample service; empty disables claiming.
        [[nodiscard]] const std::string& channel() const noexcept { return channel_; }
        /// @brief Paired wake event; empty disables claiming.
        [[nodiscard]] const std::string& event() const noexcept { return event_; }
        /// @brief Re-claim period.
        [[nodiscard]] std::chrono::milliseconds interval() const noexcept { return interval_; }

        /// @brief Render the claim override as a diagnostic string.
        [[nodiscard]] std::string to_string() const;

        /// @brief Return a copy with `channel_` replaced (immutable update helper).
        [[nodiscard]] SupervisionSettings::Claim with_channel(std::string value) const noexcept {
            SupervisionSettings::Claim out = *this;
            out.channel_ = value;
            return out;
        }
        /// @brief Return a copy with `event_` replaced (immutable update helper).
        [[nodiscard]] SupervisionSettings::Claim with_event(std::string value) const noexcept {
            SupervisionSettings::Claim out = *this;
            out.event_ = value;
            return out;
        }
        /// @brief Return a copy with `interval_` replaced (immutable update helper).
        [[nodiscard]] SupervisionSettings::Claim
        with_interval(std::chrono::milliseconds value) const noexcept {
            SupervisionSettings::Claim out = *this;
            out.interval_ = value;
            return out;
        }

    private:
        std::string channel_{};
        std::string event_{};
        std::chrono::milliseconds interval_{1000};

        friend class Builder;
    };

    /// @brief Fluent staged construction of an immutable supervision snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const SupervisionSettings& seed) noexcept;

        Builder& set_checkpoint_service(std::string value) noexcept;
        Builder& set_health_service(std::string value) noexcept;
        Builder& set_claim(Claim value) noexcept;
        Builder& set_function_group(std::string value) noexcept;
        Builder& set_trigger_service(std::string value) noexcept;
        Builder& set_loaded(bool value) noexcept;
        Builder& set_diagnostics(std::vector<core::SettingsDiagnostic> value) noexcept;
        [[nodiscard]] core::Result<SupervisionSettings>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string checkpoint_service_{};
        std::string health_service_{};
        Claim claim_{};
        std::string function_group_{};
        std::string trigger_service_{};
        bool loaded_{false};
        std::vector<core::SettingsDiagnostic> diagnostics_{};

        friend class SupervisionSettings;
    };

    SupervisionSettings() noexcept = default;
    SupervisionSettings(const SupervisionSettings&) = default;
    SupervisionSettings& operator=(const SupervisionSettings&) = default;
    SupervisionSettings(SupervisionSettings&&) noexcept = default;
    SupervisionSettings& operator=(SupervisionSettings&&) noexcept = default;

    /// @brief Lenient static JSON factory preserving atomic field-wise parse behavior.
    [[nodiscard]] static core::Result<SupervisionSettings>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Checkpoint channel override.
    [[nodiscard]] const std::string& checkpoint_service() const noexcept {
        return checkpoint_service_;
    }
    /// @brief Health channel override.
    [[nodiscard]] const std::string& health_service() const noexcept { return health_service_; }
    /// @brief Identity-claim override (off when empty).
    [[nodiscard]] const Claim& claim() const noexcept { return claim_; }
    /// @brief Function Group override.
    [[nodiscard]] const std::string& function_group() const noexcept { return function_group_; }
    /// @brief State Manager trigger service override.
    [[nodiscard]] const std::string& trigger_service() const noexcept { return trigger_service_; }
    /// @brief Whether `supervision.json` was present.
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }
    /// @brief Every rejected field.
    [[nodiscard]] const std::vector<core::SettingsDiagnostic>& diagnostics() const noexcept {
        return diagnostics_;
    }

    /// @brief Render the merged supervision settings as a diagnostic string.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `checkpoint_service_` replaced (immutable update helper).
    [[nodiscard]] SupervisionSettings with_checkpoint_service(std::string value) const noexcept {
        SupervisionSettings out = *this;
        out.checkpoint_service_ = value;
        return out;
    }
    /// @brief Return a copy with `health_service_` replaced (immutable update helper).
    [[nodiscard]] SupervisionSettings with_health_service(std::string value) const noexcept {
        SupervisionSettings out = *this;
        out.health_service_ = value;
        return out;
    }
    /// @brief Return a copy with the claim override replaced.
    [[nodiscard]] SupervisionSettings with_claim(Claim value) const noexcept {
        SupervisionSettings out = *this;
        out.claim_ = value;
        return out;
    }
    /// @brief Return a copy with `function_group_` replaced (immutable update helper).
    [[nodiscard]] SupervisionSettings with_function_group(std::string value) const noexcept {
        SupervisionSettings out = *this;
        out.function_group_ = value;
        return out;
    }
    /// @brief Return a copy with `trigger_service_` replaced (immutable update helper).
    [[nodiscard]] SupervisionSettings with_trigger_service(std::string value) const noexcept {
        SupervisionSettings out = *this;
        out.trigger_service_ = value;
        return out;
    }
    /// @brief Return a copy with `loaded_` replaced (immutable update helper).
    [[nodiscard]] SupervisionSettings with_loaded(bool value) const noexcept {
        SupervisionSettings out = *this;
        out.loaded_ = value;
        return out;
    }
    /// @brief Return a copy with `diagnostics_` replaced (immutable update helper).
    [[nodiscard]] SupervisionSettings
    with_diagnostics(std::vector<core::SettingsDiagnostic> value) const noexcept {
        SupervisionSettings out = *this;
        out.diagnostics_ = value;
        return out;
    }

private:
    std::string checkpoint_service_{};
    std::string health_service_{};
    Claim claim_{};
    std::string function_group_{};
    std::string trigger_service_{};
    bool loaded_{false};
    std::vector<core::SettingsDiagnostic> diagnostics_{};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring `SupervisionSettings::to_string()`.
[[nodiscard]] inline std::string to_string(const SupervisionSettings& settings) {
    return settings.to_string();
}

/// @brief Free diagnostic helper mirroring `Claim::to_string()`.
[[nodiscard]] inline std::string to_string(const SupervisionSettings::Claim& claim) {
    return claim.to_string();
}

/// @brief Write the supervision settings as JSON (cold path).
void to_json(nlohmann::json& j, const SupervisionSettings& settings);

class ValidatedSupervisionSettings;

/// @brief Write validated supervision settings as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedSupervisionSettings& settings);

/// @brief Write one claim override as JSON (cold path).
void to_json(nlohmann::json& j, const SupervisionSettings::Claim& claim);

/// @brief Immutable validated supervision settings.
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
[[nodiscard]] core::Result<ValidatedSupervisionSettings>
make_validated_supervision_settings(const SupervisionSettings& settings,
                                    std::string_view* failure_field = nullptr) noexcept;

/// @brief Load and strictly validate supervision settings from one file.
[[nodiscard]] core::Status
load_validated_supervision_settings(const core::SettingsPath& path,
                                    ValidatedSupervisionSettings& out) noexcept;

/// @brief Load supervision settings from one explicit file.
[[nodiscard]] core::Status load_supervision_settings(const core::SettingsPath& path,
                                                     SupervisionSettings& out) noexcept;

} // namespace nexigen::app

/// @brief `std::formatter` for the merged supervision settings.
template <>
struct std::formatter<nexigen::app::SupervisionSettings> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::app::SupervisionSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for one claim override.
template <>
struct std::formatter<nexigen::app::SupervisionSettings::Claim> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::app::SupervisionSettings::Claim& claim, Ctx& ctx) const {
        const std::string text = claim.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for validated supervision settings.
template <>
struct std::formatter<nexigen::app::ValidatedSupervisionSettings>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::app::ValidatedSupervisionSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
