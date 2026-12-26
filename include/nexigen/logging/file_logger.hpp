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

/// @brief Construction-time configuration for the asynchronous JSON-lines file sink.
///
/// Cold-path aggregate read once by `FileLogger::initialize()`: every string view
/// is copied into a fixed writer-owned buffer, and lengths beyond those buffers
/// are rejected rather than truncated. After initialization the writer thread
/// owns all of these values, so producers never read or mutate them.
///
/// @note Spec `logging/file-logger`, requirement
///       "Asynchronous wait-free JSON-lines file output".
struct FileLoggerConfig {
    /// @brief Application name written to the JSON `app` field (at most 63 bytes).
    std::string app_name{"nexigen"};
    /// @brief Required output root directory (at most 511 bytes).
    std::string base_dir{};
    /// @brief Active file name inside each period directory (at most 63 bytes).
    std::string file_name{"app.jsonl"};
    /// @brief Shared logger policy: initial level, poll ceiling and anti-spam.
    LoggerPolicyConfig policy{};
    /// @brief Window throttle policy; `enabled = false` adds no hot-path work.
    ThrottleConfig throttle{};
    /// @brief File log policy: rotation schedule, size limit and retention.
    FileLogPolicy file{};
    /// @brief Optional background-worker thread specification.
    ///
    /// Placement is canonical through this `ThreadSpec`; a CPU-only spec
    /// expresses the former background pool, and an empty spec inherits the
    /// creator's placement.
    nexigen::runtime::ThreadSpec worker_thread{};

    /// @brief Cold-path diagnostic rendering of every policy field.
    ///
    /// @return Text containing the app/base/file names, level, size and retention
    ///         limits, throttle, rotation and worker thread spec.
    /// @note Project mandate 9 (`to_string` on every public value type); the
    ///       body lives in `file_logger_config.cpp`.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` entry point for the file logger config (mandate 9).
///
/// @param cfg Config to render.
/// @return Exactly `cfg.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror of the member function.
[[nodiscard]] inline std::string to_string(const FileLoggerConfig& cfg) {
    return cfg.to_string();
}

/// @brief Immutable validated file-logger configuration (ADR 0113).
///
/// Constructible only through `make_validated_file_logger_config()`: the raw
/// `FileLoggerConfig` remains an untrusted construction DTO. Every field is
/// stored privately and exposed through read-only accessors; the logger
/// initialized from this value uses the accessors directly without re-running
/// config invariants.
///
/// @note Spec `logging/validated-config`, requirement "Logger configurations
///       are created as immutable validated values".
class ValidatedFileLoggerConfig {
public:
    ValidatedFileLoggerConfig(const ValidatedFileLoggerConfig&) = default;
    ValidatedFileLoggerConfig& operator=(const ValidatedFileLoggerConfig&) = default;
    ValidatedFileLoggerConfig(ValidatedFileLoggerConfig&&) noexcept = default;
    ValidatedFileLoggerConfig& operator=(ValidatedFileLoggerConfig&&) noexcept = default;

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
    /// @return The same field order and spelling as `FileLoggerConfig::to_string()`.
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

    friend core::Result<ValidatedFileLoggerConfig>
    make_validated_file_logger_config(const FileLoggerConfig&, std::string_view*) noexcept;
};

/// @brief Free `to_string` entry point for the validated file config (mandate 9).
///
/// @param cfg Validated config to render.
/// @return Exactly `cfg.to_string()`.
[[nodiscard]] inline std::string to_string(const ValidatedFileLoggerConfig& cfg) {
    return cfg.to_string();
}

/// @brief Validate a raw file logger config into an immutable value.
///
/// Applies the single shared file-config invariant rules (path/name bounds,
/// throttle, custom rotation period and worker thread spec) in their canonical
/// field order. Failure leaves no partially validated value.
///
/// @param cfg Raw construction DTO to validate.
/// @param failure_field Optional sink receiving the offending field token on
///        failure (for example `"base_dir"`, `"throttle"` or `"worker_thread"`).
/// @return The immutable validated config, or `ErrorCode::InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const FileLoggerConfig& cfg,
                                  std::string_view* failure_field = nullptr) noexcept;

/// @brief Cold-path JSON writer for the file logger configuration.
///
/// @param j Destination JSON object; overwritten with the config's field map.
/// @param cfg Config to serialize.
/// @note Project mandate 10; the body lives in `file_logger_config.cpp`.
void to_json(nlohmann::json& j, const FileLoggerConfig& cfg);

/// @brief Cold-path JSON reader with strict document-level semantics.
///
/// Builds into a local copy and assigns `out` only when every present known
/// field validates; a wrong-typed, out-of-range, or unknown-valued field leaves
/// the whole config unchanged. Unknown keys are ignored and a non-object
/// document is ignored. Legacy `background_cpus` is accepted into
/// `worker_thread` when no explicit CPU request is present.
///
/// @param j Source JSON object.
/// @param out Destination config, replaced only when the whole document is valid.
/// @note Project mandate 10; non-throwing under `JSON_NOEXCEPTION=1`.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
void from_json(const nlohmann::json& j, FileLoggerConfig& out) noexcept;

/// @brief Map merged settings onto a file logger construction config.
///
/// Copies the mapped level, poll ceiling, size limit and anti-spam policy;
/// the destination owns its strings. Retention limits and `worker_thread` keep
/// their caller-set values (no settings key exists for them).
///
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param out Destination config, overwritten in place.
/// @return Empty `core::Status` on success, or `ErrorCode::InvalidArgument` when a mapped
///         value violates the file logger's fixed-buffer limits.
/// @note Spec `logging/logging-settings`, requirement
///       "Merged settings apply to logger configuration"; the body lives in
///       `file_logger_config.cpp`.
[[nodiscard]] core::Status apply_to(const Settings& settings, FileLoggerConfig& out) noexcept;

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
    using Config = FileLoggerConfig;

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
    /// not revalidated because only `make_validated_file_logger_config()` can
    /// create the value. Initialization order and diagnostics match the raw
    /// config overload: not-running, meter binding, policy preparation, clock
    /// calibration and worker start.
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

    /// @brief Initialize from a complete raw file configuration.
    ///
    /// Compatibility overload: validates the raw DTO through the shared factory
    /// and then delegates to the validated initializer, preserving the exact
    /// `InvalidArgument`/field diagnostic behavior.
    ///
    /// @param cfg Raw file configuration.
    /// @param meter Optional borrowed meter for producer counters.
    /// @return OK once the writer is running; the first validation/startup failure.
    /// @note Spec `logging/validated-config`, scenario "Legacy raw-config
    ///       initializers delegate safely".
    [[nodiscard]] core::Status initialize(const Config& cfg, M* meter = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (const core::Status idle = this->ensure_not_running(); !idle) {
            return this->fail(idle);
        }
        if (const core::Status bound = this->bind_meter(meter); !bound) {
            return this->fail(bound);
        }
        std::string_view reason{};
        const core::Result<ValidatedFileLoggerConfig> validated =
            make_validated_file_logger_config(cfg, &reason);
        if (!validated) {
            return this->fail(std::unexpected(core::ErrorCode::InvalidArgument), reason);
        }
        return run_validated(*validated);
    }

    /// @brief Initialize from the merged settings file and environment.
    ///
    /// Runs the explicit capacity check, maps every supported option into a
    /// temporary `FileLoggerConfig` and delegates to the config overload. String
    /// views inside that temporary alias `settings` only for this call; the sink
    /// copies them into its own fixed buffers.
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
        FileLoggerConfig cfg{};
        if (const core::Status mapped =
                detail::map_settings<ShardCapacity, MaxThreads, MessageCapacity>(settings, cfg);
            !mapped) {
            return this->fail(mapped);
        }
        return initialize(cfg, meter);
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
        settings.kind = cfg.file().rotation.kind;
        settings.custom_ns = cfg.file().rotation.custom_ns;
        settings.max_file_size_bytes = cfg.file().max_file_size_bytes;
        settings.max_files = cfg.file().max_files;
        settings.max_total_bytes = cfg.file().max_total_bytes;

        const core::Status prepared =
            this->prepare(cfg.policy().worker_poll_interval_us, cfg.policy().initial_level,
                          cfg.policy().spam_protection, &cfg.throttle());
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

    /// @brief Name the first rejected file-config field, or return an empty view.
    ///
    /// Compatibility helper delegating to the shared validation factory.
    ///
    /// @param cfg Configuration to check.
    /// @return The first failing field name, or an empty view when valid.
    [[nodiscard]] static std::string_view config_error(const FileLoggerConfig& cfg) noexcept {
        std::string_view reason{};
        const core::Result<ValidatedFileLoggerConfig> validated =
            make_validated_file_logger_config(cfg, &reason);
        return validated ? std::string_view{} : reason;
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
