// nexigen::logging — single-file logging settings loader (change
// add-logging-settings-loader; spec logging/logging-settings).
//
// COLD PATH ONLY. `load_logging_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into `LoggerOptions` and the
// nested sink settings. Every problem becomes a `core::SettingsDiagnostic`; a
// bad value leaves the previous/default value in place so the caller can still
// initialize a logger.
//
// The loader never logs through the logging subsystem (the logger is not
// initialized yet) and never touches a producer hot path. `std::string`,
// `nlohmann::json` and the diagnostics vector are cold-path tools by design.
//
// Serialization mandate: member + free `to_string()` and `std::formatter` for
// `Settings`; the shared `SettingsSource`/`SettingsPath`/`SettingsDiagnostic`
// vocabulary and its non-throwing JSON live in `nexigen::core`.
// `Settings` is reconstructed by the loader, so it provides `to_json`
// only — the absence of `from_json` is a compile-time-pinned contract.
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

/// @brief Nested sink settings carried by `logging.json` under `sinks`.
///
/// `iceoryx2` is the primary section and always has a value (empty
/// `service_name` selects the run-scoped policy default). `file` is optional:
/// absence means no file sink is configured, and serialization omits it.
///
/// @note Spec `logging/logging-settings`, requirement "Nested sink sections
///       separate provider and sink settings".
struct Sinks {
    /// @brief Primary iceoryx2 sink settings.
    Iceoryx2SinkSettings iceoryx2{};
    /// @brief Optional file-sink settings; absent when not configured.
    std::optional<FileSinkSettings> file{};

    /// @brief Render both sink configurations for diagnostics.
    ///
    /// @return Text naming `iceoryx2` and the configured `file` section.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring `Sinks::to_string`.
///
/// @param sinks Sink settings to render.
/// @return Exactly `sinks.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror.
[[nodiscard]] inline std::string to_string(const Sinks& sinks) {
    return sinks.to_string();
}

/// @brief Merged result of one `load_logging_settings` call.
///
/// Holds the merged `LoggerOptions`, the nested sink settings, the
/// file-presence flag and every non-fatal problem encountered. `loaded`
/// reports file presence, not success; `diagnostics` carries each problem in
/// the order it was found. The struct is cold-path only and owns its strings
/// and diagnostics vector.
///
/// @note Spec `logging/logging-settings`, requirement "Invalid input degrades
///       to best effort".
struct Settings {
    /// @brief Provider and worker options merged from the settings file and
    ///        environment, in precedence order.
    LoggerOptions options{};
    /// @brief Nested provider sink configurations from `sinks`.
    Sinks sinks{};
    /// @brief Whether the settings file existed and was read.
    bool loaded{false};
    /// @brief Whether `options.spsc_ring_buffer_capacity` was explicitly set
    ///        and accepted.
    ///
    /// Only values present in a source and successfully parsed and
    /// range-checked set this flag and participate in the compile-time
    /// capacity check. A malformed value leaves it unchanged, so
    /// `LoggerOptions` defaults cannot reject a logger whose template limits
    /// are smaller.
    bool ring_capacity_set{false};
    /// @brief Whether `options.max_producer_threads` was explicitly set and
    ///        accepted.
    ///
    /// A rejected value leaves the flag unchanged, exactly like a malformed
    /// capacity request.
    bool max_threads_set{false};
    /// @brief Whether `options.message_capacity` was explicitly set and
    ///        accepted.
    ///
    /// A rejected value leaves the flag unchanged, exactly like a malformed
    /// capacity request.
    bool message_capacity_set{false};
    /// @brief Whether `sinks.file.max_file_size_bytes` was explicitly set and
    ///        accepted.
    ///
    /// Only a value present in a source and successfully parsed sets this flag,
    /// including an explicit `0` (unlimited). It distinguishes "no source
    /// supplied a size limit" from the `FileSinkSettings` default, so a
    /// consumer can keep its own unlimited default. A rejected value leaves
    /// the flag unchanged.
    bool max_file_size_set{false};
    /// @brief Every non-fatal problem found while loading, in discovery order.
    std::vector<core::SettingsDiagnostic> diagnostics{};

    /// @brief Cold-path diagnostic rendering of the merged settings.
    ///
    /// @return Non-empty text naming each field, flag, nested sink section,
    ///         and recorded diagnostic.
    /// @note Project mandate 9 (`to_string` on every public value type); the
    ///       body lives in `settings.cpp`.
    [[nodiscard]] std::string to_string() const;
};
/// @brief Free `to_string` entry point for the merged settings (mandate 9).
///
/// @param settings Settings to render.
/// @return Exactly `settings.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror of the member function.
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

// --- cold-path ADL serialization (body in src/logging/settings.cpp)
/// @brief Cold-path JSON writer for the merged settings (mandate 10).
///
/// @param j Destination JSON object; overwritten with the canonical nested
///        shape (`options`, `sinks.iceoryx2`, optional `sinks.file`, flags,
///        and diagnostics).
/// @param settings Settings to serialize.
/// @note Project mandate 10. There is deliberately no `from_json(Settings&)`:
///       the loader reconstructs the struct, and the absence is a
///       compile-time-pinned contract.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Read, merge, and validate the logging settings.
///
/// Reads the explicit settings file, then applies environment overrides,
/// merging field by field into `out`. A missing file is not an error; every
/// problem is recorded as a `core::SettingsDiagnostic` and the affected value
/// keeps its previous/default contents. Nested `sinks.iceoryx2` and
/// `sinks.file` are the only supported JSON input schema; retired top-level
/// `log_root_directory`, `max_file_size_bytes` and `sink` are diagnosed and
/// ignored, while the narrow `NEXIGEN_LOG_*` environment overrides remain.
///
/// @param path Explicit settings file supplied by the caller; an empty path
///        disables the file source.
/// @param out Destination; always populated best-effort, even on failure.
/// @param apply_environment When `true` (default) the documented environment
///        overrides are applied after the file merge; when `false` the
///        environment is ignored and only defaults and the file contribute.
/// @return Empty `core::Status` when no diagnostic was recorded,
///         `ErrorCode::InvalidArgument` when a value, type, or JSON problem was
///         recorded, and `ErrorCode::SystemError` when a supplied file exists but
///         cannot be read.
/// @note Spec `logging/logging-settings`, requirement "Settings sources are explicit".
/// @note Spec `logging/logging-settings`, requirement "Merge precedence is deterministic".
/// @note Spec `logging/logging-settings`, requirement "Settings loading is cold path only".
[[nodiscard]] core::Status load_logging_settings(const core::SettingsPath& path, Settings& out,
                                                 bool apply_environment = true) noexcept;

/// @brief Check explicitly configured capacities against a logger's compile-time limits.
///
/// Values that were never explicitly set (the `*_set` flags are false) are not
/// checked, so documented `LoggerOptions` defaults never reject a logger whose
/// template limits are smaller.
///
/// @tparam ShardCapacity Compile-time shard ring capacity of the target logger.
/// @tparam MaxThreads Compile-time producer slot count of the target logger.
/// @tparam MessageCapacity Compile-time inline message capacity of the target logger.
/// @param settings Merged settings to validate.
/// @param diagnostics Optional sink; when non-null, a `Computed` diagnostic is appended
///        for each excess value.
/// @return Empty `core::Status` when every explicit value fits, otherwise
///         `ErrorCode::InvalidArgument`.
/// @note Spec `logging/logging-settings`, requirement
///       "Explicit compile-time capacity limits are checked".
/// @note Spec `logging/logging-settings`, requirement "Default capacities are never checked".
template <std::size_t ShardCapacity, std::size_t MaxThreads, std::size_t MessageCapacity>
[[nodiscard]] core::Status
check_capacity(const Settings& settings,
               std::vector<core::SettingsDiagnostic>* diagnostics = nullptr) noexcept {
    bool ok = true;
    if (settings.ring_capacity_set && settings.options.spsc_ring_buffer_capacity > ShardCapacity) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "spsc_ring_buffer_capacity",
                "configured " + std::to_string(settings.options.spsc_ring_buffer_capacity) +
                    " exceeds logger shard capacity " + std::to_string(ShardCapacity)});
        }
    }
    if (settings.max_threads_set && settings.options.max_producer_threads > MaxThreads) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "max_producer_threads",
                "configured " + std::to_string(settings.options.max_producer_threads) +
                    " exceeds logger producer slots " + std::to_string(MaxThreads)});
        }
    }
    if (settings.message_capacity_set && settings.options.message_capacity > MessageCapacity) {
        ok = false;
        if (diagnostics != nullptr) {
            diagnostics->push_back(core::SettingsDiagnostic{
                core::SettingsSource::Computed, "message_capacity",
                "configured " + std::to_string(settings.options.message_capacity) +
                    " exceeds logger message capacity " + std::to_string(MessageCapacity)});
        }
    }
    if (!ok) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

} // namespace nexigen::logging
