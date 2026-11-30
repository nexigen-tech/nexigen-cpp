// nexigen::logging — construction-time configuration for Iceoryx2Logger
// (change add-iceoryx2-logger; spec logging/iceoryx2-logger; design D6).
#pragma once

#include <cstdint>
#include <format>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/thread_management.hpp>
#include <nexigen/core/worker_tuning.hpp>
#include <nexigen/logging/log_service_capacity.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/logging/spam_protection_config.hpp>
#include <nexigen/logging/throttle_config.hpp>

namespace nexigen::logging {

/// @brief Construction-time configuration for the shared-memory `Iceoryx2Logger` sink.
///
/// Cold-path aggregate read once by `initialize()`: the service name and app code
/// are copied into fixed buffers, and the publisher, receiver pool, and worker
/// thread are created from these values. Producers never touch the struct; the
/// worker alone publishes `LogFrame`s after initialization.
///
/// @note Spec `logging/iceoryx2-logger`, requirement "Iceoryx2 logger configuration".
struct Iceoryx2LoggerConfig {
    /// @brief Pub/sub service name the daemon subscribes to (at most 511 bytes).
    std::string service_name{"Nexigen/Log/nexigen"};
    /// @brief Canonical application code copied into `LogFrame::app_id`.
    core::AppId app_id{core::AppId::from_literal("NEXG")};
    /// @brief Maximum subscriber/receiver pool size; must equal the shared log-service contract.
    std::uint32_t max_subscribers{static_cast<std::uint32_t>(kLogServiceMaxSubscribers)};
    /// @brief Per-subscriber receiver queue depth in frames; must equal the shared contract.
    std::uint32_t history_size{static_cast<std::uint32_t>(kLogServiceHistoryDepth)};
    /// @brief Severity threshold applied at initialization.
    core::LogLevel initial_level{core::LogLevel::Info};
    /// @brief Window throttle policy; over-limit frames are dropped, never queued.
    ThrottleConfig throttle{};
    /// @brief Anti-spam policy published to the producer before the writer starts.
    SpamProtectionConfig spam_protection{};
    /// @brief Worker thread attributes; an empty CPU set inherits the creator's affinity.
    core::ThreadSpec worker_thread{};
    /// @brief Ceiling of the worker's idle sleep (backoff grows up to it); clamped to
    ///        `[50, 100000]` us.
    ///
    /// Bounds the worker's idle CPU consumption.
    std::uint32_t worker_poll_interval_us{core::WorkerTuning::default_poll_interval_us};

    /// @brief Cold-path diagnostic rendering of every configuration field.
    ///
    /// @return Text containing the service, app code, pool sizes, level, throttle, worker
    ///         spec, and poll ceiling.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const {
        std::string out = "Iceoryx2LoggerConfig(service=" + service_name;
        out += ", app=" + app_id.to_string();
        out += ", subscribers=" + std::to_string(max_subscribers);
        out += ", history=" + std::to_string(history_size);
        out += ", level=" + std::string(core::to_string(initial_level));
        out += ", throttle=" + throttle.to_string();
        out += ", spam_protection=" + spam_protection.to_string();
        out += ", worker_thread=" + worker_thread.to_string();
        out += ", worker_poll_interval_us=" + std::to_string(worker_poll_interval_us) + ")";
        return out;
    }
};

/// @brief Free `to_string` entry point for the iceoryx2 config (mandate 9).
///
/// @param cfg Config to render.
/// @return Exactly `cfg.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror of the member function.
[[nodiscard]] inline std::string to_string(const Iceoryx2LoggerConfig& cfg) {
    return cfg.to_string();
}

/// @brief Cold-path JSON writer for the iceoryx2 logger configuration.
///
/// @param j Destination JSON object; overwritten with the config's field map.
/// @param cfg Config to serialize.
/// @note Project mandate 10; the body lives in `iceoryx2_logger_config.cpp`.
/// @note Spec `logging/iceoryx2-logger`, requirement "Iceoryx2 logger configuration".
void to_json(nlohmann::json& j, const Iceoryx2LoggerConfig& cfg);
/// @brief Cold-path JSON reader with strict document-level semantics.
///
/// Builds into a local copy and assigns `out` only when every present known
/// field validates; a wrong-typed, out-of-range, or unknown-valued field (for
/// example an invalid `app_id` code) leaves the whole config unchanged. Unknown
/// keys are ignored and a non-object document is ignored.
///
/// @param j Source JSON object.
/// @param out Destination config, replaced only when the whole document is valid.
/// @note Project mandate 10; non-throwing under `JSON_NOEXCEPTION=1`.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
void from_json(const nlohmann::json& j, Iceoryx2LoggerConfig& out) noexcept;

/// @brief Map merged settings onto an iceoryx2 logger construction config.
///
/// Copies the initial level and the worker poll interval, inherits the canonical
/// `worker_thread` spec only when the merged settings carry one (clearing CPUs
/// when that spec did not set them, same rule as console), and copies the
/// anti-spam policy. The transport identity is NOT part of logging settings:
/// `service_name`, `app_id`, `max_subscribers`, `history_size`, `throttle` and
/// `rotation` already present in `out` are preserved, so the policy can set the
/// service and application id first and then apply the common fields.
///
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param out Destination config, updated in place; it owns its own strings.
/// @return Always an empty (success) `core::Status`; the signature keeps the
///         uniform settings-mapping shape used by every sink.
/// @note Spec `logging/logging-settings`, requirement "Merged settings apply to
///       logger configuration", scenario "Iceoryx2 config receives common
///       fields".
[[nodiscard]] inline core::Status apply_to(const Settings& settings,
                                           Iceoryx2LoggerConfig& out) noexcept {
    out.initial_level = settings.options.initial_log_level;
    if (settings.worker_thread_set) {
        out.worker_thread = settings.options.worker_thread;
        if (!settings.worker_cpus_set) {
            out.worker_thread.set_cpus(core::CpuSet{});
        }
    }
    out.worker_poll_interval_us = settings.options.worker_poll_interval_us;
    out.spam_protection = settings.options.spam_protection;
    return {};
}

} // namespace nexigen::logging

/// @brief `std::formatter` specialization: the config formats as its diagnostic string.
///
/// Forwards to `std::formatter<std::string_view>` after materializing
/// `to_string()`, so every standard format spec accepted for strings applies.
///
/// @note Project mandate 11 (`std::formatter` for every public value type).
template <>
struct std::formatter<nexigen::logging::Iceoryx2LoggerConfig> : std::formatter<std::string_view> {
    /// @brief Write the config's diagnostic text into the format output.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param cfg Config to render.
    /// @param ctx Format context receiving the text.
    /// @return Iterator past the last written character, as returned by the string formatter.
    /// @note Allocates the temporary diagnostic string; cold path only.
    template <class Ctx>
    auto format(const nexigen::logging::Iceoryx2LoggerConfig& cfg, Ctx& ctx) const {
        const std::string text = cfg.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
