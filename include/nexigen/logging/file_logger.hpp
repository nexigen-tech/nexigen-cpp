// nexigen::logging — asynchronous wait-free JSON-lines file logger (design.md
// D8-D15, spec logging/file-logger).
//
// Shape: the producer hot path is the shared detail::Producer (level filter →
// shard slot → stamp → throttle window → cached tid → pack → try_push on the
// thread's OWN shard — never blocking, never allocating, bounded steps).
// Everything expensive and OS-touching — UTC calibration, DEFERRED FORMAT
// RENDERING, JSON escaping, directory rotation, fsync, and CPU affinity —
// lives on one background std::jthread (detail::AsyncWorker) that pins
// itself first thing (background_cpus) and then round-robin drains ALL
// producer shards in batches into "<base_dir>/<period-label>/<file_name>".
//
// Drop story (spec): over-throttle -> rate-limited counter; ring-full ->
// buffer-full counter; no shard slot -> slot-exhausted counter (all counted,
// none returned). On the next window transition with pending drops the
// producer synthesizes a Warning record reporting the exact per-cause counts
// (design D9) — it costs one bounded push per window at most, and never
// re-tries in a loop.
//
// CONTRACT (spec logging/multi-producer): up to MaxThreads distinct producer
// threads per instance (per-thread SPSC shards; the internal worker is the
// sole consumer of all of them). level()/dropped()/pending()/writer_*() are
// third-thread safe — relaxed SNAPSHOTS, diagnostics only. flush() is the
// control-plane barrier (drain ALL shards + offset re-sample + fsync),
// outside the never-block guarantee that binds the record methods.
//
// Result usage rule: branch on has_value(), never call .value().
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/file_sink.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/logger_core.hpp>
#include <nexigen/logging/logger_options.hpp>
#include <nexigen/logging/rotation_config.hpp>
#include <nexigen/logging/throttle_config.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/rotation_schedule.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging {

/// @brief Immutable validated file-logger configuration (ADR 0113).
///
/// Constructible through the nested `Builder`, validated `from_json` or the
/// `make_validated_file_logger_config()` settings factory (the former raw
/// `FileLoggerConfig` DTO is removed, ADR 0120). Every field is stored privately
/// and exposed through read-only accessors; the logger initialized from this
/// value uses the accessors directly without re-running config invariants.
///
/// @note Spec `logging/validated-config`, requirement "Logger configurations
///       are created as immutable validated values".
class ValidatedFileLoggerConfig {
public:
    /// @brief Fluent staged construction of an immutable file-logger configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_app_name(std::string value) noexcept;
        Builder& set_base_dir(std::string value) noexcept;
        Builder& set_file_name(std::string value) noexcept;
        Builder& set_policy(LoggerPolicyConfig value) noexcept;
        Builder& set_throttle(ThrottleConfig value) noexcept;
        Builder& set_file(FileLogPolicy value) noexcept;
        Builder& set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept;
        [[nodiscard]] core::Result<ValidatedFileLoggerConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string app_name_{"nexigen"};
        std::string base_dir_{};
        std::string file_name_{"app.jsonl"};
        LoggerPolicyConfig policy_{};
        ThrottleConfig throttle_{};
        FileLogPolicy file_{};
        nexigen::runtime::ThreadSpec worker_thread_{};

        friend class ValidatedFileLoggerConfig;
    };

    ValidatedFileLoggerConfig(const ValidatedFileLoggerConfig&) = default;
    ValidatedFileLoggerConfig& operator=(const ValidatedFileLoggerConfig&) = default;
    ValidatedFileLoggerConfig(ValidatedFileLoggerConfig&&) noexcept = default;
    ValidatedFileLoggerConfig& operator=(ValidatedFileLoggerConfig&&) noexcept = default;

    /// @brief Parse and validate a file-logger configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedFileLoggerConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated application name (at most 63 bytes, no NUL).
    [[nodiscard]] std::string_view app_name() const noexcept { return app_name_; }
    /// @brief Validated required output root directory (1..511 bytes, no NUL).
    [[nodiscard]] std::string_view base_dir() const noexcept { return base_dir_; }
    /// @brief Validated active file name (1..63 bytes, no NUL).
    [[nodiscard]] std::string_view file_name() const noexcept { return file_name_; }
    /// @brief Validated shared logger policy.
    [[nodiscard]] const LoggerPolicyConfig& policy() const noexcept { return policy_; }
    /// @brief Validated window throttle policy.
    [[nodiscard]] const ThrottleConfig& throttle() const noexcept { return throttle_; }
    /// @brief Validated file log policy (rotation, size and retention).
    [[nodiscard]] const FileLogPolicy& file() const noexcept { return file_; }
    /// @brief Validated worker thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept {
        return worker_thread_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as the historical logger config.
    /// @note Project mandate 9; the body lives in `file_logger_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedFileLoggerConfig() noexcept = default;

    std::string app_name_;
    std::string base_dir_;
    std::string file_name_;
    LoggerPolicyConfig policy_;
    ThrottleConfig throttle_;
    FileLogPolicy file_;
    nexigen::runtime::ThreadSpec worker_thread_;

    friend class Builder;
};

/// @brief Free `to_string` entry point for the validated file config (mandate 9).
///
/// @param cfg Validated config to render.
/// @return Exactly `cfg.to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedFileLoggerConfig& cfg) {
    return cfg.to_string();
}

/// @brief Map merged logging settings directly to a validated file-logger config.
[[nodiscard]] core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const Settings& settings,
                                  std::string_view* failure_field = nullptr) noexcept;

/// @brief Write the validated file-logger configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedFileLoggerConfig& cfg);

/// @brief Asynchronous wait-free JSON-lines file sink with per-thread SPSC shards.
///
/// The producer hot path is the shared `detail::Producer`: level filter, shard
/// slot, stamp, throttle window, cached thread id, argument pack, `try_push` on
/// the calling thread's OWN shard — bounded steps, no allocation, no blocking.
/// Everything OS-touching lives on one pinned background `std::jthread`
/// (`detail::AsyncWorker`): UTC calibration, deferred format rendering, JSON
/// escaping, directory/size rotation and `fsync`. Records are appended as one
/// JSON object per line under `"<base_dir>/<period-label>/<file_name>"`.
///
/// Drops are counted per cause and never returned: over-throttle is
/// `rate_limited`, a full ring is `buffer_full`, a missing shard slot is
/// `slot_exhausted`. On the next window transition with pending drops the
/// producer synthesizes one bounded warning record naming the exact counts.
///
/// Delivery problems on the writer are surfaced by the inherited `flush()`: a
/// record skipped because its JSON line exceeded the fixed scratch, a failed
/// period open, or a failed size-segment open returns `ErrorCode::SystemError`
/// from the next `flush()` and clears the pending flag for the call after it.
///
/// All ring, path and scratch storage exists after `initialize()`; steady-state
/// operation allocates nothing. Non-copyable and non-movable because the shard
/// rings must keep their addresses.
///
/// The record methods, level control, flush/quiescence, drop snapshots and
/// writer diagnostics are inherited from `detail::LoggerCore`; this class adds
/// the file configuration, its validation, the rotation/size sink settings and
/// the sink-specific diagnostics.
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
/// @note Spec `logging/file-logger`, requirement "Asynchronous wait-free
///       JSON-lines file output".
/// @note Spec `logging/multi-producer`, requirement "Pre-allocated per-thread
///       shard array".
template <std::size_t ShardCapacity = 128, std::size_t MessageCapacity = 128,
          std::size_t MaxThreads = 32, class M = core::NullMeter>
class FileLogger
    : public detail::LoggerCore<detail::FileSink, ShardCapacity, MessageCapacity, MaxThreads, M> {
public:
    /// @brief Construction-time configuration accepted by `initialize()`.
    using Config = ValidatedFileLoggerConfig;

    /// @brief Construct the logger; `initialize()` must run before logging.
    FileLogger() noexcept = default;
    /// @brief Copy construction is deleted; shard rings are address-pinned.
    FileLogger(const FileLogger&) = delete;
    /// @brief Copy assignment is deleted; shard rings are address-pinned.
    FileLogger& operator=(const FileLogger&) = delete;
    /// @brief Move construction is deleted; shard rings are address-pinned.
    FileLogger(FileLogger&&) = delete;
    /// @brief Move assignment is deleted; shard rings are address-pinned.
    FileLogger& operator=(FileLogger&&) = delete;

    /// @brief Initialize from an immutable validated file configuration.
    ///
    /// Uses the read-only validated accessors directly; config invariants are
    /// not revalidated because the nested builder, validated `from_json` and
    /// settings factory validate before creating the value. Initialization
    /// order and diagnostics preserve the historical initialization contract:
    /// not-running, meter binding, policy preparation, clock calibration and
    /// worker start.
    ///
    /// @param cfg Validated file configuration.
    /// @param meter Optional borrowed meter for producer counters.
    /// @return OK once the writer is running, or the first startup failure.
    /// @note Spec `logging/validated-config`, requirement "Logger invariants
    ///       have one source and loggers accept validated configs".
    [[nodiscard]] core::Status initialize(const ValidatedFileLoggerConfig& cfg,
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
    /// capacity check, validates the merged options through
    /// `make_validated_file_logger_config()` into a temporary validated config
    /// and delegates to the validated overload. String views inside that
    /// temporary alias `settings` only for this call; the sink copies them into
    /// its own fixed buffers.
    ///
    /// @param settings Merged settings produced by the settings layer.
    /// @param meter Optional borrowed meter for producer counters; `nullptr`
    ///        (the default) disables counter creation.
    /// @return OK once the writer is running; `ErrorCode::InvalidArgument` when a
    ///         capacity or mapped value violates the logger's limits, otherwise
    ///         whatever the config overload reports.
    /// @note Spec `logging/logging-settings`, requirement "Merged settings apply
    ///       to logger configuration".
    [[nodiscard]] core::Status initialize(const Settings& settings, M* meter = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (const core::Status capacity =
                check_capacity<ShardCapacity, MaxThreads, MessageCapacity>(settings);
            !capacity) {
            return this->fail(capacity);
        }
        std::string_view reason{};
        const core::Result<ValidatedFileLoggerConfig> validated =
            make_validated_file_logger_config(settings, &reason);
        if (!validated) {
            return this->fail(std::unexpected(core::ErrorCode::InvalidArgument), reason);
        }
        return initialize(*validated, meter);
    }

    /// @brief Non-terminal suspension: flush accepted records, join the worker, release resources.
    ///
    /// Distinct from terminal `quiesce()`: a later `resume()` recreates the
    /// worker from the stored original configuration. Idempotent while suspended.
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

    /// @brief Resume the worker after `suspend()` with the original configuration.
    [[nodiscard]] core::Status resume() noexcept {
        if (!resumable_) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (!suspended_) {
            return {};
        }
        const core::Status started = this->start_worker(resume_thread_, resume_settings_);
        if (started) {
            suspended_ = false;
        }
        return started;
    }

    /// @brief Terminal quiescence; ends any suspension and blocks resume until re-init.
    [[nodiscard]] core::Status quiesce() noexcept {
        const core::Status result = detail::LoggerCore<detail::FileSink, ShardCapacity,
                                                       MessageCapacity, MaxThreads, M>::quiesce();
        suspended_ = false;
        resumable_ = false;
        return result;
    }

    /// @brief Render the logger's state for cold-path diagnostics.
    ///
    /// @return Threshold plus the shard-pool and writer snapshot — shard and
    ///         message capacities, shard count, aggregated pending records,
    ///         per-cause drop totals, whether the writer started, the cumulative
    ///         skipped-record count, and the startup rejection text when
    ///         initialization failed.
    /// @note Mandate 9 (`to_string`), and spec `logging/file-logger`, requirement
    ///       "File logger vocabulary diagnostic strings"; `logging/logger-concept`,
    ///       requirement "Diagnostic strings expose startup and skips". Never
    ///       call this on a hot path.
    [[nodiscard]] std::string to_string() const {
        return this->finish_to_string("FileLogger", true);
    }

private:
    /// @brief Start the worker from an already validated config.
    ///
    /// Assumes the caller checked not-running and bound the meter; copies the
    /// validated string views into fixed sink storage, prepares the policy and
    /// starts the worker.
    [[nodiscard]] core::Status run_validated(const ValidatedFileLoggerConfig& cfg) noexcept {
        detail::FileSink::Settings settings{};
        detail::copy_into(cfg.app_name(), settings.app, settings.app_len);
        detail::copy_into(cfg.base_dir(), settings.base_dir, settings.base_len);
        detail::copy_into(cfg.file_name(), settings.file_name, settings.file_name_len);
        settings.kind = cfg.file().rotation().kind();
        settings.custom_ns = cfg.file().rotation().custom_ns();
        settings.max_file_size_bytes = cfg.file().max_file_size_bytes();
        settings.max_files = cfg.file().max_files();
        settings.max_total_bytes = cfg.file().max_total_bytes();

        const core::Status prepared =
            this->prepare(cfg.policy().worker_poll_interval_us(), cfg.policy().initial_level(),
                          cfg.policy().spam_protection(), &cfg.throttle());
        if (!prepared) {
            return this->fail(prepared);
        }
        const nexigen::runtime::ThreadSpec& thread = cfg.worker_thread();
        const core::Status started = this->start_worker(thread, settings);
        if (started) {
            resume_thread_ = thread;
            resume_settings_ = settings;
            resumable_ = true;
            suspended_ = false;
        }
        return this->fail(started);
    }

    /// @brief Stored sink settings used to recreate the worker on resume.
    detail::FileSink::Settings resume_settings_{};
    /// @brief Stored worker thread spec used to recreate the worker on resume.
    nexigen::runtime::ThreadSpec resume_thread_{};
    /// @brief Whether initialization succeeded and resume() can recreate the worker.
    bool resumable_{false};
    /// @brief Whether the logger is currently suspended.
    bool suspended_{false};
};

/// @brief Free helper mirroring `FileLogger::to_string`.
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
to_string(const FileLogger<ShardCapacity, MessageCapacity, MaxThreads, M>& logger) {
    return logger.to_string();
}

// The `logging::concepts::Logger<FileLogger<...>>` pin lives in
// tests/logging/null_logger_test.cpp (two instantiations): including the concept
// header here kept the whole concept closure in every consumer of this logger,
// and the file logger's width target needs it gone.

} // namespace nexigen::logging
