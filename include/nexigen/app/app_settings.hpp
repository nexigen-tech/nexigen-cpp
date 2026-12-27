// nexigen::app — merged app settings (spec app/settings).
// AppSettingsPaths was split into app_settings_paths.hpp.
#pragma once

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/app/app_settings_paths.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/metrics_settings.hpp>

namespace nexigen::tracing {
/// @brief Merged tracing settings (defined in `tracing_settings.hpp`).
struct Settings;
} // namespace nexigen::tracing

namespace nexigen::app {

/// @brief One merged value consumed by `TelemetryCore::initialize`.
///
/// Immutable cold-path snapshot with private storage, read-only accessors and a
/// nested `Builder`. Copies share the published tracing storage through the
/// default copy/move operations.
///
/// @note Spec `app/settings`, requirement "App settings aggregate every
///       subsystem".
class Settings {
public:
    /// @brief Fluent staged construction of an immutable app settings snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const Settings& seed) noexcept;

        Builder& set_app_name(std::string value) noexcept;
        Builder& set_logging(logging::Settings value) noexcept;
        Builder& set_metrics(metrics::Settings value) noexcept;
        Builder& set_tracing(tracing::Settings value) noexcept;
        Builder& set_chrono(chrono::Settings value) noexcept;
        Builder& set_background_cpus(nexigen::runtime::CpuSet value) noexcept;
        Builder& set_app_id(core::AppId value) noexcept;
        Builder& set_supervision(SupervisionSettings value) noexcept;
        [[nodiscard]] core::Result<Settings>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string app_name_{};
        logging::Settings logging_{};
        metrics::Settings metrics_{};
        std::shared_ptr<const tracing::Settings> tracing_storage_{};
        chrono::Settings chrono_{};
        nexigen::runtime::CpuSet background_cpus_{};
        core::AppId app_id_{};
        SupervisionSettings supervision_{};

        friend class Settings;
    };

    Settings() noexcept = default;
    Settings(const Settings&) = default;
    Settings& operator=(const Settings&) = default;
    Settings(Settings&&) noexcept = default;
    Settings& operator=(Settings&&) noexcept = default;

    /// @brief Read the merged tracing settings.
    [[nodiscard]] const tracing::Settings& tracing() const noexcept;

    /// @brief Read the shared immutable tracing storage (empty until published).
    [[nodiscard]] const std::shared_ptr<const tracing::Settings>& tracing_storage() const noexcept {
        return tracing_storage_;
    }

    /// @brief Stable named construction path carrying the application name.
    [[nodiscard]] static Settings create(std::string name) {
        Settings settings;
        settings.app_name_ = std::move(name);
        return settings;
    }

    /// @brief Application name for telemetry.
    [[nodiscard]] const std::string& app_name() const noexcept { return app_name_; }
    /// @brief Merged logging settings.
    [[nodiscard]] const logging::Settings& logging() const noexcept { return logging_; }
    /// @brief Merged metrics settings.
    [[nodiscard]] const metrics::Settings& metrics() const noexcept { return metrics_; }
    /// @brief Merged chrono settings.
    [[nodiscard]] const chrono::Settings& chrono() const noexcept { return chrono_; }
    /// @brief CPUs shared by every background thread; empty preserves inheritance.
    [[nodiscard]] const nexigen::runtime::CpuSet& background_cpus() const noexcept {
        return background_cpus_;
    }
    /// @brief Canonical telemetry identifier.
    [[nodiscard]] const core::AppId& app_id() const noexcept { return app_id_; }
    /// @brief Merged supervision overrides.
    [[nodiscard]] const SupervisionSettings& supervision() const noexcept { return supervision_; }

    /// @brief Render the aggregate as a cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `app_name_` replaced (immutable update helper).
    [[nodiscard]] Settings with_app_name(std::string value) const noexcept {
        Settings out = *this;
        out.app_name_ = value;
        return out;
    }
    /// @brief Return a copy with `logging_` replaced (immutable update helper).
    [[nodiscard]] Settings with_logging(logging::Settings value) const noexcept {
        Settings out = *this;
        out.logging_ = value;
        return out;
    }
    /// @brief Return a copy with `metrics_` replaced (immutable update helper).
    [[nodiscard]] Settings with_metrics(metrics::Settings value) const noexcept {
        Settings out = *this;
        out.metrics_ = value;
        return out;
    }
    /// @brief Return a copy publishing the supplied tracing settings.
    [[nodiscard]] Settings with_tracing(tracing::Settings value) const noexcept;
    /// @brief Return a copy with `chrono_` replaced (immutable update helper).
    [[nodiscard]] Settings with_chrono(chrono::Settings value) const noexcept {
        Settings out = *this;
        out.chrono_ = value;
        return out;
    }
    /// @brief Return a copy with `background_cpus_` replaced (immutable update helper).
    [[nodiscard]] Settings with_background_cpus(nexigen::runtime::CpuSet value) const noexcept {
        Settings out = *this;
        out.background_cpus_ = value;
        return out;
    }
    /// @brief Return a copy with `app_id_` replaced (immutable update helper).
    [[nodiscard]] Settings with_app_id(core::AppId value) const noexcept {
        Settings out = *this;
        out.app_id_ = value;
        return out;
    }
    /// @brief Return a copy with `supervision_` replaced (immutable update helper).
    [[nodiscard]] Settings with_supervision(SupervisionSettings value) const noexcept {
        Settings out = *this;
        out.supervision_ = value;
        return out;
    }

private:
    std::string app_name_{};
    logging::Settings logging_{};
    metrics::Settings metrics_{};
    std::shared_ptr<const tracing::Settings> tracing_storage_{};
    chrono::Settings chrono_{};
    nexigen::runtime::CpuSet background_cpus_{};
    core::AppId app_id_{};
    SupervisionSettings supervision_{};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring `Settings::to_string()`.
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Write the aggregate as JSON (cold path).
/// Deliberately no `from_json`: the aggregate is reconstructed by loaders.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Immutable validated application settings.
class ValidatedAppSettings {
public:
    /// @brief Fluent staged construction of immutable application settings.
    class Builder {
    public:
        Builder() = default;

        Builder& set_app_name(std::string value) noexcept;
        Builder& set_logging(logging::Settings value) noexcept;
        Builder& set_metrics(metrics::Settings value) noexcept;
        Builder& set_tracing(tracing::Settings value) noexcept;
        Builder& set_chrono(chrono::Settings value) noexcept;
        Builder& set_background_cpus(nexigen::runtime::CpuSet value) noexcept;
        Builder& set_app_id(core::AppId value) noexcept;
        Builder& set_supervision(SupervisionSettings value) noexcept;
        [[nodiscard]] core::Result<ValidatedAppSettings>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string app_name_{};
        logging::Settings logging_{};
        metrics::Settings metrics_{};
        std::shared_ptr<const tracing::Settings> tracing_storage_{};
        chrono::Settings chrono_{};
        nexigen::runtime::CpuSet background_cpus_{};
        core::AppId app_id_{};
        SupervisionSettings supervision_{};

        friend class ValidatedAppSettings;
    };

    ValidatedAppSettings(const ValidatedAppSettings&) = default;
    ValidatedAppSettings& operator=(const ValidatedAppSettings&) = default;
    ValidatedAppSettings(ValidatedAppSettings&&) noexcept = default;
    ValidatedAppSettings& operator=(ValidatedAppSettings&&) noexcept = default;

    /// @brief Parse and validate an application settings document (cold path).
    [[nodiscard]] static core::Result<ValidatedAppSettings>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated application name.
    [[nodiscard]] const std::string& app_name() const noexcept { return app_name_; }
    /// @brief Validated canonical application identifier.
    [[nodiscard]] const core::AppId& app_id() const noexcept { return app_id_; }
    /// @brief Validated application-wide background CPU pool.
    [[nodiscard]] const nexigen::runtime::CpuSet& background_cpus() const noexcept {
        return background_cpus_;
    }
    /// @brief Validated logging settings.
    [[nodiscard]] const logging::Settings& logging() const noexcept { return logging_; }
    /// @brief Validated metrics settings.
    [[nodiscard]] const metrics::Settings& metrics() const noexcept { return metrics_; }
    /// @brief Validated tracing settings (shared immutable storage or defaults).
    [[nodiscard]] const tracing::Settings& tracing() const noexcept;
    /// @brief Validated chrono settings.
    [[nodiscard]] const chrono::Settings& chrono() const noexcept { return chrono_; }
    /// @brief Validated supervision settings.
    [[nodiscard]] const ValidatedSupervisionSettings& supervision() const noexcept {
        return supervision_;
    }

    /// @brief Cold-path diagnostic rendering matching `Settings::to_string()`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedAppSettings() noexcept = default;

    std::string app_name_;
    logging::Settings logging_{};
    metrics::Settings metrics_{};
    std::shared_ptr<const tracing::Settings> tracing_storage_{};
    chrono::Settings chrono_{};
    nexigen::runtime::CpuSet background_cpus_{};
    core::AppId app_id_{};
    ValidatedSupervisionSettings supervision_{};

    friend class Builder;
    friend core::Result<ValidatedAppSettings>
    make_validated_app_settings(const Settings&, std::string_view*) noexcept;
    friend core::Status validate_app_settings(const Settings&) noexcept;
    friend core::Result<ValidatedAppSettings> load_validated_app_settings(const AppSettingsPaths&,
                                                                          bool) noexcept;
};

/// @brief Free diagnostic helper mirroring `ValidatedAppSettings::to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedAppSettings& settings) {
    return settings.to_string();
}

/// @brief Validate best-effort app settings into an immutable value.
[[nodiscard]] core::Result<ValidatedAppSettings>
make_validated_app_settings(const Settings& settings,
                            std::string_view* failure_field = nullptr) noexcept;

/// @brief Status-only validation of an application settings aggregate.
[[nodiscard]] core::Status validate_app_settings(const Settings& settings) noexcept;

/// @brief Load and strictly validate application settings (fail-closed).
[[nodiscard]] core::Result<ValidatedAppSettings>
load_validated_app_settings(const AppSettingsPaths& paths, bool apply_environment = true) noexcept;

/// @brief Write validated app settings as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedAppSettings& settings);

/// @brief Load the application-level settings file into `out.background_cpus`.
[[nodiscard]] core::Status load_application_settings(const core::SettingsPath& path,
                                                     Settings& out) noexcept;

/// @brief Load logging, metrics, tracing, chrono, supervision, and application settings.
[[nodiscard]] core::Status load_app_settings(const AppSettingsPaths& paths, Settings& out,
                                             bool apply_environment = true) noexcept;

} // namespace nexigen::app

/// @brief `std::formatter` for merged application settings.
template <> struct std::formatter<nexigen::app::Settings> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::app::Settings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for validated application settings.
template <>
struct std::formatter<nexigen::app::ValidatedAppSettings> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::app::ValidatedAppSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
