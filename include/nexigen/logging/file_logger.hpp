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
#include <nexigen/logging/file_sink.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/logger_core.hpp>
#include <nexigen/logging/file_logger_config.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/rotation_schedule.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging {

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

    /// @brief Initialize from a complete file configuration.
    ///
    /// Initialization phase, called before any real-time work: validates the
    /// configuration, copies the string views into fixed sink storage, installs
    /// the throttle policy, calibrates the clocks and starts the pinned writer.
    /// An invalid configuration returns `InvalidArgument` WITHOUT starting the
    /// worker.
    ///
    /// @param cfg File configuration: application name, base directory, file
    ///        name, level, throttle, rotation schedule, size limit and worker
    ///        thread spec. Views are copied, so `cfg` may die after the call.
    /// @param meter Optional borrowed meter for producer counters; `nullptr`
    ///        (the default) disables counter creation.
    /// @return OK once the writer is running; `ErrorCode::InvalidArgument` for an
    ///         out-of-bounds path/name, a zero throttle window with throttling
    ///         enabled or a custom rotation with a zero period;
    ///         `ErrorCode::Conflict` when the consumer is already running;
    ///         `ErrorCode::SystemError` when clock calibration or thread start
    ///         fails (a `Required` thread attribute rejection also rolls the
    ///         worker back). Never inspect it via `.value()`.
    /// @note Spec `logging/file-logger`, requirement "Background writer CPU core
    ///       affinity", scenario "Required failure rolls back initialization".
    /// @note Spec `logging/file-logger`, requirement "File logger config exposes
    ///       the poll ceiling".
    [[nodiscard]] core::Status initialize(const Config& cfg, M* meter = nullptr) noexcept {
        this->clear_startup_diagnostic();
        if (const core::Status idle = this->ensure_not_running(); !idle) {
            return this->fail(idle);
        }
        if (const core::Status bound = this->bind_meter(meter); !bound) {
            return this->fail(bound);
        }
        if (const std::string_view reason = config_error(cfg); !reason.empty()) {
            return this->fail(std::unexpected(core::ErrorCode::InvalidArgument), reason);
        }

        detail::FileSink::Settings settings{};
        detail::copy_into(cfg.app_name, settings.app, settings.app_len);
        detail::copy_into(cfg.base_dir, settings.base_dir, settings.base_len);
        detail::copy_into(cfg.file_name, settings.file_name, settings.file_name_len);
        settings.kind = cfg.rotation.kind;
        settings.custom_ns = cfg.rotation.custom_ns;
        settings.max_file_size_bytes = cfg.max_file_size_bytes;
        settings.max_files = cfg.max_files;
        settings.max_total_bytes = cfg.max_total_bytes;

        const core::Status prepared = this->prepare(cfg.worker_poll_interval_us, cfg.initial_level,
                                                    cfg.spam_protection, &cfg.throttle);
        if (!prepared) {
            return this->fail(prepared);
        }
        const nexigen::runtime::ThreadSpec thread =
            detail::effective_worker_thread(cfg.worker_thread, cfg.background_cpus);
        const core::Status started = this->start_worker(thread, settings);
        if (started) {
            resume_thread_ = thread;
            resume_settings_ = settings;
            resumable_ = true;
            suspended_ = false;
        }
        return this->fail(started);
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
    /// @brief Name the first rejected file-config field, or return an empty view.
    ///
    /// The complete configuration gate applied before the worker starts. Every
    /// rejection names the offending field so `startup_diagnostic()` explains
    /// which value was refused.
    ///
    /// @param cfg Configuration to check.
    /// @return The first failing field name (`base_dir`, `file_name`, `app_name`,
    ///         `throttle`, `rotation`, `worker_thread`), or an empty view when
    ///         the config is valid.
    /// @note Spec `logging/file-logger`, requirement "Hitch-free scheduled
    ///       directory rotation" and requirement "Hot-path rate limiting";
    ///       `logging/logger-concept`, requirement "Startup rejection is
    ///       diagnosable".
    [[nodiscard]] static std::string_view config_error(const FileLoggerConfig& cfg) noexcept {
        if (!detail::valid_required_text(cfg.base_dir, 511U)) {
            return "base_dir";
        }
        if (!detail::valid_required_text(cfg.file_name, 63U)) {
            return "file_name";
        }
        if (!detail::valid_optional_text(cfg.app_name, 63U)) {
            return "app_name";
        }
        const std::string_view throttle = detail::throttle_error(cfg.throttle);
        if (!throttle.empty()) {
            return throttle;
        }
        if (cfg.rotation.kind == RotationSchedule::Custom && cfg.rotation.custom_ns == 0ULL) {
            return "rotation";
        }
        if (!cfg.worker_thread.validate().has_value()) {
            return "worker_thread";
        }
        return {};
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
