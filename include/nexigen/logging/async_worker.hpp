// nexigen::logging — background consumer machinery (design D8; multi-producer
// rework: change add-serialization-and-wait-free-logging design D7).
//
// One std::jthread per async logger. Responsibilities, all OFF the producers'
// hot paths: batch-drain ALL producer shards (detail::Producer::pop
// round-robins across registered shards, ≤ 16 records per shard per sweep,
// up to 64 records per batch), render each record's deferred format into the
// sink's pre-allocated scratch, hand the line to the Sink (console write /
// JSON file write), answer flush() requests, and drain + flush +
// publish on shutdown.
//
// MULTI-PRODUCER CONTRACT: producers never wait on this thread; the sweep
// fairness bound in pop() prevents one flooded shard from starving others.
// A flush barrier targets the per-shard producer positions captured when the
// worker accepts it, so it completes after the records accepted before that
// snapshot even while producers keep refilling the rings.
//
// IDLE BACKOFF: a consumer that busy-polls empty rings re-reads producers'
// tail cache lines every iteration and slows them down through false sharing
// — the never-block guarantee is the producers', and burning a pinned core
// to poll is not free. The loop therefore does only a few failed sweeps
// (WorkerTuning::spin_budget) before waiting on the flush request counter,
// and the wait timeout grows geometrically (100 us, 200 us, ...) up to
// WorkerTuning::poll_interval_us (LoggerOptions::worker_poll_interval_us,
// default 1 ms). A flush request (or stop) notifies that wait, so an idle
// worker answers a barrier immediately instead of after the poll ceiling;
// records still arrive through the bounded idle backoff.
//
// (Policy implemented by nexigen::runtime::WorkerTuning, shared with the tracing consumer.)
//
// TIMER SLACK: the worker raises its own timer slack to half the poll
// interval (never below the kernel's 50 us default). Idle waits of many
// loggers pinned to one core then expire inside shared windows and are
// coalesced by the kernel into one wake-up burst instead of N separate ones.
// Slack only delays the worker's own wake-ups; producers never wait.
//
// FLUSH HANDSHAKE (two atomics in one padded cell, relaxed/acquire/release
// as noted; the wait loop is control plane, so blocking is allowed):
//   requested: fetch_add(release) by the flushing thread — the release edge
//              publishes everything it had enqueued before asking; the idle
//              condition variable wakes a worker waiting in backoff;
//   drained:   store(release) by the worker AFTER writes+fsync complete for
//              the accepted target of that sequence; acquire-load (or the
//              caller's condition-variable predicate) by the waiter;
//   sync_error: last flush() result code (or 0), combining the latched first
//              sink on_event() failure with the sink flush result; stored
//              relaxed before the drained publication it explains.
// flush() serializes callers with a control-plane mutex, so each caller reads
// the status of its own barrier. It is therefore "all records accepted before
// this call are durable", and it surfaces file-layer failures as
// ErrorCode::SystemError (spec logging/file-logger "Flush surfaces write
// failure"). One deadline bounds BOTH the mutex acquisition (try_lock_until)
// and the barrier wait, so a second caller never inherits the first caller's
// full budget. A stuck worker still hits the default 10 s escape hatch.
//
// LAST-FLUSH DIAGNOSTIC: a cold-path failure enum plus one error byte explain
// why the latest attempt failed ("not initialized", busy, timeout, or the
// sink ErrorCode); a successful flush clears it. The snapshot is shared by the
// logger's callers, not a per-caller history.
//
// OWNERSHIP: start() takes a reference to the logger's Producer (stable:
// loggers are non-movable by design) and constructs the Sink in place.
// Destruction order matters: the jthread member is declared last so it is
// destroyed first — std::jthread requests stop + joins, and the final drain
// in run() still sees the producer and sink alive.
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_thread.hpp>
#include <nexigen/runtime/worker_tuning.hpp>
#include <nexigen/logging/record_sink_concept.hpp>

namespace nexigen::logging::detail {

/// @brief Idle-behaviour knobs live in core (shared with the tracing consumer).
///
/// Alias exported so logger internals and tests name the same policy type the
/// worker applies: spin budget, geometric sleep ceiling, and timer slack.
using nexigen::runtime::WorkerTuning;

/// @brief Consumer thread + drain loop + flush handshake over a Sink interface.
///
/// One instance per async logger, owning one `nexigen::runtime::WorkerThread`. Producers
/// never wait on it: the worker drains every registered shard round-robin in
/// bounded batches, renders deferred formats into sink-owned scratch on this
/// thread, and answers flush barriers between sweeps.
///
/// Sink contract: `core::concepts::LifecycleSink<Sink, record_type>` —
/// `start()`/`on_event()`/`flush()`/`stop()`, all noexcept. The worker inspects
/// the `Status` from every `on_event()` call: the first failure since the
/// previous `flush()` is latched on the worker thread and surfaced by that
/// flush as `ErrorCode::SystemError` (or the sink's exact code), then cleared.
/// Draining continues after a failed event. A sink MAY additionally expose
/// `on_batch_end() noexcept`; the worker invokes it after every non-empty batch
/// and after the shutdown drain, so batch-aware sinks can amortize work without
/// changing the record surface.
///
/// @tparam Producer Sharded producer type; must expose `record_type`, `pop()`,
///         and `synthesize_flush_summary()`.
/// @tparam Sink Consumer-side sink constructed in place by `start()`; must
///         satisfy `detail::RecordSink<Sink, record_type>`.
/// @note Spec `logging/multi-producer`, requirement "Consumer drains every
///       active shard"; idle policy is `logging/file-logger`, requirement
///       "Background writer uses the shared idle-backoff policy".
template <class Producer, class Sink>
    requires RecordSink<Sink, typename Producer::record_type>
class AsyncWorker {
    /// @brief Record type carried by the producer's shards.
    using record_type = typename Producer::record_type;

    /// @brief Records drained per worker batch before the batch boundary.
    ///
    /// Measured baseline at 64 with the logging throughput benchmarks (Release,
    /// `-O3 -march=native -flto`): file ~3.5–4.1M, console ~4.8M, iceoryx2
    /// ~2.8–3.1M records/s. Changing the batch size is a separate measured
    /// change, not a speculative tweak.
    static constexpr std::size_t record_batch_capacity = 64;

    /// @brief Default escape-hatch deadline for one flush barrier.
    ///
    /// A worker that is gone or stuck (or a sink that never returns) is
    /// abandoned after this much wall-clock time; the caller returns
    /// `ErrorCode::SystemError`. A healthy worker reaches a finite target.
    /// `set_flush_timeout()` may shorten it for tests.
    static constexpr std::chrono::seconds default_flush_timeout{10};

    /// @brief Escape-hatch deadline for one flush barrier, as configured.
    ///
    /// Read on the control plane only, once per `flush()` call when its deadline
    /// is computed; written through `set_flush_timeout()`.
    std::chrono::steady_clock::duration flush_timeout_{default_flush_timeout};

    /// @brief Why the latest flush attempt failed (empty on success).
    ///
    /// Cold-path discriminator behind `flush_diagnostic()`; never touched by
    /// the producer, the worker drain or the sink data path.
    enum class FlushFailure : std::uint8_t {
        None,           ///< No pending failure (last attempt succeeded).
        NotInitialized, ///< `flush()` ran before the worker started.
        Busy,           ///< The serialization lock was not free by the deadline.
        Timeout,        ///< The barrier was not published by the deadline.
        SinkError       ///< The published barrier carried a sink error.
    };

    /// @brief Last flush failure reason, published release by the setter.
    std::atomic<FlushFailure> flush_failure_{FlushFailure::None};
    /// @brief `ErrorCode + 1` for `SinkError` (0 == no sink code).
    ///
    /// Stored relaxed BEFORE the enum is published with release, so an acquire
    /// load of the enum also sees the accompanying code.
    std::atomic<std::uint8_t> flush_failure_code_{0};

    /// @brief Flush sequencing plus the last flush error, on one line.
    ///
    /// A single padded cache line keeps the two sequence counters and the error
    /// byte off the drain loop's data lines. The ordering rules are: request
    /// with `fetch_add(release)`, publish with `store(release)` after
    /// writes+fsync, and read with `acquire`.
    struct alignas(64) FlushCell {
        std::atomic<std::uint64_t> requested{}; ///< flushing threads fetch_add (release)
        std::atomic<std::uint64_t> drained{};   ///< worker store after sync (release)
        std::atomic<std::uint8_t> sync_error{}; ///< ErrorCode+1, 0 == clean
        /// Padding so the cell owns exactly one cache line.
        std::uint8_t pad_[47]{};
    } flush_{};
    static_assert(sizeof(FlushCell) == 64, "FlushCell must own exactly one cache line");

    /// @brief Serializes `flush()` callers so each owns its barrier status.
    ///
    /// Control plane only: held for the whole call, from the request through the
    /// status read, so no other caller can request, publish or consume
    /// `flush_.sync_error` while the owner waits. Timed so a second caller can
    /// bound its acquisition by the same deadline as its barrier wait. Never
    /// taken by a producer or by the worker's record path.
    std::timed_mutex flush_mutex_{};

    /// @brief Guards the caller's condition-variable wait handoff.
    ///
    /// Separate from `flush_mutex_` because `condition_variable::wait_until`
    /// releases its mutex while blocked: serialization must survive the wait.
    /// The worker takes it briefly before notifying so a publish cannot be lost
    /// between the predicate check and the block.
    std::mutex flush_wait_mutex_{};
    /// @brief Wakes the (single, serialized) `flush()` caller on publish.
    std::condition_variable flush_cv_{};

    /// @brief Idle-wait mutex for the worker's timed backoff.
    ///
    /// Used only while the worker is idle: `flush()`/`stop()` acquire it briefly
    /// before notifying, so a request cannot be lost between the worker's
    /// predicate check and its wait. Never on the producer or record path.
    std::mutex idle_mutex_{};
    /// @brief Wakes the idle worker for a flush request, stop, or poll timeout.
    std::condition_variable idle_cv_{};

    Producer* producer_{};       ///< owned by the logger; stable address
    WorkerTuning tuning_{};      ///< set_tuning() before start(); read by the worker only
    std::optional<Sink> sink_{}; ///< constructed by start()

    /// @brief First sink event failure since the last flush, encoded as
    ///        `ErrorCode + 1` (0 == none).
    ///
    /// Worker-thread only: the drain loops write it and `publish_sync` consumes
    /// and clears it, all on the consumer thread, so a plain byte is sufficient.
    /// Only the first failure is kept; later events do not replace it.
    std::uint8_t pending_event_error_{0};

    /// @brief Worker-side hooks installed into `nexigen::runtime::WorkerThread`.
    ///
    /// The thread wrapper applies the `ThreadSpec`, then calls `on_start()` and
    /// `run()` on the consumer thread. `self` points back to the owning
    /// `AsyncWorker`, whose lifetime encloses the thread's.
    struct Body {
        /// Owning worker; outlives the thread.
        AsyncWorker* self{nullptr};

        /// @brief Start hook: construct-free sink startup on the worker thread.
        ///
        /// @return The sink's `start()` status, or
        ///         `ErrorCode::NotInitialized` when no sink was emplaced.
        [[nodiscard]] core::Status on_start() noexcept {
            return self->sink_.has_value() ? self->sink_->start()
                                           : std::unexpected(core::ErrorCode::NotInitialized);
        }

        /// @brief Thread entry point: run the drain loop until stop is requested.
        ///
        /// @param stop Stop token supplied by `nexigen::runtime::WorkerThread`.
        void run(std::stop_token stop) noexcept { self->run_loop(stop); }
    };

    /// @brief Worker thread; declared LAST so it joins before `sink_`/`producer_` die.
    nexigen::runtime::WorkerThread<Body>
        worker_{}; ///< LAST member: joins before sink_/producer_ die

    /// @brief Signal an optional batch boundary to the sink.
    ///
    /// Sinks MAY expose `on_batch_end() noexcept`; the worker invokes it after
    /// every non-empty bounded batch, after the flush-time summary record, and
    /// after the shutdown drain. The `if constexpr` probe requires `noexcept`, so
    /// a sink with a throwing hook is treated as having no hook and is never
    /// called from the `noexcept` worker (spec contract); sinks without the hook
    /// stay source-compatible.
    ///
    /// @param sink Consumer sink the batch was delivered to.
    /// @note Spec `logging/multi-producer`, requirement "Consumer sink
    ///       contract" (batch-aware sinks receive the batch boundary).
    static void call_batch_end(Sink& sink) noexcept {
        if constexpr (requires {
                          { sink.on_batch_end() } noexcept;
                      }) {
            sink.on_batch_end();
        }
    }

    /// @brief Latch the first sink event failure since the previous flush.
    ///
    /// Worker thread only. `on_event` already reports delivery failures; this
    /// records the first one as `ErrorCode + 1` (0 == none) so `publish_sync`
    /// can surface it through the flush barrier without a per-sink flag. Later
    /// failures before the next flush do not replace the first one.
    ///
    /// @param event Status returned by `Sink::on_event`.
    /// @note Spec `logging/multi-producer`, requirement "Consumer sink
    ///       contract" (a sink event failure is surfaced by the next flush).
    void latch_event_status(const core::Status& event) noexcept {
        if (!event && pending_event_error_ == 0U) {
            pending_event_error_ =
                static_cast<std::uint8_t>(static_cast<std::uint8_t>(event.error()) + 1U);
        }
    }

    /// @brief Wake a worker waiting in idle backoff, without losing the wake.
    ///
    /// Acquiring `idle_mutex_` synchronizes with the worker's predicate/wait
    /// handoff: the request counter was already advanced before this call, so the
    /// worker either observes it in the predicate or is already blocked and gets
    /// the notification. Control plane only.
    void wake_idle() noexcept {
        { std::lock_guard<std::mutex> lock{idle_mutex_}; }
        idle_cv_.notify_all();
    }

    /// @brief Publish the reason for the latest flush attempt.
    ///
    /// Cold control plane only. The code cell is stored relaxed first, then the
    /// reason with release, so `flush_diagnostic()`'s acquire load of the reason
    /// also observes the matching code.
    ///
    /// @param failure Reason to publish; `None` clears the diagnostic.
    /// @param code `ErrorCode + 1` for `SinkError`, otherwise ignored.
    void set_flush_failure(FlushFailure failure, std::uint8_t code = 0U) noexcept {
        flush_failure_code_.store(code, std::memory_order_relaxed);
        flush_failure_.store(failure, std::memory_order_release);
    }

    /// @brief Capture the accepted sequence for a pending flush barrier, if any.
    ///
    /// Reads the request counter; a request newer than the drained sequence (and
    /// newer than an already-active target) snapshots every shard's accepted
    /// positions and marks the barrier active. A newer request supersedes an
    /// abandoned target, so a caller that timed out never blocks a later one.
    ///
    /// @param targets Output capture target, filled when a barrier is accepted.
    /// @param active_seq Accepted barrier sequence, updated on acceptance.
    /// @param flush_active Barrier-active flag, set on acceptance.
    /// @note Spec `logging/multi-producer`, requirement "Flush barrier targets
    ///       the accepted sequence".
    void accept_pending_barrier(typename Producer::FlushTargets& targets, std::uint64_t& active_seq,
                                bool& flush_active) noexcept {
        const std::uint64_t req = flush_.requested.load(std::memory_order_acquire);
        if (req > flush_.drained.load(std::memory_order_relaxed) &&
            (!flush_active || req > active_seq)) {
            targets = producer_->capture_flush_targets();
            active_seq = req;
            flush_active = true;
        }
    }

    /// @brief Publish a barrier whose captured target was reached, if active.
    ///
    /// When a barrier is active and every shard consumed its captured target,
    /// publishes the barrier and clears the active flag.
    ///
    /// @param sink Consumer sink the barrier summary is delivered to.
    /// @param targets Captured flush targets to test against.
    /// @param active_seq Barrier sequence to publish.
    /// @param flush_active Barrier-active flag; cleared when the barrier fires.
    /// @return `true` when a barrier was published.
    /// @note Spec `logging/multi-producer`, requirement "Flush barrier targets
    ///       the accepted sequence".
    [[nodiscard]] bool publish_if_drained(Sink& sink,
                                          const typename Producer::FlushTargets& targets,
                                          std::uint64_t active_seq, bool& flush_active) noexcept {
        if (flush_active && producer_->drained_to(targets)) {
            publish_barrier(sink, active_seq);
            flush_active = false;
            return true;
        }
        return false;
    }

    /// @brief Pop up to `record_batch_capacity` records into the sink.
    ///
    /// Drains the round-robin shard pool into the consumer sink, latching the
    /// first event failure since the previous flush.
    ///
    /// @param sink Consumer sink receiving each drained record.
    /// @param rec Reused record storage; filled on each successful pop.
    /// @return Number of records delivered (0 when every shard is empty).
    /// @note Spec `logging/multi-producer`, requirement "Consumer drains every
    ///       active shard".
    std::size_t drain_batch(Sink& sink, record_type& rec) noexcept {
        std::size_t n = 0;
        while (n < record_batch_capacity && producer_->pop(rec)) {
            latch_event_status(sink.on_event(rec));
            ++n;
        }
        return n;
    }

    /// @brief Idle backoff: wait on the request counter until work or stop.
    ///
    /// A flush request or stop wakes the wait immediately; the timeout keeps the
    /// producer poll cadence for records that arrive while idle.
    ///
    /// @param st Stop token observed by the predicate.
    /// @param observed Request counter value captured before waiting.
    /// @param idle Consecutive empty-sweep count driving the geometric backoff.
    /// @param poll_max_us Idle poll ceiling in microseconds.
    /// @param spin_budget Failed sweeps tolerated before sleeping.
    void wait_for_work(std::stop_token st, std::uint64_t observed, std::uint64_t idle,
                       std::uint64_t poll_max_us, std::uint64_t spin_budget) noexcept {
        std::unique_lock<std::mutex> idle_lock{idle_mutex_};
        idle_cv_.wait_for(
            idle_lock,
            std::chrono::microseconds(WorkerTuning::backoff_us(idle - spin_budget, poll_max_us)),
            [&] {
                return st.stop_requested() ||
                       flush_.requested.load(std::memory_order_acquire) != observed;
            });
    }

    /// @brief Shutdown: drain, final batch boundary, sync, and stop the sink.
    ///
    /// Drains every record still queued, signals one final batch boundary,
    /// synchronizes once and publishes the final sequence, then stops the sink.
    ///
    /// @param sink Consumer sink being closed.
    /// @param rec Reused record storage for the final drain.
    void drain_and_stop(Sink& sink, record_type& rec) noexcept {
        while (producer_->pop(rec)) {
            latch_event_status(sink.on_event(rec));
        }
        call_batch_end(sink);
        publish_sync(flush_.requested.load(std::memory_order_relaxed));
        sink.stop();
    }

    /// @brief Consumer body: batch drain, flush answers, idle backoff, shutdown.
    ///
    /// Each sweep first accepts a pending barrier by capturing the per-shard
    /// producer positions. It then pops up to 64 records across all shards (the
    /// pool's own round-robin gives at most 16 per shard), resetting the idle
    /// counter on any progress. Once the shards reach the captured target the
    /// worker synthesizes at most one drop summary on this thread, signals the
    /// batch boundary, and publishes the sequence; records accepted after the
    /// snapshot never extend that barrier. When the ring is momentarily empty it
    /// starts waiting on the request counter instead of sleeping, so a flush or a
    /// stop wakes it immediately. The timer slack is widened once at loop entry
    /// so co-located idle workers coalesce wake-ups. On stop it drains everything
    /// still queued, signals one final batch boundary, synchronizes once,
    /// publishes the final sequence, and stops the sink.
    ///
    /// @param st Stop token polled once per sweep.
    /// @note Spec `logging/multi-producer`, requirements "Flush barrier targets
    ///       the accepted sequence", "Flush wakes an idle worker", "Flush
    ///       failures are bounded and diagnosable" (a newer request supersedes
    ///       an abandoned target), and "Consumer drains every active shard";
    ///       idle policy is `logging/console-logger`, requirement "Background
    ///       writer uses the shared idle-backoff policy".
    void run_loop(std::stop_token st) noexcept {
        if (!sink_.has_value()) {
            return;
        }
        Sink& sink = *sink_;
        const std::uint64_t poll_max_us = WorkerTuning::clamp_poll_us(tuning_.poll_interval_us);
        const std::uint64_t spin_budget = tuning_.spin_budget;
        WorkerTuning::apply_timer_slack(poll_max_us);

        record_type rec{};
        typename Producer::FlushTargets targets{};
        std::uint64_t active_seq = 0;
        bool flush_active = false;
        std::uint64_t idle = 0;
        while (!st.stop_requested()) {
            accept_pending_barrier(targets, active_seq, flush_active);
            if (publish_if_drained(sink, targets, active_seq, flush_active)) {
                idle = 0;
                continue;
            }
            if (drain_batch(sink, rec) != 0U) {
                idle = 0;
                call_batch_end(sink);
                static_cast<void>(publish_if_drained(sink, targets, active_seq, flush_active));
                continue;
            }
            if (++idle <= spin_budget) {
                continue;
            }
            const std::uint64_t observed = flush_.requested.load(std::memory_order_acquire);
            wait_for_work(st, observed, idle, poll_max_us, spin_budget);
        }
        drain_and_stop(sink, rec);
    }

    /// @brief Answer one accepted barrier: summary, batch boundary, sync.
    ///
    /// Runs on the worker thread once the shards reached the captured target.
    /// Synthesizes at most one drop summary (delivered straight to the sink, no
    /// ring push), signals that summary as its own batch, then publishes the
    /// sequence so the owning `flush()` caller can read its status.
    ///
    /// @param sink Consumer sink the summary is delivered to.
    /// @param seq Barrier sequence being satisfied.
    /// @note Spec `logging/multi-producer`, requirement "Drop summaries are
    ///       synthesized by the worker".
    void publish_barrier(Sink& sink, std::uint64_t seq) noexcept {
        record_type summary{};
        if (producer_->synthesize_flush_summary(summary)) {
            latch_event_status(sink.on_event(summary));
            call_batch_end(sink); // the summary is its own non-empty batch
        }
        publish_sync(seq);
    }

    /// @brief Synchronize the sink and publish the drained sequence.
    ///
    /// Runs on the worker thread only. Takes and clears the latched sink event
    /// error, calls `sink.flush()`, and publishes the combined result (`ErrorCode
    /// + 1`, or 0 for OK) with relaxed order. An earlier event failure wins over
    /// a later flush failure. Then publishes `seq` with release so a waiter that
    /// acquire-loads it also sees the error byte and every write the sync
    /// covered, and wakes every serialized waiter through `flush_cv_`. No thread
    /// waits on `drained` directly, so the publication is not notified. The next
    /// flush therefore starts from a clean latch.
    ///
    /// @param seq Request sequence being satisfied; stored into `flush_.drained`.
    /// @note Spec `logging/multi-producer`, requirement "Consumer sink contract"
    ///       and `logging/file-logger`, requirement "Flush synchronizes the
    ///       file".
    void publish_sync(std::uint64_t seq) noexcept {
        if (!sink_.has_value()) {
            return;
        }
        Sink& sink = *sink_;
        std::uint8_t error = pending_event_error_;
        pending_event_error_ = 0U;
        const core::Status sync = sink.flush();
        if (!sync && error == 0U) {
            error = static_cast<std::uint8_t>(static_cast<std::uint8_t>(sync.error()) + 1U);
        }
        flush_.sync_error.store(error, std::memory_order_relaxed);
        flush_.drained.store(seq, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock{flush_wait_mutex_};
        } // hand off to the waiting caller before announcing
        flush_cv_.notify_all();
    }

public:
    /// @brief Default-construct an idle worker with no producer or sink.
    AsyncWorker() noexcept = default;
    /// @brief Request stop, wake an idle worker, and join before members die.
    ///
    /// The worker may be waiting on the flush request counter; the notify makes
    /// it observe the stop token promptly, and the join preserves the
    /// drain/flush-before-member-destruction order.
    ~AsyncWorker() noexcept {
        worker_.request_stop();
        wake_idle();
        worker_.join();
    }
    /// @brief Copying is deleted: the worker owns a thread and flush cell.
    AsyncWorker(const AsyncWorker&) = delete;
    /// @brief Copy assignment is deleted: the worker owns a thread and flush cell.
    AsyncWorker& operator=(const AsyncWorker&) = delete;
    /// @brief Moving is deleted: `Body` holds a pointer to this object.
    AsyncWorker(AsyncWorker&&) = delete;
    /// @brief Move assignment is deleted: `Body` holds a pointer to this object.
    AsyncWorker& operator=(AsyncWorker&&) = delete;

    /// @brief Install idle-behaviour knobs for the next start.
    ///
    /// Must be called BEFORE `start()`: the worker reads them once, on its own
    /// thread, after thread creation.
    ///
    /// @param tuning Poll ceiling, spin budget and related idle policy.
    /// @note Spec `logging/logger-options`, requirement "LoggerOptions defines
    ///       the engine configuration" (`worker_poll_interval_us` ceiling).
    void set_tuning(const WorkerTuning& tuning) noexcept { tuning_ = tuning; }

    /// @brief Start the background consumer and construct the sink in place.
    ///
    /// Validates the thread spec, stores the producer pointer, emplaces the sink
    /// from `sink_args`, then starts the worker. The producer must outlive the
    /// worker (it is a member of the same logger object). The thread spec is
    /// applied by the worker itself; an empty spec means inherited attributes.
    ///
    /// @tparam Args Sink constructor argument types.
    /// @param producer Producer whose shards this worker drains; stored by
    ///        pointer and not owned.
    /// @param thread_spec Affinity/name/scheduling spec for the worker.
    /// @param sink_args Forwarded to the in-place `Sink` construction.
    /// @return OK once the thread exists; otherwise the thread-spec validation
    ///         error, `ErrorCode::Conflict` when a consumer is already running
    ///         (a live sink is never replaced), or the worker start error. Pin
    ///         and sink start results are published separately in the snapshot
    ///         cell (`writer_started()`/`writer_start_code()`/`writer_mask()`).
    /// @note Spec `logging/file-logger`, requirement "Background writer CPU core
    ///       affinity"; a failed worker start resets the sink so no half-built
    ///       object survives.
    template <class... Args>
        requires std::constructible_from<Sink, Args...>
    [[nodiscard]] core::Status start(Producer& producer,
                                     const nexigen::runtime::ThreadSpec& thread_spec,
                                     Args&&... sink_args) noexcept {
        return start_impl(producer, thread_spec, 0U, std::forward<Args>(sink_args)...);
    }

    /// @brief Start the worker with an explicit stack size.
    ///
    /// Used by sinks that cross into a foreign runtime at startup and need more
    /// stack than the small background default. The size is fixed for the
    /// worker's lifetime.
    ///
    /// @tparam Args Sink constructor argument types.
    /// @param producer Producer owned by the logger; stable address.
    /// @param thread_spec Attributes applied by the worker on its own thread.
    /// @param stack_size Thread stack size in bytes; `0` selects the small
    ///        background default.
    /// @param sink_args Forwarded to the in-place `Sink` construction.
    /// @return OK once the thread exists, otherwise the spec/start error.
    template <class... Args>
        requires std::constructible_from<Sink, Args...>
    [[nodiscard]] core::Status
    start_with_stack(Producer& producer, const nexigen::runtime::ThreadSpec& thread_spec,
                     std::size_t stack_size, Args&&... sink_args) noexcept {
        return start_impl(producer, thread_spec, stack_size, std::forward<Args>(sink_args)...);
    }

    /// @brief Shared start body for the default and explicit-stack entrances.
    ///
    /// @tparam Args Sink constructor argument types.
    /// @param producer Producer owned by the logger; stable address.
    /// @param thread_spec Attributes applied by the worker.
    /// @param stack_size Thread stack size in bytes; `0` selects the default.
    /// @param sink_args Forwarded to the in-place `Sink` construction.
    /// @return OK once the thread exists, otherwise the spec/start error.
    template <class... Args>
        requires std::constructible_from<Sink, Args...>
    [[nodiscard]] core::Status start_impl(Producer& producer,
                                          const nexigen::runtime::ThreadSpec& thread_spec,
                                          std::size_t stack_size, Args&&... sink_args) noexcept {
        const core::Status valid = thread_spec.validate();
        if (!valid) {
            return valid;
        }
        if (worker_.joinable()) {
            // Defense in depth: never replace a live sink under a running
            // worker, even if a caller bypasses the logger-level guard.
            return std::unexpected(core::ErrorCode::Conflict);
        }
        producer_ = &producer;
        sink_.emplace(std::forward<Args>(sink_args)...);
        const core::Status started = worker_.start(thread_spec, Body{this}, stack_size);
        if (!started) {
            sink_.reset(); // the worker never ran the start hook
            return started;
        }
        return {};
    }

    /// @brief Install a shorter flush deadline (test hook, cold path only).
    ///
    /// Lets a suite exercise the busy/timeout escape hatches without waiting the
    /// production default of `default_flush_timeout` (10 s). Each `flush()` reads
    /// it once when it computes its deadline, so a caller already waiting keeps
    /// the deadline it started with.
    ///
    /// @param timeout Deadline applied to the next `flush()` calls.
    void set_flush_timeout(std::chrono::steady_clock::duration timeout) noexcept {
        flush_timeout_ = timeout;
    }

    /// @brief Control-plane drain barrier; waits for sink-synchronized records.
    ///
    /// Serializes concurrent callers with `flush_mutex_`, increments the request
    /// sequence with release (publishing everything this thread enqueued before
    /// asking), notifies the idle worker, then waits on the drained counter until
    /// the worker publishes at least that sequence with release. The worker
    /// targets the per-shard accepted positions captured when it accepted the
    /// barrier, so a continuously producing shard cannot extend this call.
    /// ONE deadline bounds both the serialization wait (`try_lock_until`) and the
    /// barrier wait (`wait_until`): a caller that loses the serialization race
    /// spends only the remaining budget instead of blocking for the current
    /// owner's full `flush_timeout_`. Each caller reads the status of its own
    /// barrier: no other flush can consume the shared error cell while this call
    /// owns it.
    ///
    /// @return OK when every record accepted before the call is durable; the
    ///         first sink `on_event()` failure since the previous flush (or the
    ///         last flush error for a file-layer failure), reported once and
    ///         then cleared; `ErrorCode::NotInitialized` when the worker is not
    ///         running; `ErrorCode::SystemError` when the serialization lock or
    ///         the barrier is still pending at the deadline.
    /// @warning This is a blocking control-plane call, explicitly outside the
    ///          never-block guarantee that binds producer logging.
    /// @note Spec `logging/multi-producer`, requirements "Flush barrier targets
    ///       the accepted sequence", "Concurrent flush callers own their
    ///       status", "Flush wakes an idle worker", and "Flush failures are
    ///       bounded and diagnosable"; failure surfacing is `logging/file-logger`,
    ///       requirement "Flush synchronizes the file".
    [[nodiscard]] core::Status flush() noexcept {
        if (!worker_.joinable()) {
            set_flush_failure(FlushFailure::NotInitialized);
            return std::unexpected(core::ErrorCode::NotInitialized); // not started yet
        }
        const auto deadline = std::chrono::steady_clock::now() + flush_timeout_;
        std::unique_lock<std::timed_mutex> serial{flush_mutex_, std::defer_lock};
        if (!serial.try_lock_until(deadline)) { // another caller owns the deadline
            set_flush_failure(FlushFailure::Busy);
            return std::unexpected(core::ErrorCode::SystemError);
        }
        const std::uint64_t seq = flush_.requested.fetch_add(1U, std::memory_order_release) + 1U;
        wake_idle();
        std::unique_lock<std::mutex> wait_lock{flush_wait_mutex_};
        const bool drained = flush_cv_.wait_until(wait_lock, deadline, [this, seq] {
            return flush_.drained.load(std::memory_order_acquire) >= seq;
        });
        if (!drained) { // worker gone/stuck: escape hatch inside the same budget
            set_flush_failure(FlushFailure::Timeout);
            return std::unexpected(core::ErrorCode::SystemError);
        }
        const std::uint8_t err = flush_.sync_error.load(std::memory_order_acquire);
        if (err != 0U) {
            set_flush_failure(FlushFailure::SinkError, err);
            return std::unexpected(static_cast<core::ErrorCode>(err - 1U));
        }
        set_flush_failure(FlushFailure::None);
        return {};
    }

#if defined(NEXIGEN_LOGGING_TESTING)
    /// @brief Test-only observation of the accepted flush request sequence.
    ///
    /// Lets tests wait for a concurrent `flush()` request to be recorded instead
    /// of guessing with a fixed sleep. Compiled only into the logging test target.
    /// @return Latest requested barrier sequence.
    [[nodiscard]] std::uint64_t flush_request_count_for_test() const noexcept {
        return flush_.requested.load(std::memory_order_acquire);
    }
#endif

    /// @brief Explain the last flush attempt.
    ///
    /// Empty after a successful flush (or before the first attempt) and otherwise
    /// names the reason: `"not initialized"`, `"another flush is in progress"`,
    /// `"flush timed out"`, or the sink's `ErrorCode` spelling. The returned view
    /// points at static storage and stays valid for the process lifetime; it is a
    /// last-attempt snapshot readable from a third thread, not a per-caller
    /// history.
    ///
    /// @return Borrowed diagnostic text; never allocates.
    /// @note Spec `logging/logger-concept`, requirement "Async loggers expose
    ///       flush failure diagnostics".
    [[nodiscard]] std::string_view flush_diagnostic() const noexcept {
        switch (flush_failure_.load(std::memory_order_acquire)) {
            case FlushFailure::None:           return {};
            case FlushFailure::NotInitialized: return "not initialized";
            case FlushFailure::Busy:           return "another flush is in progress";
            case FlushFailure::Timeout:        return "flush timed out";
            case FlushFailure::SinkError:      {
                const std::uint8_t code = flush_failure_code_.load(std::memory_order_relaxed);
                if (code == 0U) {
                    return {};
                }
                return core::to_string(static_cast<core::ErrorCode>(code - 1U));
            }
        }
        return {};
    }

    /// @brief Whether the consumer thread is currently running.
    ///
    /// The snapshot is derived from `nexigen::runtime::WorkerThread::joinable()`, so it turns
    /// false only after `stop()` has joined the thread. Unlike `writer_started()`
    /// it is not a start-time latch: a worker that was started and then stopped
    /// reports `false`.
    ///
    /// @return `true` while the owned consumer thread has not been joined.
    /// @note Cold path only; used by logger quiescence to stay idempotent.
    [[nodiscard]] bool running() const noexcept { return worker_.joinable(); }

    /// @brief Explicitly stop the consumer after its final drain; idempotent.
    ///
    /// Requests the stop token, notifies the idle wait so the worker does not
    /// sit out the poll ceiling, and joins the thread. The worker's shutdown path
    /// drains every queued record, answers the last flush barrier, and calls
    /// `Sink::stop()`, so the sink is closed exactly once. The worker object and
    /// its sink stay alive: this is a quiesce, not a destroy. Safe when no thread
    /// is running.
    ///
    /// @note Cold path only, outside the producer's never-block guarantee.
    /// @note Spec `logging/logger-quiescence`, requirement "Quiescence stops the
    ///       consumer and keeps the logger alive"; `logging/multi-producer`,
    ///       requirement "Flush wakes an idle worker" (stop wakes it as well).
    void stop() noexcept {
        worker_.request_stop();
        wake_idle();
        worker_.join();
    }

    /// @brief Snapshot the cumulative sink skips and truncations.
    ///
    /// Sinks MAY expose `std::size_t skipped_records() const noexcept`; the
    /// `if constexpr` probe keeps sinks without the hook source-compatible and
    /// reports zero for them. The sink object is constructed before the thread
    /// starts and is never replaced while it runs, while the counters are
    /// atomic, so a third-thread read is safe.
    ///
    /// @return Cumulative count, monotonic for the logger's lifetime; zero when
    ///         no sink is emplaced or the sink tracks no skips.
    /// @note Spec `logging/logger-concept`, requirement "Sink skips are
    ///       observable".
    [[nodiscard]] std::size_t skipped_records() const noexcept {
        if (!sink_.has_value()) {
            return 0;
        }
        if constexpr (requires { sink_->skipped_records(); }) {
            return sink_->skipped_records();
        }
        return 0;
    }

    /// @brief Pollable start snapshot: has the worker published readiness?
    ///
    /// @return `true` once the thread exists and the start hook has finished.
    /// @note Spec `logging/file-logger`, requirement "Background writer CPU core
    ///       affinity" (start outcome is observable without touching the thread).
    [[nodiscard]] bool writer_started() const noexcept {
        return worker_.joinable() && worker_.ready();
    }
    /// @brief Start-code snapshot for initialize-time validation and tests.
    ///
    /// @return The worker's published start code (`ErrorCode`), or the default
    ///         code while not started.
    [[nodiscard]] core::ErrorCode writer_start_code() const noexcept {
        return worker_.start_code();
    }
    /// @brief Immutable thread-attribute application report.
    ///
    /// @return Report describing which affinity/scheduler attributes were
    ///         applied; valid after `writer_started()`.
    /// @note Spec `logging/file-logger`, requirement "Background writer CPU core
    ///       affinity" (best-effort failures stay visible).
    [[nodiscard]] const nexigen::runtime::ThreadApplyReport& writer_thread_report() const noexcept {
        return worker_.report();
    }
    /// @brief Affinity mask as observed by the worker after startup.
    ///
    /// Verification surface for design D15: tests compare this against the
    /// configured mask instead of reaching into `std::jthread` handles.
    ///
    /// @return Effective CPU mask observed on the worker thread.
    /// @note Spec `logging/file-logger`, requirement "Background writer CPU core
    ///       affinity".
    [[nodiscard]] std::uint64_t writer_mask() const noexcept { return worker_.mask(); }
};

} // namespace nexigen::logging::detail
