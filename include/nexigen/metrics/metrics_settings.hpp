// nexigen::metrics — single-file metrics settings loader (change
// refactor-settings-into-subsystem-modules; spec metrics/metrics-settings).
//
// COLD PATH ONLY. `load_metrics_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into immutable best-effort
// snapshot types. Every problem becomes a `core::SettingsDiagnostic`; a bad
// value leaves the previous/default value in place.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_settings.hpp>
#include <nexigen/metrics/json_file_metric_sink_config.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace nexigen::metrics {

namespace detail {
struct MetricsSettingsStaging;
} // namespace detail

/// @brief Nested sink sections carried by `metrics.json` under `sinks`.
///
/// Immutable snapshot with private storage, read-only accessors and a nested
/// `Builder`.
///
/// @note Spec `metrics/metrics-settings`, requirement "Nested typed sink
///       sections are the canonical metrics schema".
class Sinks {
public:
    /// @brief Fluent staged construction of an immutable sink snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const Sinks& seed) noexcept;

        Builder& set_iceoryx2(Iceoryx2MetricSinkSettings value) noexcept;
        Builder& set_file(JsonFileMetricSinkConfig value) noexcept;
        [[nodiscard]] core::Result<Sinks>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        Iceoryx2MetricSinkSettings iceoryx2_{};
        JsonFileMetricSinkConfig file_{};

        friend class Sinks;
        friend struct detail::MetricsSettingsStaging;
    };

    Sinks() noexcept = default;
    Sinks(const Sinks&) = default;
    Sinks& operator=(const Sinks&) = default;
    Sinks(Sinks&&) noexcept = default;
    Sinks& operator=(Sinks&&) noexcept = default;

    /// @brief Primary iceoryx2 metric sink settings.
    [[nodiscard]] const Iceoryx2MetricSinkSettings& iceoryx2() const noexcept { return iceoryx2_; }
    /// @brief Optional JSONL file-sink configuration; empty path = unconfigured.
    [[nodiscard]] const JsonFileMetricSinkConfig& file() const noexcept { return file_; }

    /// @brief Render both sink configurations for cold-path diagnostics.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `iceoryx2_` replaced (immutable update helper).
    [[nodiscard]] Sinks with_iceoryx2(Iceoryx2MetricSinkSettings value) const noexcept {
        Sinks out = *this;
        out.iceoryx2_ = value;
        return out;
    }
    /// @brief Return a copy with `file_` replaced (immutable update helper).
    [[nodiscard]] Sinks with_file(JsonFileMetricSinkConfig value) const noexcept {
        Sinks out = *this;
        out.file_ = value;
        return out;
    }

private:
    Iceoryx2MetricSinkSettings iceoryx2_{};
    JsonFileMetricSinkConfig file_{};

    friend class Builder;
    friend struct detail::MetricsSettingsStaging;
};

/// @brief Free `to_string` helper mirroring `Sinks::to_string`.
[[nodiscard]] inline std::string to_string(const Sinks& sinks) {
    return sinks.to_string();
}

/// @brief Merged result of one settings load.
///
/// Immutable best-effort snapshot: private storage, read-only accessors and a
/// nested `Builder`. `loaded` reports file presence, not success; `diagnostics`
/// carries every non-fatal problem.
///
/// @note Spec `metrics/metrics-settings`, requirement "Merge precedence matches
///       the other subsystems".
class Settings {
public:
    /// @brief Best-effort merged provider options snapshot.
    class Options {
    public:
        /// @brief Fluent staged construction of immutable provider options.
        class Builder {
        public:
            Builder() = default;
            explicit Builder(const Options& seed) noexcept;

            Builder& set_collect_interval(std::chrono::nanoseconds value) noexcept;
            Builder& set_background_cpus(nexigen::runtime::CpuSet value) noexcept;
            Builder& set_capacity(MetricCapacityConfig value) noexcept;
            Builder& set_publish_unchanged(bool value) noexcept;
            [[nodiscard]] core::Result<Options>
            build(std::string_view* failure_field = nullptr) const noexcept;

        private:
            std::chrono::nanoseconds collect_interval_{0};
            nexigen::runtime::CpuSet background_cpus_{};
            MetricCapacityConfig capacity_{};
            bool publish_unchanged_{true};

            friend class Options;
            friend struct detail::MetricsSettingsStaging;
        };

        Options() noexcept = default;
        Options(const Options&) = default;
        Options& operator=(const Options&) = default;
        Options(Options&&) noexcept = default;
        Options& operator=(Options&&) noexcept = default;

        [[nodiscard]] std::chrono::nanoseconds collect_interval() const noexcept {
            return collect_interval_;
        }
        [[nodiscard]] const nexigen::runtime::CpuSet& background_cpus() const noexcept {
            return background_cpus_;
        }
        [[nodiscard]] const MetricCapacityConfig& capacity() const noexcept { return capacity_; }
        [[nodiscard]] bool publish_unchanged() const noexcept { return publish_unchanged_; }
        [[nodiscard]] std::string to_string() const;

        /// @brief Return a copy with `collect_interval_` replaced (immutable update helper).
        [[nodiscard]] Options with_collect_interval(std::chrono::nanoseconds value) const noexcept {
            Options out = *this;
            out.collect_interval_ = value;
            return out;
        }
        /// @brief Return a copy with `background_cpus_` replaced (immutable update helper).
        [[nodiscard]] Options with_background_cpus(nexigen::runtime::CpuSet value) const noexcept {
            Options out = *this;
            out.background_cpus_ = value;
            return out;
        }
        /// @brief Return a copy with `capacity_` replaced (immutable update helper).
        [[nodiscard]] Options with_capacity(MetricCapacityConfig value) const noexcept {
            Options out = *this;
            out.capacity_ = value;
            return out;
        }
        /// @brief Return a copy with `publish_unchanged_` replaced (immutable update helper).
        [[nodiscard]] Options with_publish_unchanged(bool value) const noexcept {
            Options out = *this;
            out.publish_unchanged_ = value;
            return out;
        }

    private:
        std::chrono::nanoseconds collect_interval_{0};
        nexigen::runtime::CpuSet background_cpus_{};
        MetricCapacityConfig capacity_{};
        bool publish_unchanged_{true};

        friend class Builder;
        friend struct detail::MetricsSettingsStaging;
    };

    /// @brief Fluent staged construction of an immutable settings snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const Settings& seed) noexcept;

        Builder& set_options(Options value) noexcept;
        Builder& set_sinks(Sinks value) noexcept;
        Builder& set_loaded(bool value) noexcept;
        Builder& set_diagnostics(std::vector<core::SettingsDiagnostic> value) noexcept;
        [[nodiscard]] core::Result<Settings>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        Options options_{};
        Sinks sinks_{};
        bool loaded_{false};
        std::vector<core::SettingsDiagnostic> diagnostics_{};

        friend class Settings;
        friend struct detail::MetricsSettingsStaging;
    };

    Settings() noexcept = default;
    Settings(const Settings&) = default;
    Settings& operator=(const Settings&) = default;
    Settings(Settings&&) noexcept = default;
    Settings& operator=(Settings&&) noexcept = default;

    /// @brief Provider configuration.
    [[nodiscard]] const Options& options() const noexcept { return options_; }
    /// @brief Nested sink configurations.
    [[nodiscard]] const Sinks& sinks() const noexcept { return sinks_; }
    /// @brief Settings JSON file existed and was parsed.
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }
    /// @brief Non-fatal problems.
    [[nodiscard]] const std::vector<core::SettingsDiagnostic>& diagnostics() const noexcept {
        return diagnostics_;
    }

    /// @brief Render the merged settings as a cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `options_` replaced (immutable update helper).
    [[nodiscard]] Settings with_options(Options value) const noexcept {
        Settings out = *this;
        out.options_ = value;
        return out;
    }
    /// @brief Return a copy with `sinks_` replaced (immutable update helper).
    [[nodiscard]] Settings with_sinks(Sinks value) const noexcept {
        Settings out = *this;
        out.sinks_ = value;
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
    Sinks sinks_{};
    bool loaded_{false};
    std::vector<core::SettingsDiagnostic> diagnostics_{};

    friend class Builder;
    friend struct detail::MetricsSettingsStaging;
};

/// @brief Free diagnostic helper mirroring `Settings::to_string()`.
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Write the merged settings as JSON (cold path).
/// Deliberately no `from_json(Settings&)`: the loader reconstructs Settings.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Read, merge, and validate metrics settings from an explicit file.
[[nodiscard]] core::Status load_metrics_settings(const core::SettingsPath& path, Settings& out,
                                                 bool apply_environment = true) noexcept;

/// @brief Map merged metrics settings directly to an immutable validated config.
[[nodiscard]] core::Result<ValidatedMetricProviderConfig>
make_validated_metric_provider_config(const Settings& settings,
                                      std::string_view* failure_field = nullptr) noexcept;

} // namespace nexigen::metrics
