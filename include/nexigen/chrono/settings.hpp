// nexigen::chrono — single-file chrono settings loader (change
// add-chrono-clock-service; spec chrono/chrono-settings).
//
// COLD PATH ONLY. `load_chrono_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into an immutable best-effort
// `Settings` snapshot. Every problem becomes a `core::SettingsDiagnostic`.
#pragma once

#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>

namespace nexigen::chrono {

namespace detail {
struct ChronoSettingsStaging;
} // namespace detail

/// @brief Merged result of one chrono settings load.
///
/// Immutable best-effort snapshot: private storage, read-only accessors and a
/// nested `Builder`. `loaded` reports file presence, not parse success.
///
/// @note Spec `chrono/chrono-settings`, requirement "Invalid input degrades to
///       best effort"; requirement "Settings diagnostics are serializable".
class Settings {
public:
    /// @brief Best-effort merged provider loader options snapshot.
    class Options {
    public:
        /// @brief Fluent staged construction of immutable provider options.
        class Builder {
        public:
            Builder() = default;
            explicit Builder(const Options& seed) noexcept;

            Builder& set_collect_interval(std::chrono::nanoseconds value) noexcept;
            Builder& set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept;
            Builder& set_kind(ProviderKind value) noexcept;
            [[nodiscard]] core::Result<Options>
            build(std::string_view* failure_field = nullptr) const noexcept;

        private:
            std::chrono::nanoseconds collect_interval_{0};
            nexigen::runtime::ThreadSpec worker_thread_{};
            ProviderKind kind_{ProviderKind::daemon};

            friend class Options;
            friend struct detail::ChronoSettingsStaging;
        };

        Options() noexcept = default;
        Options(const Options&) = default;
        Options& operator=(const Options&) = default;
        Options(Options&&) noexcept = default;
        Options& operator=(Options&&) noexcept = default;

        [[nodiscard]] std::chrono::nanoseconds collect_interval() const noexcept {
            return collect_interval_;
        }
        [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept {
            return worker_thread_;
        }
        [[nodiscard]] ProviderKind kind() const noexcept { return kind_; }
        [[nodiscard]] std::string to_string() const;

        /// @brief Return a copy with `collect_interval_` replaced (immutable update helper).
        [[nodiscard]] Options with_collect_interval(std::chrono::nanoseconds value) const noexcept {
            Options out = *this;
            out.collect_interval_ = value;
            return out;
        }
        /// @brief Return a copy with `worker_thread_` replaced (immutable update helper).
        [[nodiscard]] Options
        with_worker_thread(nexigen::runtime::ThreadSpec value) const noexcept {
            Options out = *this;
            out.worker_thread_ = value;
            return out;
        }
        /// @brief Return a copy with `kind_` replaced (immutable update helper).
        [[nodiscard]] Options with_kind(ProviderKind value) const noexcept {
            Options out = *this;
            out.kind_ = value;
            return out;
        }

    private:
        std::chrono::nanoseconds collect_interval_{0};
        nexigen::runtime::ThreadSpec worker_thread_{};
        ProviderKind kind_{ProviderKind::daemon};

        friend class Builder;
        friend struct detail::ChronoSettingsStaging;
    };

    /// @brief Fluent staged construction of an immutable settings snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const Settings& seed) noexcept;

        Builder& set_options(Options value) noexcept;
        Builder& set_segment_name(std::string value) noexcept;
        Builder& set_required_domains(std::vector<std::uint16_t> value) noexcept;
        Builder& set_stale_after(std::chrono::nanoseconds value) noexcept;
        Builder& set_holdover(std::chrono::nanoseconds value) noexcept;
        Builder& set_loaded(bool value) noexcept;
        Builder& set_diagnostics(std::vector<core::SettingsDiagnostic> value) noexcept;
        [[nodiscard]] core::Result<Settings>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        Options options_{};
        std::string segment_name_{"/nexigen-timebase"};
        std::vector<std::uint16_t> required_domains_{};
        std::chrono::nanoseconds stale_after_{std::chrono::seconds{1}};
        std::chrono::nanoseconds holdover_{std::chrono::seconds{2}};
        bool loaded_{false};
        std::vector<core::SettingsDiagnostic> diagnostics_{};

        friend class Settings;
        friend struct detail::ChronoSettingsStaging;
    };

    Settings() noexcept = default;
    Settings(const Settings&) = default;
    Settings& operator=(const Settings&) = default;
    Settings(Settings&&) noexcept = default;
    Settings& operator=(Settings&&) noexcept = default;

    /// @brief Merged provider configuration.
    [[nodiscard]] const Options& options() const noexcept { return options_; }
    /// @brief POSIX shared-memory name of the time-base segment.
    [[nodiscard]] const std::string& segment_name() const noexcept { return segment_name_; }
    /// @brief Domain ids the application requires beyond the canonical row.
    [[nodiscard]] const std::vector<std::uint16_t>& required_domains() const noexcept {
        return required_domains_;
    }
    /// @brief Heartbeat age after which the client reports holdover.
    [[nodiscard]] std::chrono::nanoseconds stale_after() const noexcept { return stale_after_; }
    /// @brief Heartbeat age after which the client reports the base lost.
    [[nodiscard]] std::chrono::nanoseconds holdover() const noexcept { return holdover_; }
    /// @brief Whether the supplied settings file was present.
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }
    /// @brief Every non-fatal finding.
    [[nodiscard]] const std::vector<core::SettingsDiagnostic>& diagnostics() const noexcept {
        return diagnostics_;
    }

    /// @brief Render the merged settings as a diagnostic string.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `options_` replaced (immutable update helper).
    [[nodiscard]] Settings with_options(Options value) const noexcept {
        Settings out = *this;
        out.options_ = value;
        return out;
    }
    /// @brief Return a copy with `segment_name_` replaced (immutable update helper).
    [[nodiscard]] Settings with_segment_name(std::string value) const noexcept {
        Settings out = *this;
        out.segment_name_ = value;
        return out;
    }
    /// @brief Return a copy with `required_domains_` replaced (immutable update helper).
    [[nodiscard]] Settings with_required_domains(std::vector<std::uint16_t> value) const noexcept {
        Settings out = *this;
        out.required_domains_ = value;
        return out;
    }
    /// @brief Return a copy with `stale_after_` replaced (immutable update helper).
    [[nodiscard]] Settings with_stale_after(std::chrono::nanoseconds value) const noexcept {
        Settings out = *this;
        out.stale_after_ = value;
        return out;
    }
    /// @brief Return a copy with `holdover_` replaced (immutable update helper).
    [[nodiscard]] Settings with_holdover(std::chrono::nanoseconds value) const noexcept {
        Settings out = *this;
        out.holdover_ = value;
        return out;
    }
    /// @brief Return a copy with `loaded_` replaced (immutable update helper).
    [[nodiscard]] Settings with_loaded(bool value) const noexcept {
        Settings out = *this;
        out.loaded_ = value;
        return out;
    }
    /// @brief Return a copy with `diagnostics_` replaced (immutable update helper).
    [[nodiscard]] Settings
    with_diagnostics(std::vector<core::SettingsDiagnostic> value) const noexcept {
        Settings out = *this;
        out.diagnostics_ = value;
        return out;
    }

private:
    Options options_{};
    std::string segment_name_{"/nexigen-timebase"};
    std::vector<std::uint16_t> required_domains_{};
    std::chrono::nanoseconds stale_after_{std::chrono::seconds{1}};
    std::chrono::nanoseconds holdover_{std::chrono::seconds{2}};
    bool loaded_{false};
    std::vector<core::SettingsDiagnostic> diagnostics_{};

    friend class Builder;
    friend struct detail::ChronoSettingsStaging;
};

/// @brief Free-helper mirror of `Settings::to_string`.
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Serialize merged settings as JSON (cold path).
/// Deliberately no `from_json(Settings&)`.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Read, merge, and validate chrono settings from explicit paths.
[[nodiscard]] core::Status load_chrono_settings(const core::SettingsPath& path, Settings& out,
                                                bool apply_environment = true) noexcept;

/// @brief Map merged settings directly to an immutable validated provider config.
[[nodiscard]] core::Result<ValidatedProviderConfig>
make_validated_provider_config(const Settings& settings,
                               std::string_view* failure_field = nullptr) noexcept;

} // namespace nexigen::chrono
