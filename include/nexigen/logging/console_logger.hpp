// nexigen::logging — asynchronous console sink (design D13; multi-producer +
// deferred-format rework: change add-serialization-and-wait-free-logging,
// design D6/D7; spec logging/console-logger).
//
// Pipeline: detail::Producer (per-thread wait-free shard writes) +
// detail::AsyncWorker (std::jthread drain loop). Records carry a DEFERRED
// format: the consumer renders each pack into the sink's pre-allocated line
// scratch (std::vformat_to via the record's type-erased callback), formats
// the plain line, and writes it with raw ::write() to fd 1 / fd 2 —
// deliberately NOT std::cout or stdio, whose lazy initialization, stream
// buffering, and locale state allocate and can block.
//
// Routing (spec "Stream routing by severity"): Verbose/Debug/Info -> stdout;
// Warning/Error/Fatal -> stderr.
//
// The shared producer/worker shell and the logger surface common to every
// async logger live in detail::LoggerCore (change
// extract-logging-logger-core); this class owns only the console config,
// validation and sink start.
//
// MULTI-PRODUCER CONTRACT (spec logging/multi-producer): up to MaxThreads
// (32 default) distinct producer threads may log to one instance; each thread
// owns one SPSC shard and the internal worker is the sole consumer of all of
// them. set_level()/level()/dropped()/pending()/ring_size() are safe from any
// thread (relaxed snapshots — diagnostics only). flush() is a control-plane
// barrier (drain all shards + publish) and sits outside the never-block
// guarantee that binds the record methods.
//
// DROP SEMANTICS (record methods return void; causes counted per shard and
// aggregated by dropped()): buffer-full when the calling thread's shard is
// full, rate-limited never (console configures no throttle), slot-exhausted
// beyond MaxThreads producers. The console sink renders nothing until
// drained, so drops never surface late in the output stream.
//
// Usage rule (see core/result.hpp): never call .value() on a returned Status.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/console_sink.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/logger_core.hpp>
#include <nexigen/logging/logger_options.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging {

/// @brief Immutable validated console-logger configuration (ADR 0113).
///
/// Constructible through the nested `Builder`, validated `from_json` or the
/// `make_validated_console_logger_config()` settings factories (the former raw
/// `ConsoleLoggerConfig` DTO is removed, ADR 0120). Fields are private and
/// read-only; the logger consumes the accessors directly without re-running
/// config invariants.
///
/// @note Spec `logging/validated-config`, requirement "Logger configurations
///       are created as immutable validated values".
class ValidatedConsoleLoggerConfig {
public:
    /// @brief Fluent staged construction of an immutable console-logger configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_policy(LoggerPolicyConfig value) noexcept;
        Builder& set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept;
        [[nodiscard]] core::Result<ValidatedConsoleLoggerConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        LoggerPolicyConfig policy_{};
        nexigen::runtime::ThreadSpec worker_thread_{};

        friend class ValidatedConsoleLoggerConfig;
    };

    ValidatedConsoleLoggerConfig(const ValidatedConsoleLoggerConfig&) = default;
    ValidatedConsoleLoggerConfig& operator=(const ValidatedConsoleLoggerConfig&) = default;
    ValidatedConsoleLoggerConfig(ValidatedConsoleLoggerConfig&&) noexcept = default;
    ValidatedConsoleLoggerConfig& operator=(ValidatedConsoleLoggerConfig&&) noexcept = default;

    /// @brief Parse and validate a console-logger configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedConsoleLoggerConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated shared logger policy.
    [[nodiscard]] const LoggerPolicyConfig& policy() const noexcept { return policy_; }
    /// @brief Validated worker thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept {
        return worker_thread_;
    }

    /// @brief Cold-path diagnostic rendering of the validated config.
    ///
    /// @return The same spelling and field order as the historical console config.
    /// @note Project mandate 9; the body lives in `console_logger_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedConsoleLoggerConfig() noexcept = default;

    LoggerPolicyConfig policy_;
    nexigen::runtime::ThreadSpec worker_thread_;

    friend class Builder;
};

/// @brief Free `to_string` entry point for the validated console config (mandate 9).
///
/// @param cfg Validated config to render.
/// @return Exactly `cfg.to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedConsoleLoggerConfig& cfg) {
    return cfg.to_string();
}

/// @brief Map merged logging settings directly to a validated console config.
[[nodiscard]] core::Result<ValidatedConsoleLoggerConfig>
make_validated_console_logger_config(const Settings& settings,
                                     std::string_view* failure_field = nullptr) noexcept;

/// @brief Map merged settings and an application background pool to a validated console config.
[[nodiscard]] core::Result<ValidatedConsoleLoggerConfig>
make_validated_console_logger_config(const Settings& settings,
                                     const nexigen::runtime::CpuSet& background_cpus,
                                     std::string_view* failure_field = nullptr) noexcept;

/// @brief Write the validated console-logger configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedConsoleLoggerConfig& cfg);

/// @brief Asynchronous wait-free console sink with per-thread SPSC shards.
///
/// Producers only filter, pack and enqueue into their own shard; a single
/// background `std::jthread` (`detail::AsyncWorker`) drains every shard, renders
/// the deferred formats into pre-allocated line scratch and writes raw bytes to
/// fd 1 / fd 2 — deliberately not `std::cout`, whose lazy initialization,
/// buffering and locale state can allocate and block. `Verbose`/`Debug`/`Info`
/// go to stdout, `Warning`/`Error`/`Fatal` to stderr.
///
/// All shard storage and scratch buffers are created during `initialize()`;
/// capacities are fixed for the logger's lifetime and steady-state operation
/// allocates nothing. Non-copyable and non-movable because the shard rings must
/// keep their addresses.
///
/// The record methods, level control, flush/quiescence, drop snapshots and
/// writer diagnostics are inherited from `detail::LoggerCore`; this class adds
/// the console configuration and its sink-specific start arguments.
///
/// @tparam ShardCapacity Records per shard ring; must be a power of two (the ring
///         buffer pins it with a `static_assert`), so aggregate capacity is
///         `capacity() * max_threads()`.
/// @tparam MessageCapacity Inline argument-blob size of each `LogRecord`.
/// @tparam MaxThreads Number of per-thread shards; producers beyond it take the
///         `slot-exhausted` drop path.
/// @tparam M Meter type; unconstrained here so policy declaration headers can
///         name it with a forward-declared meter, with `MeterLike<M>` enforced
///         through the `LoggerCore` base when the class is instantiated.
/// @note Spec `logging/console-logger`, requirement "Asynchronous wait-free
///       console output".
/// @note Spec `logging/multi-producer`, requirement "Pre-allocated per-thread
///       shard array" and requirement "Slot exhaustion drops instead of
///       blocking".
template <std::size_t ShardCapacity = 128, std::size_t MessageCapacity = 128,
          std::size_t MaxThreads = 32, class M = core::NullMeter>
class ConsoleLogger : public detail::LoggerCore<detail::ConsoleSink, ShardCapacity, MessageCapacity,
                                                MaxThreads, M> {
public:
    /// @brief Construction-time configuration accepted by `initialize()`.
    using Config = ValidatedConsoleLoggerConfig;

    /// @brief Construct the logger; `initialize()` must run before logging.
    ConsoleLogger() noexcept = default;
    /// @brief Copy construction is deleted; shard rings are address-pinned.
    ConsoleLogger(const ConsoleLogger&) = delete;
    /// @brief Copy assignment is deleted; shard rings are address-pinned.
    ConsoleLogger& operator=(const ConsoleLogger&) = delete;
    /// @brief Move construction is deleted; shard rings are address-pinned.
    ConsoleLogger(ConsoleLogger&&) = delete;
    /// @brief Move assignment is deleted; shard rings are address-pinned.
    ConsoleLogger& operator=(ConsoleLogger&&) = delete;

    /// @brief Initialize the sink from an immutable validated configuration.
    ///
    /// Uses read-only accessors directly without revalidating config invariants.
    /// Initialization order and diagnostics preserve the historical contract.
    ///
    /// @param cfg Validated construction-time configuration.
    /// @param meter Optional borrowed meter for producer counters.
    /// @return OK once the writer is running; `ErrorCode::SystemError` if clock
    ///         calibration or thread start fails, `ErrorCode::Conflict` when the
    ///         consumer is already running.
    /// @note Spec `logging/validated-config`, requirement "Logger invariants
    ///       have one source and loggers accept validated configs".
    [[nodiscard]] core::Status initialize(const ValidatedConsoleLoggerConfig& cfg,
                                          M* meter = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (const core::Status idle = this->ensure_not_running(); !idle) {
            return this->fail(idle);
        }
        if (const core::Status bound = this->bind_meter(meter); !bound) {
            return this->fail(bound);
        }
        return run_validated(cfg);
    }

    /// @brief Initialize from the merged settings file and environment.
    ///
    /// Retained best-effort settings convenience overload: runs the explicit
    /// capacity check, validates the accepted settings (initial level, poll
    /// interval and anti-spam policy) through
    /// `make_validated_console_logger_config()` and delegates to the validated
    /// overload. The console sink is deliberately unpinned beyond the
    /// application background pool.
    ///
    /// @param settings Merged settings; read-only views are copied into the config
    ///        before `initialize()` consumes it.
    /// @param meter Optional borrowed meter for producer counters; `nullptr`
    ///        (the default) disables counter creation.
    /// @return OK once the writer is running; `ErrorCode::InvalidArgument` when a
    ///         capacity violates this instantiation, otherwise whatever the
    ///         config overload reports.
    /// @note Spec `logging/console-logger`, requirement "Console writer accepts a
    ///       thread specification", scenario "Default console behavior is
    ///       unchanged".
    /// @note Spec `logging/logging-settings`, requirement "Settings initialization
    ///       is uniform across loggers".
    [[nodiscard]] core::Status initialize(const Settings& settings, M* meter = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (const core::Status capacity =
                check_capacity<ShardCapacity, MaxThreads, MessageCapacity>(settings);
            !capacity) {
            return this->fail(capacity);
        }
        std::string_view reason{};
        const core::Result<ValidatedConsoleLoggerConfig> validated =
            make_validated_console_logger_config(settings, &reason);
        if (!validated) {
            return this->fail(std::unexpected(core::ErrorCode::InvalidArgument), reason);
        }
        return initialize(*validated, meter);
    }

    /// @brief Initialize from merged settings and the app-level background pool.
    ///
    /// Maps the merged settings exactly like the settings overload, then sets
    /// a CPU-only `worker_thread` spec from the app-level background pool
    /// before delegating to the config overload.
    /// The console sink has no other placement source.
    ///
    /// @param settings Merged settings; read-only views are copied into the config.
    /// @param background_cpus Application background core pool; empty preserves
    ///        inherited placement.
    /// @param meter Optional borrowed meter for producer counters.
    /// @return OK once the writer is running, otherwise the config overload's failure.
    /// @note Spec `app/runtime`, requirement "Application configures its
    ///       background threads from the pool".
    [[nodiscard]] core::Status initialize(const Settings& settings,
                                          const nexigen::runtime::CpuSet& background_cpus,
                                          M* meter = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (const core::Status capacity =
                check_capacity<ShardCapacity, MaxThreads, MessageCapacity>(settings);
            !capacity) {
            return this->fail(capacity);
        }
        std::string_view reason{};
        const core::Result<ValidatedConsoleLoggerConfig> validated =
            make_validated_console_logger_config(settings, background_cpus, &reason);
        if (!validated) {
            return this->fail(std::unexpected(core::ErrorCode::InvalidArgument), reason);
        }
        return initialize(*validated, meter);
    }

    /// @brief Non-terminal suspension: flush, join worker, release resources.
    [[nodiscard]] core::Status suspend() noexcept {
        if (suspended_) {
            return {};
        }
        if (!this->worker_.running()) {
            return {};
        }
        const core::Status flushed = this->worker_.flush();
        this->worker_.stop();
        suspended_ = true;
        return flushed;
    }

    /// @brief Resume the worker after suspension with the original placement.
    [[nodiscard]] core::Status resume() noexcept {
        if (!resumable_) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (!suspended_) {
            return {};
        }
        const core::Status started = this->start_worker(resume_thread_);
        if (started) {
            suspended_ = false;
        }
        return started;
    }

    /// @brief Terminal quiescence; ends suspension and blocks resume until re-init.
    [[nodiscard]] core::Status quiesce() noexcept {
        const core::Status result = detail::LoggerCore<detail::ConsoleSink, ShardCapacity,
                                                       MessageCapacity, MaxThreads, M>::quiesce();
        suspended_ = false;
        resumable_ = false;
        return result;
    }

    /// @brief Render the logger's state for cold-path diagnostics.
    ///
    /// @return Threshold plus the shard-pool snapshot — shard and message
    ///         capacities, shard count, aggregated pending records, per-cause
    ///         drop totals, the cumulative skipped-record count, and the startup
    ///         rejection text when initialization failed.
    /// @note Mandate 9 (`to_string`), and spec `logging/console-logger`,
    ///       requirement "Console logger diagnostic strings"; `logging/logger-concept`,
    ///       requirement "Diagnostic strings expose startup and skips". Never
    ///       call this on a hot path.
    [[nodiscard]] std::string to_string() const {
        return this->finish_to_string("ConsoleLogger", false);
    }

private:
    /// @brief Start the worker from an already validated config.
    ///
    /// Assumes the caller checked not-running and bound the meter; installs the
    /// policy and starts the writer directly from validated accessors.
    [[nodiscard]] core::Status run_validated(const ValidatedConsoleLoggerConfig& cfg) noexcept {
        const core::Status prepared =
            this->prepare(cfg.policy().worker_poll_interval_us(), cfg.policy().initial_level(),
                          cfg.policy().spam_protection(), nullptr);
        if (!prepared) {
            return this->fail(prepared);
        }
        const nexigen::runtime::ThreadSpec& thread = cfg.worker_thread();
        const core::Status started = this->start_worker(thread);
        if (started) {
            resume_thread_ = thread;
            resumable_ = true;
            suspended_ = false;
        }
        return this->fail(started);
    }

    /// @brief Stored worker thread spec used to recreate the worker on resume.
    nexigen::runtime::ThreadSpec resume_thread_{};
    /// @brief Whether initialization succeeded and resume() can recreate the worker.
    bool resumable_{false};
    /// @brief Whether the logger is currently suspended.
    bool suspended_{false};
};

/// @brief Free helper mirroring `ConsoleLogger::to_string`.
///
/// @tparam ShardCapacity Records per shard ring of the dumped logger.
/// @tparam MessageCapacity Inline argument-blob size of its records.
/// @tparam MaxThreads Number of per-thread shards it owns.
/// @tparam M Meter type of the dumped logger.
/// @param logger Instance to render; safe to call from a third thread.
/// @return The same text as `logger.to_string()`.
/// @note Mandate 9 (`to_string`).
template <std::size_t ShardCapacity, std::size_t MessageCapacity, std::size_t MaxThreads,
          core::concepts::MeterLike M>
[[nodiscard]] std::string
to_string(const ConsoleLogger<ShardCapacity, MessageCapacity, MaxThreads, M>& logger) {
    return logger.to_string();
}

static_assert(concepts::Logger<ConsoleLogger<>>,
              "ConsoleLogger must satisfy the Logger contract (pinned at header level)");

} // namespace nexigen::logging
