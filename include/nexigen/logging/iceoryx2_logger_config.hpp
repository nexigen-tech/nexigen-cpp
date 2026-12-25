// nexigen::logging — construction-time configuration for Iceoryx2Logger
// (change add-iceoryx2-logger; spec logging/iceoryx2-logger; design D6).
#pragma once

#include <cstdint>
#include <format>
#include <string>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_tuning.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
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
    ///
    /// Run-scoped (`Nexigen/<run_id>/Log`) when `NEXIGEN_RUN_ID` is set, else the
    /// historical default below.
    std::string service_name{com::run_scoped_service("Log", "Nexigen/Log/nexigen")};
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
    /// @brief Background core pool; an empty set inherits the creator's affinity.
    nexigen::runtime::CpuSet background_cpus{};
    /// @brief Optional background-worker thread specification.
    ///
    /// An empty spec preserves legacy `background_cpus` affinity behavior. When
    /// the spec requests name/scheduler/mode but omits CPUs, `background_cpus`
    /// supplies affinity; explicit CPUs override the pool.
    nexigen::runtime::ThreadSpec worker_thread{};
    /// @brief Ceiling of the worker's idle sleep (backoff grows up to it); clamped to
    ///        `[50, 100000]` us.
    ///
    /// Bounds the worker's idle CPU consumption.
    std::uint32_t worker_poll_interval_us{nexigen::runtime::WorkerTuning::default_poll_interval_us};

    /// @brief Validate the configuration against the active run scope.
    ///
    /// A present `NEXIGEN_RUN_ID` selects strict suite mode: an empty or
    /// malformed variable, an explicit service outside `Nexigen/<run_id>/...`,
    /// or a missing/oversized service name fails with `InvalidArgument`.
    ///
    /// @return Empty status when valid, or `InvalidArgument`.
    /// @note Cold path only.
    [[nodiscard]] core::Status validate() const noexcept {
        if (service_name.empty() || service_name.size() > 511U ||
            service_name.find('\0') != std::string::npos) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!com::run_scope_detail::env_scope_accepts_service(service_name)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (app_id.empty() || max_subscribers != kLogServiceMaxSubscribers ||
            history_size != kLogServiceHistoryDepth) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return worker_thread.validate();
    }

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
        out += ", background_cpus=" + background_cpus.to_string();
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
/// Copies the initial level, worker poll interval, anti-spam policy and the
/// nested `sinks.iceoryx2` settings (`service_name` when non-empty, and
/// `throttle`). Background placement is applied separately from the
/// application-level `background_cpus` pool. The transport identity is NOT
/// part of logging settings: `app_id`, `max_subscribers` and `history_size`
/// already present in `out` are preserved, so the policy can set the service
/// and application id first and then apply the common fields.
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
    detail::apply_common_settings(settings, out.initial_level, out.worker_poll_interval_us,
                                  out.spam_protection);
    if (!settings.sinks.iceoryx2.service_name.empty()) {
        out.service_name = settings.sinks.iceoryx2.service_name;
    }
    out.throttle = settings.sinks.iceoryx2.throttle;
    return {};
}

} // namespace nexigen::logging
