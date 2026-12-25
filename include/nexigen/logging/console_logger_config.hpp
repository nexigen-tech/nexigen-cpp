// nexigen::logging — construction-time configuration shared by every
// ConsoleLogger instantiation (spec logging/console-logger).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_tuning.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/logging/spam_protection_config.hpp>

namespace nexigen::logging {

/// @brief Construction-time configuration shared by every `ConsoleLogger` instantiation.
///
/// Cold-path aggregate: `ConsoleLogger::initialize()` reads the level and the
/// worker attributes once, then the writer thread owns them. Producers never
/// touch this struct — runtime level changes go through the logger's own atomic
/// setter instead.
///
/// @note Spec `logging/console-logger`, requirement
///       "Console logger config exposes the poll ceiling".
struct ConsoleLoggerConfig {
    /// @brief Severity threshold applied at initialization.
    core::LogLevel initial_level{core::LogLevel::Info};
    /// @brief Background core pool; an empty set inherits the creator's affinity.
    nexigen::runtime::CpuSet background_cpus{};
    /// @brief Optional background-worker thread specification.
    ///
    /// An empty spec preserves legacy `background_cpus` affinity behavior. When
    /// the spec requests name/scheduler/mode but omits CPUs, `background_cpus`
    /// supplies affinity; explicit CPUs override the pool.
    nexigen::runtime::ThreadSpec worker_thread{};
    /// @brief Ceiling of the worker's idle sleep; clamped to `[50, 100000]` us.
    std::uint32_t worker_poll_interval_us{nexigen::runtime::WorkerTuning::default_poll_interval_us};
    /// @brief Anti-spam policy published to the producer before the writer starts.
    SpamProtectionConfig spam_protection{};

    /// @brief Cold-path diagnostic rendering of the initial threshold and worker settings.
    ///
    /// @return Text of the form `ConsoleLogger::Config(level=<name>,
    ///         background_cpus=<set>, worker_thread=<spec>, worker_poll_interval_us=<n>)`.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const {
        return "ConsoleLogger::Config(level=" + std::string(core::to_string(initial_level)) +
               ", background_cpus=" + background_cpus.to_string() +
               ", worker_thread=" + worker_thread.to_string() +
               ", worker_poll_interval_us=" + std::to_string(worker_poll_interval_us) +
               ", spam_protection=" + spam_protection.to_string() + ")";
    }

    /// @brief Free form via ADL (mandate 9).
    ///
    /// Nested types are non-deducible for template helpers, so a class-scope
    /// friend is the standard discovery route.
    ///
    /// @param cfg Config to render.
    /// @return Exactly `cfg.to_string()`.
    /// @note Project mandate 9.
    [[nodiscard]] friend std::string to_string(const ConsoleLoggerConfig& cfg) {
        return cfg.to_string();
    }
};

/// @brief Cold-path JSON writer for the console configuration.
///
/// @param j Destination JSON object; overwritten with the config's field map.
/// @param cfg Config to serialize.
/// @note Project mandate 10 (JSON for every configuration value type); the body lives in
///       `console_logger_config.cpp`.
void to_json(nlohmann::json& j, const ConsoleLoggerConfig& cfg);
/// @brief Cold-path JSON reader with strict document-level semantics.
///
/// Builds into a local copy and assigns `out` only when every present known
/// field validates; a wrong-typed, out-of-range, or unknown-valued field leaves
/// the whole config unchanged. Unknown keys are ignored and a non-object
/// document is ignored.
///
/// @param j Source JSON object.
/// @param out Destination config, replaced only when the whole document is valid.
/// @note Project mandate 10; non-throwing under `JSON_NOEXCEPTION=1`.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
void from_json(const nlohmann::json& j, ConsoleLoggerConfig& out) noexcept;

/// @brief Map merged settings onto a console logger construction config.
///
/// Copies the initial level and the worker poll interval. Placement
/// (`background_cpus` and `worker_thread`) is supplied by the caller, not by
/// the settings file.
///
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param out Destination config, overwritten in place; it owns its own strings.
/// @return Always an empty (success) `core::Status`; the signature keeps the uniform
///         settings-mapping shape used by every sink.
/// @note Spec `logging/logging-settings`, requirement
///       "Merged settings apply to logger configuration".
[[nodiscard]] inline core::Status apply_to(const Settings& settings,
                                           ConsoleLoggerConfig& out) noexcept {
    detail::apply_common_settings(settings, out.initial_level, out.worker_poll_interval_us,
                                  out.spam_protection);
    return {};
}

} // namespace nexigen::logging
