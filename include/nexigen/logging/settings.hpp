// nexigen::logging — single-file logging settings loader (change
// add-logging-settings-loader; spec logging/logging-settings).
//
// COLD PATH ONLY. `load_logging_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into immutable `Settings`
// snapshots. Every problem becomes a `core::SettingsDiagnostic`; a bad value
// leaves the previous/default value in place so the caller can still initialize
// a logger.
//
// The loader never logs through the logging subsystem (the logger is not
// initialized yet) and never touches a producer hot path. `std::string`,
// `nlohmann::json` and the diagnostics vector are cold-path tools by design.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/logging/file_sink_settings.hpp>
#include <nexigen/logging/iceoryx2_sink_settings.hpp>
#include <nexigen/logging/logger_options.hpp>

namespace nexigen::logging {

namespace detail {
struct LoggingSettingsStaging;
} // namespace detail

/// @brief Nested sink settings carried by `logging.json` under `sinks`.
///
/// Immutable snapshot: private storage, read-only accessors and a nested
/// `Builder`. `iceoryx2` is always present; `file` is optional.
///
/// @note Spec `logging/logging-settings`, requirement "Nested sink sections
///       separate provider and sink settings".
class Sinks {
public:
    /// @brief Fluent staged construction of an immutable sink snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const Sinks& seed) noexcept;

        Builder& set_iceoryx2(Iceoryx2SinkSettings value) noexcept;
        Builder& set_file(std::optional<FileSinkSettings> value) noexcept;
        [[nodiscard]] core::Result<Sinks>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        Iceoryx2SinkSettings iceoryx2_{};
        std::optional<FileSinkSettings> file_{};

        friend class Sinks;
    };

    Sinks() noexcept = default;
    Sinks(const Sinks&) = default;
    Sinks& operator=(const Sinks&) = default;
    Sinks(Sinks&&) noexcept = default;
    Sinks& operator=(Sinks&&) noexcept = default;

    /// @brief Primary iceoryx2 sink settings.
    [[nodiscard]] const Iceoryx2SinkSettings& iceoryx2() const noexcept { return iceoryx2_; }
    /// @brief Optional file-sink settings; absent when not configured.
    [[nodiscard]] const std::optional<FileSinkSettings>& file() const noexcept { return file_; }

    /// @brief Render both sink configurations for diagnostics.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `iceoryx2_` replaced (immutable update helper).
    [[nodiscard]] Sinks with_iceoryx2(Iceoryx2SinkSettings value) const noexcept {
        Sinks out = *this;
        out.iceoryx2_ = value;
        return out;
    }
    /// @brief Return a copy with `file_` replaced (immutable update helper).
    [[nodiscard]] Sinks with_file(std::optional<FileSinkSettings> value) const noexcept {
        Sinks out = *this;
        out.file_ = value;
        return out;
    }

private:
    Iceoryx2SinkSettings iceoryx2_{};
    std::optional<FileSinkSettings> file_{};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` helper mirroring `Sinks::to_string`.
[[nodiscard]] inline std::string to_string(const Sinks& sinks) {
    return sinks.to_string();
}

/// @brief Merged result of one `load_logging_settings` call.
///
/// Immutable best-effort snapshot: private storage, read-only accessors and a
/// nested `Builder`. `loaded` reports file presence, not success; `diagnostics`
/// carries each problem in the order it was found.
///
/// @note Spec `logging/logging-settings`, requirement "Invalid input degrades
///       to best effort".
class Settings {
public:
    /// @brief Fluent staged construction of an immutable settings snapshot.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const Settings& seed) noexcept;

        Builder& set_options(LoggerOptions value) noexcept;
        Builder& set_sinks(Sinks value) noexcept;
        Builder& set_loaded(bool value) noexcept;
        Builder& set_ring_capacity_set(bool value) noexcept;
        Builder& set_max_threads_set(bool value) noexcept;
        Builder& set_message_capacity_set(bool value) noexcept;
        Builder& set_max_file_size_set(bool value) noexcept;
        Builder& set_diagnostics(std::vector<core::SettingsDiagnostic> value) noexcept;
        [[nodiscard]] core::Result<Settings>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        LoggerOptions options_{};
        Sinks sinks_{};
        bool loaded_{false};
        bool ring_capacity_set_{false};
        bool max_threads_set_{false};
        bool message_capacity_set_{false};
        bool max_file_size_set_{false};
        std::vector<core::SettingsDiagnostic> diagnostics_{};

        friend class Settings;
    };

    Settings() noexcept = default;
    Settings(const Settings&) = default;
    Settings& operator=(const Settings&) = default;
    Settings(Settings&&) noexcept = default;
    Settings& operator=(Settings&&) noexcept = default;

    /// @brief Provider and worker options merged from the settings file and environment.
    [[nodiscard]] const LoggerOptions& options() const noexcept { return options_; }
    /// @brief Nested provider sink configurations from `sinks`.
    [[nodiscard]] const Sinks& sinks() const noexcept { return sinks_; }
    /// @brief Whether the settings file existed and was read.
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }
    /// @brief Whether `options.spsc_ring_buffer_capacity` was explicitly set and accepted.
    [[nodiscard]] bool ring_capacity_set() const noexcept { return ring_capacity_set_; }
    /// @brief Whether `options.max_producer_threads` was explicitly set and accepted.
    [[nodiscard]] bool max_threads_set() const noexcept { return max_threads_set_; }
    /// @brief Whether `options.message_capacity` was explicitly set and accepted.
    [[nodiscard]] bool message_capacity_set() const noexcept { return message_capacity_set_; }
    /// @brief Whether `sinks.file.max_file_size_bytes` was explicitly set and accepted.
    [[nodiscard]] bool max_file_size_set() const noexcept { return max_file_size_set_; }
    /// @brief Every non-fatal problem found while loading, in discovery order.
    [[nodiscard]] const std::vector<core::SettingsDiagnostic>& diagnostics() const noexcept {
        return diagnostics_;
    }

    /// @brief Cold-path diagnostic rendering of the merged settings.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `options_` replaced (immutable update helper).
    [[nodiscard]] Settings with_options(LoggerOptions value) const noexcept {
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
    /// @brief Return a copy with `ring_capacity_set_` replaced (immutable update helper).
    [[nodiscard]] Settings with_ring_capacity_set(bool value) const noexcept {
        Settings out = *this;
        out.ring_capacity_set_ = value;
        return out;
    }
    /// @brief Return a copy with `max_threads_set_` replaced (immutable update helper).
    [[nodiscard]] Settings with_max_threads_set(bool value) const noexcept {
        Settings out = *this;
        out.max_threads_set_ = value;
        return out;
    }
    /// @brief Return a copy with `message_capacity_set_` replaced (immutable update helper).
    [[nodiscard]] Settings with_message_capacity_set(bool value) const noexcept {
        Settings out = *this;
        out.message_capacity_set_ = value;
        return out;
    }
    /// @brief Return a copy with `max_file_size_set_` replaced (immutable update helper).
    [[nodiscard]] Settings with_max_file_size_set(bool value) const noexcept {
        Settings out = *this;
        out.max_file_size_set_ = value;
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
    LoggerOptions options_{};
    Sinks sinks_{};
    bool loaded_{false};
    bool ring_capacity_set_{false};
    bool max_threads_set_{false};
    bool message_capacity_set_{false};
    bool max_file_size_set_{false};
    std::vector<core::SettingsDiagnostic> diagnostics_{};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` entry point for the merged settings (mandate 9).
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Cold-path JSON writer for the merged settings (mandate 10).
/// There is deliberately no `from_json(Settings&)`: the loader reconstructs
/// the snapshot, and the absence is a compile-time-pinned contract.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Read, merge, and validate the logging settings.
[[nodiscard]] core::Status load_logging_settings(const core::SettingsPath& path, Settings& out,
                                                 bool apply_environment = true) noexcept;

/// @brief Check explicitly configured capacities against a logger's compile-time limits.
template <std::size_t ShardCapacity, std::size_t MaxThreads, std::size_t MessageCapacity>
[[nodiscard]] core::Status
check_capacity(const Settings& settings,
               std::vector<core::SettingsDiagnostic>* diagnostics = nullptr) noexcept {
    bool ok = true;
    if (settings.ring_capacity_set() &&
        settings.options().spsc_ring_buffer_capacity() > ShardCapacity) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "spsc_ring_buffer_capacity",
                "configured " + std::to_string(settings.options().spsc_ring_buffer_capacity()) +
                    " exceeds logger shard capacity " + std::to_string(ShardCapacity)});
        }
    }
    if (settings.max_threads_set() && settings.options().max_producer_threads() > MaxThreads) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "max_producer_threads",
                "configured " + std::to_string(settings.options().max_producer_threads()) +
                    " exceeds logger producer slots " + std::to_string(MaxThreads)});
        }
    }
    if (settings.message_capacity_set() &&
        settings.options().message_capacity() > MessageCapacity) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "message_capacity",
                "configured " + std::to_string(settings.options().message_capacity()) +
                    " exceeds logger message capacity " + std::to_string(MessageCapacity)});
        }
    }
    if (!ok) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

} // namespace nexigen::logging
