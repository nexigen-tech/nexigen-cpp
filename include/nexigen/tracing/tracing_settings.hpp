// nexigen::tracing — single-file tracing settings loader (change
// refactor-settings-into-subsystem-modules; spec tracing/tracing-settings).
//
// COLD PATH ONLY. `load_tracing_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into immutable best-effort
// snapshots. Every problem becomes a `core::SettingsDiagnostic`; a bad value
// leaves the previous/default value in place.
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
#include <nexigen/tracing/iceoryx2_trace_sink_settings.hpp>
#include <nexigen/tracing/json_file_trace_sink_config.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>

namespace nexigen::tracing {

namespace detail {
struct TracingSettingsStaging;
} // namespace detail

/// @brief Nested sink sections carried by `tracing.json` under `sinks`.
///
/// Immutable snapshot with private storage, read-only accessors and a nested
/// `Builder`.
///
/// @note Spec `tracing/tracing-settings`, requirement "Nested typed sink
///       sections are the canonical tracing schema".
class Sinks {
public:
    /// @brief Fluent staged construction of an immutable sink snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const Sinks& seed) noexcept;

        Builder& set_iceoryx2(Iceoryx2TraceSinkSettings value) noexcept;
        Builder& set_file(JsonFileTraceSinkConfig value) noexcept;
        [[nodiscard]] core::Result<Sinks>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        Iceoryx2TraceSinkSettings iceoryx2_{};
        JsonFileTraceSinkConfig file_{};

        friend class Sinks;
        friend struct detail::TracingSettingsStaging;
    };

    Sinks() noexcept = default;
    Sinks(const Sinks&) = default;
    Sinks& operator=(const Sinks&) = default;
    Sinks(Sinks&&) noexcept = default;
    Sinks& operator=(Sinks&&) noexcept = default;

    /// @brief Primary iceoryx2 trace sink settings.
    [[nodiscard]] const Iceoryx2TraceSinkSettings& iceoryx2() const noexcept { return iceoryx2_; }
    /// @brief Optional JSONL file-sink configuration; empty path = unconfigured.
    [[nodiscard]] const JsonFileTraceSinkConfig& file() const noexcept { return file_; }

    /// @brief Render both sink configurations for cold-path diagnostics.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `iceoryx2_` replaced (immutable update helper).
    [[nodiscard]] Sinks with_iceoryx2(Iceoryx2TraceSinkSettings value) const noexcept {
        Sinks out = *this;
        out.iceoryx2_ = value;
        return out;
    }
    /// @brief Return a copy with `file_` replaced (immutable update helper).
    [[nodiscard]] Sinks with_file(JsonFileTraceSinkConfig value) const noexcept {
        Sinks out = *this;
        out.file_ = value;
        return out;
    }

private:
    Iceoryx2TraceSinkSettings iceoryx2_{};
    JsonFileTraceSinkConfig file_{};

    friend class Builder;
    friend struct detail::TracingSettingsStaging;
};

/// @brief Free `to_string` helper mirroring `Sinks::to_string`.
[[nodiscard]] inline std::string to_string(const Sinks& sinks) {
    return sinks.to_string();
}

/// @brief Merged result of one settings load.
///
/// Immutable best-effort snapshot: private storage, read-only accessors and a
/// nested `Builder`. `loaded` reports file presence, not parse success.
///
/// @note Spec `tracing/tracing-settings`, requirements "Tracing settings carry
///       a sink member" and "Invalid input degrades to best effort".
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

            Builder& set_background_cpus(nexigen::runtime::CpuSet value) noexcept;
            Builder& set_max_tracers(std::uint32_t value) noexcept;
            Builder& set_max_spans_per_window(std::uint64_t value) noexcept;
            Builder& set_window_ns(std::uint64_t value) noexcept;
            Builder& set_worker_poll_interval_us(std::uint32_t value) noexcept;
            [[nodiscard]] core::Result<Options>
            build(std::string_view* failure_field = nullptr) const noexcept;

        private:
            nexigen::runtime::CpuSet background_cpus_{};
            std::uint32_t max_tracers_{16};
            std::uint64_t max_spans_per_window_{0};
            std::uint64_t window_ns_{0};
            std::uint32_t worker_poll_interval_us_{
                nexigen::runtime::WorkerTuning::default_poll_interval_us};

            friend class Options;
            friend struct detail::TracingSettingsStaging;
        };

        Options() noexcept = default;
        Options(const Options&) = default;
        Options& operator=(const Options&) = default;
        Options(Options&&) noexcept = default;
        Options& operator=(Options&&) noexcept = default;

        [[nodiscard]] const nexigen::runtime::CpuSet& background_cpus() const noexcept {
            return background_cpus_;
        }
        [[nodiscard]] std::uint32_t max_tracers() const noexcept { return max_tracers_; }
        [[nodiscard]] std::uint64_t max_spans_per_window() const noexcept {
            return max_spans_per_window_;
        }
        [[nodiscard]] std::uint64_t window_ns() const noexcept { return window_ns_; }
        [[nodiscard]] std::uint32_t worker_poll_interval_us() const noexcept {
            return worker_poll_interval_us_;
        }
        [[nodiscard]] std::string to_string() const;

        /// @brief Return a copy with `background_cpus_` replaced (immutable update helper).
        [[nodiscard]] Options with_background_cpus(nexigen::runtime::CpuSet value) const noexcept {
            Options out = *this;
            out.background_cpus_ = value;
            return out;
        }
        /// @brief Return a copy with `max_tracers_` replaced (immutable update helper).
        [[nodiscard]] Options with_max_tracers(std::uint32_t value) const noexcept {
            Options out = *this;
            out.max_tracers_ = value;
            return out;
        }
        /// @brief Return a copy with `max_spans_per_window_` replaced (immutable update helper).
        [[nodiscard]] Options with_max_spans_per_window(std::uint64_t value) const noexcept {
            Options out = *this;
            out.max_spans_per_window_ = value;
            return out;
        }
        /// @brief Return a copy with `window_ns_` replaced (immutable update helper).
        [[nodiscard]] Options with_window_ns(std::uint64_t value) const noexcept {
            Options out = *this;
            out.window_ns_ = value;
            return out;
        }
        /// @brief Return a copy with `worker_poll_interval_us_` replaced (immutable update helper).
        [[nodiscard]] Options with_worker_poll_interval_us(std::uint32_t value) const noexcept {
            Options out = *this;
            out.worker_poll_interval_us_ = value;
            return out;
        }

    private:
        nexigen::runtime::CpuSet background_cpus_{};
        std::uint32_t max_tracers_{16};
        std::uint64_t max_spans_per_window_{0};
        std::uint64_t window_ns_{0};
        std::uint32_t worker_poll_interval_us_{
            nexigen::runtime::WorkerTuning::default_poll_interval_us};

        friend class Builder;
        friend struct detail::TracingSettingsStaging;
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
        friend struct detail::TracingSettingsStaging;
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
    /// @brief Settings file was present and parsed.
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }
    /// @brief Every non-fatal problem.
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
    friend struct detail::TracingSettingsStaging;
};

/// @brief Free diagnostic helper mirroring `Settings::to_string()`.
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Serialize the merged settings as JSON (cold path).
/// Deliberately no `from_json(Settings&)`: reconstructed by the loader.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Read, merge, and validate tracing settings from explicit paths.
[[nodiscard]] core::Status load_tracing_settings(const core::SettingsPath& path, Settings& out,
                                                 bool apply_environment = true) noexcept;

/// @brief Map merged tracing settings directly to an immutable validated config.
[[nodiscard]] core::Result<ValidatedTracerProviderConfig>
make_validated_tracer_provider_config(const Settings& settings,
                                      std::string_view* failure_field = nullptr) noexcept;

} // namespace nexigen::tracing
