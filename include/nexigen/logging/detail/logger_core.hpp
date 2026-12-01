// nexigen::logging — shared asynchronous-logger shell (change
// extract-logging-logger-core, design D1-D4).
//
// ConsoleLogger, FileLogger and Iceoryx2Logger own the same pipeline: a
// hot-path detail::Producer (per-thread wait-free shards) drained by one
// detail::AsyncWorker<Sink>. Only configuration, validation, the sink start
// arguments and a few sink-specific accessors differ. This header holds the
// duplicated shell so a cross-cutting change lands once instead of three
// times.
//
// Everything here is internal (`detail`): the public loggers keep their own
// names, template parameters, config types and methods. No virtual functions,
// no heap allocation, and no per-record indirection are introduced — the sink
// stays a concrete compile-time type, so the worker loop keeps direct,
// inlinable calls.
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/detail/async_worker.hpp>
#include <nexigen/logging/detail/format_param.hpp>
#include <nexigen/logging/detail/producer.hpp>
#include <nexigen/logging/dropped_stats.hpp>
#include <nexigen/logging/spam_protection_config.hpp>
#include <nexigen/logging/throttle_config.hpp>

namespace nexigen::logging::detail {

/// @brief Producer type for one logger instantiation.
///
/// Lets a logger name its producer before its base class is formed, which is
/// what `Iceoryx2Sink<Producer>` needs: the sink is templated on the producer
/// it reads drop deltas from.
///
/// @tparam ShardCapacity Records per shard ring.
/// @tparam MessageCapacity Inline argument-blob size of each record.
/// @tparam MaxThreads Number of per-thread shards.
/// @tparam M Meter type; `core::NullMeter` compiles the counters away.
template <std::size_t ShardCapacity, std::size_t MessageCapacity, std::size_t MaxThreads,
          core::concepts::MeterLike M>
using ProducerFor = Producer<ShardCapacity, MessageCapacity, MaxThreads, M>;

/// @brief Shared shell of the asynchronous loggers.
///
/// Owns the producer (hot path) and the worker (single consumer of every
/// shard), and exposes the parts of the logger surface that do not depend on
/// the sink: level control, meter binding, record methods, flush/quiescence,
/// drop snapshots, writer diagnostics and the common diagnostic prefix.
///
/// Derived classes stay responsible for their configuration type, validation,
/// sink settings, sink-specific state, `initialize()` and the rest of
/// `to_string()`. The sink is constructed by `start_worker()` on the worker
/// thread, exactly as before the extraction.
///
/// @tparam Sink Consumer type; must model `core::concepts::LifecycleSink`
///         over the producer's record type.
/// @tparam ShardCapacity Records per shard ring; the ring pins a power of two.
/// @tparam MessageCapacity Inline argument-blob size of each record.
/// @tparam MaxThreads Number of per-thread shards.
/// @tparam M Meter type; `core::NullMeter` (the default for every public
///         logger) creates no counters and compiles the increments away.
template <class Sink, std::size_t ShardCapacity, std::size_t MessageCapacity,
          std::size_t MaxThreads, core::concepts::MeterLike M>
class LoggerCore {
protected:
    /// @brief Shard pool and hot-path producer used by this instantiation.
    using Producer = ProducerFor<ShardCapacity, MessageCapacity, MaxThreads, M>;

    /// @brief Background drain loop; the sole consumer of every shard.
    using Worker = AsyncWorker<Producer, Sink>;

    /// @brief Per-thread shards plus the level/throttle control cells.
    Producer producer_{};
    /// @brief Background drain loop; constructed by `start_worker()`.
    Worker worker_{};

    /// @brief Startup rejection text; empty when initialization succeeded.
    ///
    /// Points at static storage (a literal or the core error-code table) or, for
    /// `Iceoryx2Logger`, at its fixed shape-mismatch buffer. Cleared at the start
    /// of every `initialize()` so a later success cannot expose stale text.
    std::string_view startup_diagnostic_{};

    /// @brief Clear the startup rejection after entering `initialize()`.
    void clear_startup_diagnostic() noexcept { startup_diagnostic_ = {}; }

    /// @brief Publish a stable startup rejection view.
    ///
    /// @param text Borrowed text that outlives the logger; never a temporary.
    void set_startup_diagnostic(std::string_view text) noexcept { startup_diagnostic_ = text; }

    /// @brief Return a failed status while recording why initialization failed.
    ///
    /// Cold path shared by the concrete `initialize()` methods. A status that
    /// carries no error leaves the diagnostic untouched. The reason must point
    /// at static storage (a field-name literal) or be empty, in which case the
    /// canonical error-code name is recorded instead.
    ///
    /// @param status Failed status to return unchanged.
    /// @param reason Field name or other stable reason, or an empty view.
    /// @return The same `status`.
    [[nodiscard]] core::Status fail(core::Status status, std::string_view reason = {}) noexcept {
        if (!status) {
            startup_diagnostic_ = reason.empty() ? core::to_string(status.error()) : reason;
        }
        return status;
    }

    /// @brief Apply the shared producer policy and calibrate the shards.
    ///
    /// Cold path, called from a derived `initialize()` after meter binding and
    /// its own validation: installs the level and anti-spam policy, applies the
    /// optional throttle, calibrates the per-slot stamp sources and stores the
    /// worker poll ceiling. The order is fixed here so the three loggers cannot
    /// drift; the sink is not touched.
    ///
    /// @param poll_interval_us Worker idle poll ceiling in microseconds.
    /// @param level Initial severity threshold.
    /// @param spam Anti-spam policy copied into the shared control cell.
    /// @param throttle Throttle policy to install, or `nullptr` to leave the
    ///        producer's default (console installs no throttle).
    /// @return Empty status, or the calibration failure.
    [[nodiscard]] core::Status prepare(std::uint32_t poll_interval_us, core::LogLevel level,
                                       const SpamProtectionConfig& spam,
                                       const ThrottleConfig* throttle) noexcept {
        producer_.set_level(level);
        producer_.set_spam_protection_config(spam);
        if (throttle != nullptr) {
            producer_.configure_throttle(*throttle);
        }
        const core::Status calibrated = producer_.initialize();
        if (!calibrated) {
            return calibrated;
        }
        worker_.set_tuning(WorkerTuning{.poll_interval_us = poll_interval_us});
        return {};
    }

    /// @brief Start the consumer, constructing the sink on the worker thread.
    ///
    /// @tparam SinkArgs Sink constructor argument types.
    /// @param thread Thread spec applied by the worker itself; an empty spec
    ///        means inherited attributes.
    /// @param sink_args Forwarded to the in-place `Sink` construction.
    /// @return OK once the thread exists; otherwise the thread-spec validation
    ///         error or the worker start error.
    template <class... SinkArgs>
        requires std::constructible_from<Sink, SinkArgs...>
    [[nodiscard]] core::Status start_worker(const core::ThreadSpec& thread,
                                            SinkArgs&&... sink_args) noexcept {
        return worker_.start(producer_, thread, std::forward<SinkArgs>(sink_args)...);
    }

    /// @brief Render the diagnostics every logger shares.
    ///
    /// Produces `"<name>(level=..., shard_capacity=..., shards=...,
    /// message_capacity=..., pending=..., dropped=..."` without the closing
    /// parenthesis, so each logger appends its own suffix and keeps its exact
    /// existing text.
    ///
    /// @param name Logger name shown as the prefix (`ConsoleLogger`, ...).
    /// @return Cold-path diagnostic text; allocates, never call it on a hot
    ///         path.
    [[nodiscard]] std::string core_to_string(std::string_view name) const {
        return std::string(name) + "(level=" + std::string(core::to_string(producer_.level())) +
               ", shard_capacity=" + std::to_string(ShardCapacity) +
               ", shards=" + std::to_string(MaxThreads) +
               ", message_capacity=" + std::to_string(MessageCapacity) +
               ", pending=" + std::to_string(producer_.ring_size()) +
               ", dropped=" + producer_.dropped().to_string();
    }

    /// @brief Render the suffix every logger shares after `core_to_string`.
    ///
    /// Appends `writer_started` (when requested), the cumulative skipped-record
    /// count, the optional startup rejection and the closing parenthesis, so the
    /// concrete loggers' `to_string()` bodies stay byte-identical to their
    /// historical text while the shared suffix lives in one place.
    ///
    /// @param name Logger name shown as the prefix.
    /// @param include_writer Whether the suffix carries `writer_started`.
    /// @return Cold-path diagnostic text; allocates, never call it on a hot path.
    [[nodiscard]] std::string finish_to_string(std::string_view name,
                                               bool include_writer) const {
        std::string out = core_to_string(name);
        if (include_writer) {
            out += ", writer_started=" + std::string(writer_started() ? "true" : "false");
        }
        out += ", skipped=" + std::to_string(skipped_records());
        const std::string_view diagnostic = startup_diagnostic();
        if (!diagnostic.empty()) {
            out += ", startup=" + std::string(diagnostic);
        }
        out += ')';
        return out;
    }

public:
    /// @brief Construct the shell; the derived logger owns initialization.
    LoggerCore() noexcept = default;
    /// @brief Copy construction is deleted; shard rings are address-pinned.
    LoggerCore(const LoggerCore&) = delete;
    /// @brief Copy assignment is deleted; shard rings are address-pinned.
    LoggerCore& operator=(const LoggerCore&) = delete;
    /// @brief Move construction is deleted; shard rings are address-pinned.
    LoggerCore(LoggerCore&&) = delete;
    /// @brief Move assignment is deleted; shard rings are address-pinned.
    LoggerCore& operator=(LoggerCore&&) = delete;

    /// @brief Report the per-shard ring capacity fixed at compile time.
    ///
    /// @return `ShardCapacity`; multiply by `max_threads()` for the aggregate
    ///         pool capacity.
    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return ShardCapacity; }

    /// @brief Report how many producer threads may register a shard.
    ///
    /// @return `MaxThreads`; further threads are dropped and counted as
    ///         `slot_exhausted`.
    [[nodiscard]] static constexpr std::size_t max_threads() noexcept { return MaxThreads; }

    /// @brief Report the inline argument-blob size of each record.
    ///
    /// @return `MessageCapacity` in bytes; bounds the packed argument payload
    ///         carried by a record.
    [[nodiscard]] static constexpr std::size_t message_capacity() noexcept {
        return MessageCapacity;
    }

    /// @brief Install the runtime threshold in the shared relaxed level cell.
    ///
    /// @param new_level Threshold applied to every producer thread; calls below
    ///        it are filtered silently and never reach a shard.
    void set_level(core::LogLevel new_level) noexcept { producer_.set_level(new_level); }

    /// @brief Bind or replace the producer's meter after initialization.
    ///
    /// Cold path; publishes one immutable counter table. A failure leaves the
    /// previous table (or none) in place. A `core::NullMeter` instantiation
    /// accepts any meter and creates no counters. Derived `initialize()`
    /// methods call this before validation, matching the pre-extraction order.
    ///
    /// @tparam Meter Meter type supplied by the caller.
    /// @param meter Borrowed meter, or `nullptr` to leave counters unpublished.
    /// @return Empty status, or the first provider error.
    template <class Meter> [[nodiscard]] core::Status bind_meter(Meter* meter) noexcept {
        if constexpr (std::is_same_v<M, core::NullMeter>) {
            static_cast<void>(meter);
            return {};
        } else if constexpr (std::is_same_v<M, Meter>) {
            return producer_.bind_meter(meter);
        } else {
            static_cast<void>(meter);
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }

    /// @brief Read the active threshold as a third-thread-safe snapshot.
    ///
    /// @return The level last installed through `set_level()`.
    [[nodiscard]] core::LogLevel level() const noexcept { return producer_.level(); }

    /// @brief Explain the last rejected `initialize()`.
    ///
    /// Empty after a successful initialization (or before the first attempt) and
    /// non-empty after a rejection, naming the failing field or the canonical
    /// error-code name. The view remains valid for the logger's lifetime.
    ///
    /// @return Borrowed startup rejection text; never allocates.
    /// @note Cold path only; a stable view, not a synchronization primitive.
    /// @note Spec `logging/logger-concept`, requirement "Startup rejection is
    ///       diagnosable".
    [[nodiscard]] std::string_view startup_diagnostic() const noexcept {
        return startup_diagnostic_;
    }

    /// @brief Snapshot the cumulative sink skips and truncations.
    ///
    /// Forwarded to the sink's optional `skipped_records()` hook; a sink that
    /// tracks no skips reports zero. File scratch overflow and console
    /// rendered/line truncation increment the count.
    ///
    /// @return Monotonic cumulative count, readable from a third thread.
    /// @note Spec `logging/logger-concept`, requirement "Sink skips are
    ///       observable".
    [[nodiscard]] std::size_t skipped_records() const noexcept { return worker_.skipped_records(); }

    /// @brief Explicit-level entry: filter, stamp, pack and enqueue; never blocks.
    ///
    /// The calling thread's own shard receives the record through a single
    /// `try_push`. Nothing is rendered on the producer: the record carries the
    /// format pointer, the caller's location and the packed argument bytes, and
    /// the worker renders later.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param level Severity to record; filtered against the active threshold.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values packed into the record in declaration order.
    template <class... Args>
    void log(core::LogLevel level, detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        producer_.emit(level, fmt, std::forward<Args>(args)...);
    }

    /// @brief Enqueue a `Verbose` record; filtered by the same threshold.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values packed into the record in declaration order.
    template <class... Args>
    void verbose(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        producer_.emit(core::LogLevel::Verbose, fmt, std::forward<Args>(args)...);
    }

    /// @brief Enqueue a `Debug` record; filtered by the same threshold.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values packed into the record in declaration order.
    template <class... Args>
    void debug(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        producer_.emit(core::LogLevel::Debug, fmt, std::forward<Args>(args)...);
    }

    /// @brief Enqueue an `Info` record; filtered by the same threshold.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values packed into the record in declaration order.
    template <class... Args>
    void info(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        producer_.emit(core::LogLevel::Info, fmt, std::forward<Args>(args)...);
    }

    /// @brief Enqueue a `Warning` record; filtered by the same threshold.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values packed into the record in declaration order.
    template <class... Args>
    void warning(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        producer_.emit(core::LogLevel::Warning, fmt, std::forward<Args>(args)...);
    }

    /// @brief Enqueue an `Error` record; filtered by the same threshold.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values packed into the record in declaration order.
    template <class... Args>
    void error(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        producer_.emit(core::LogLevel::Error, fmt, std::forward<Args>(args)...);
    }

    /// @brief Enqueue a `Fatal` record; filtered by the same threshold.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values packed into the record in declaration order.
    template <class... Args>
    void fatal(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        producer_.emit(core::LogLevel::Fatal, fmt, std::forward<Args>(args)...);
    }

    /// @brief Reject initialization while the consumer thread is running.
    ///
    /// Cold-path guard for the concrete `initialize()` methods: a repeated call
    /// is rejected before any meter binding, producer calibration, transport
    /// node creation or sink construction, so the running logger stays intact.
    /// A never-started logger and a logger quiesced through `quiesce()` both have
    /// a joined worker and are allowed to initialize again.
    ///
    /// @return Empty status when the worker is not running; otherwise
    ///         `ErrorCode::Conflict`.
    /// @note Spec `logging/logger-quiescence`, requirement "Quiescence is
    ///       terminal and idempotent", scenario "Initialize while running is
    ///       rejected".
    [[nodiscard]] core::Status ensure_not_running() const noexcept {
        if (worker_.running()) {
            return std::unexpected(core::ErrorCode::Conflict);
        }
        return {};
    }

    /// @brief Control-plane barrier: drain every shard and flush the sink.
    ///
    /// For the console sink the barrier also reports a write failure recorded
    /// since the previous call (a closed stdout/stderr), matching the file
    /// sink's flush contract.
    ///
    /// @return OK when the barrier completed and the sink reported no pending
    ///         failure; `ErrorCode::NotInitialized` when the worker was never
    ///         started, `ErrorCode::SystemError` when it is gone, stuck, or the
    ///         sink recorded a write failure. Never inspect it via `.value()`.
    /// @warning Not a hot-path call: it blocks outside the never-block
    ///          guarantee that binds the record methods.
    [[nodiscard]] core::Status flush() noexcept { return worker_.flush(); }

    /// @brief Explain the last `flush()` attempt on this logger.
    ///
    /// Forwarded to the worker: empty after a successful flush and otherwise
    /// naming the reason (not initialized, busy, timeout, or the sink error
    /// code). The view points at static storage, stays valid for the logger's
    /// lifetime and is readable from a third thread; it is a last-attempt
    /// snapshot shared by every caller, not a per-caller history.
    ///
    /// @return Borrowed diagnostic text; never allocates.
    /// @note Cold path only, like `flush()`.
    /// @note Spec `logging/logger-concept`, requirement "Async loggers expose
    ///       flush failure diagnostics".
    [[nodiscard]] std::string_view flush_diagnostic() const noexcept {
        return worker_.flush_diagnostic();
    }

    /// @brief Stop the consumer after a final drain; the logger object stays alive.
    ///
    /// Flushes every record accepted before the call, then stops and joins the
    /// consumer. The sink is closed by the worker's shutdown path, so no later
    /// record reaches it. Storage, rings and drop accounting stay alive; a
    /// repeated call returns OK without touching the sink.
    ///
    /// @return The flush status, or OK when the worker was never running.
    /// @note A quiesced logger keeps a joined worker, so `ensure_not_running()`
    ///       does not block a later `initialize()`; restart after quiescence
    ///       remains allowed.
    /// @warning Cold path only; blocks until the consumer has drained.
    [[nodiscard]] core::Status quiesce() noexcept {
        if (!worker_.running()) {
            return {};
        }
        const core::Status flushed = worker_.flush();
        worker_.stop();
        return flushed;
    }

    /// @brief Snapshot the aggregated cumulative drop totals across every shard.
    ///
    /// @return Per-cause cumulative totals (`rate_limited`, `buffer_full`,
    ///         `slot_exhausted`, `throttled`) summed over all shards; monotonic
    ///         across summary resets.
    /// @note Third-thread diagnostic: a relaxed snapshot, not synchronization.
    [[nodiscard]] DroppedStats dropped() const noexcept { return producer_.dropped(); }

    /// @brief Snapshot drops not yet carried by an in-stream summary.
    ///
    /// @return Per-cause pending counts (`rate_limited`, `buffer_full`,
    ///         `slot_exhausted`, `throttled`); summary resets clear these cells.
    /// @note Cold-path test/diagnostic surface; not a monotonic counter.
    [[nodiscard]] DroppedStats pending_dropped() const noexcept {
        return producer_.pending_dropped();
    }

    /// @brief Report how many accepted records are still awaiting the worker.
    ///
    /// @return Aggregated shard occupancy at the moment of the call (a
    ///         snapshot; the worker may drain concurrently).
    [[nodiscard]] std::size_t pending() const noexcept { return producer_.ring_size(); }

    /// @brief Test whether the background worker reached its drain loop.
    ///
    /// @return `true` once the worker thread is running.
    [[nodiscard]] bool writer_started() const noexcept { return worker_.writer_started(); }

    /// @brief Report the first error observed while starting the worker.
    ///
    /// @return `ErrorCode::Ok` when the start phase was clean, otherwise the
    ///         first failure (for example `SystemError` from a required
    ///         affinity request). Meaningful after `writer_started()` reports
    ///         the phase finished.
    [[nodiscard]] core::ErrorCode writer_start_code() const noexcept {
        return worker_.writer_start_code();
    }

    /// @brief Report the detailed outcome of applying the worker thread spec.
    ///
    /// @return Reference to the per-attribute apply report owned by the worker;
    ///         valid for the logger's lifetime.
    [[nodiscard]] const core::ThreadApplyReport& writer_thread_report() const noexcept {
        return worker_.writer_thread_report();
    }

    /// @brief Report the CPU mask the worker actually applied.
    ///
    /// @return Effective affinity mask (empty when affinity was inherited).
    [[nodiscard]] std::uint64_t writer_mask() const noexcept { return worker_.writer_mask(); }
};

} // namespace nexigen::logging::detail
