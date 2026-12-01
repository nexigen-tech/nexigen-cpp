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
// (Policy implemented by core::WorkerTuning, shared with the tracing consumer.)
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
// failure"). A stuck worker still hits the 10 s escape hatch.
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
#include <thread>
#include <utility>

#include <nexigen/core/result.hpp>
#include <nexigen/core/thread_management.hpp>
#include <nexigen/core/worker_thread.hpp>
#include <nexigen/core/worker_tuning.hpp>
#include <nexigen/logging/detail/affinity.hpp>
#include <nexigen/logging/detail/record_sink_concept.hpp>

namespace nexigen::logging::detail {

/// @brief Idle-behaviour knobs live in core (shared with the tracing consumer).
///
/// Alias exported so logger internals and tests name the same policy type the
/// worker applies: spin budget, geometric sleep ceiling, and timer slack.
using core::WorkerTuning;

/// @brief Consumer thread + drain loop + flush handshake over a Sink interface.
///
/// One instance per async logger, owning one `core::WorkerThread`. Producers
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

    /// @brief Escape-hatch deadline for one flush barrier.
    ///
    /// A worker that is gone or stuck (or a sink that never returns) is
    /// abandoned after this much wall-clock time; the caller returns
    /// `ErrorCode::SystemError`. A healthy worker reaches a finite target.
    static constexpr std::chrono::seconds flush_timeout{10};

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

    /// @brief Serializes `flush()` callers so each owns its barrier status.
    ///
    /// Control plane only: held for the whole call, from the request through the
    /// status read, so no other caller can request, publish or consume
    /// `flush_.sync_error` while the owner waits. Never taken by a producer or by
    /// the worker's record path.
    std::mutex flush_mutex_{};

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

    /// @brief Worker-side hooks installed into `core::WorkerThread`.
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
        /// @param stop Stop token supplied by `core::WorkerThread`.
        void run(std::stop_token stop) noexcept { self->run_loop(stop); }
    };

    /// @brief Worker thread; declared LAST so it joins before `sink_`/`producer_` die.
    core::WorkerThread<Body> worker_{}; ///< LAST member: joins before sink_/producer_ die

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
    ///       the accepted sequence", "Flush wakes an idle worker", and "Consumer
    ///       drains every active shard"; idle policy is
    ///       `logging/console-logger`, requirement "Background writer uses the
    ///       shared idle-backoff policy".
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
            // Accept a pending barrier by snapshotting the accepted sequence at
            // this instant. Any record accepted later is drained by the normal
            // loop or the next barrier, never by this one.
            if (!flush_active) {
                const std::uint64_t req = flush_.requested.load(std::memory_order_acquire);
                if (req > flush_.drained.load(std::memory_order_relaxed)) {
                    targets = producer_->capture_flush_targets();
                    active_seq = req;
                    flush_active = true;
                }
            }
            if (flush_active && producer_->drained_to(targets)) {
                publish_barrier(sink, active_seq);
                flush_active = false;
                idle = 0;
                continue;
            }

            std::size_t n = 0;
            while (n < record_batch_capacity && producer_->pop(rec)) { // bounded batch
                latch_event_status(sink.on_event(rec));
                ++n;
            }
            if (n != 0) {
                idle = 0;
                call_batch_end(sink); // batch boundary, before the next sweep
                // Re-check after the batch: the target may have been reached.
                if (flush_active && producer_->drained_to(targets)) {
                    publish_barrier(sink, active_seq);
                    flush_active = false;
                }
                continue;
            }
            // Ring momentarily empty and no barrier left to publish. Wait on the
            // request counter (not a blind sleep) so a flush request or stop
            // leaves the wait immediately; the timeout keeps the producer poll
            // cadence for records that arrive while idle.
            if (++idle <= spin_budget) {
                continue;
            }
            const std::uint64_t observed = flush_.requested.load(std::memory_order_acquire);
            std::unique_lock<std::mutex> idle_lock{idle_mutex_};
            idle_cv_.wait_for(idle_lock,
                              std::chrono::microseconds(
                                  WorkerTuning::backoff_us(idle - spin_budget, poll_max_us)),
                              [&] {
                                  return st.stop_requested() ||
                                         flush_.requested.load(std::memory_order_acquire) !=
                                             observed;
                              });
        }

        // Shutdown: drain what is still queued, flush once, publish,
        // then let the sink close (spec: "Destruction does not lose accepted
        // records" — the join happens before any logger member dies).
        while (producer_->pop(rec)) {
            latch_event_status(sink.on_event(rec));
        }
        call_batch_end(sink); // final batch boundary before the closing flush
        publish_sync(flush_.requested.load(std::memory_order_relaxed));
        sink.stop();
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
    [[nodiscard]] core::Status start(Producer& producer, const core::ThreadSpec& thread_spec,
                                     Args&&... sink_args) noexcept {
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
        const core::Status started = worker_.start(thread_spec, Body{this});
        if (!started) {
            sink_.reset(); // the worker never ran the start hook
            return started;
        }
        return {};
    }

    /// @brief Control-plane drain barrier; waits for sink-synchronized records.
    ///
    /// Serializes concurrent callers with `flush_mutex_`, increments the request
    /// sequence with release (publishing everything this thread enqueued before
    /// asking), notifies the idle worker, then waits on the drained counter until
    /// the worker publishes at least that sequence with release. The worker
    /// targets the per-shard accepted positions captured when it accepted the
    /// barrier, so a continuously producing shard cannot extend this call.
    /// Waits at most `flush_timeout` (10 s) before the escape hatch fires. Each
    /// caller reads the status of its own barrier: no other flush can consume
    /// the shared error cell while this call owns it.
    ///
    /// @return OK when every record accepted before the call is durable; the
    ///         first sink `on_event()` failure since the previous flush (or the
    ///         last flush error for a file-layer failure), reported once and
    ///         then cleared; `ErrorCode::NotInitialized` when the worker is not
    ///         running; `ErrorCode::SystemError` when the escape hatch fires.
    /// @warning This is a blocking control-plane call, explicitly outside the
    ///          never-block guarantee that binds producer logging.
    /// @note Spec `logging/multi-producer`, requirements "Flush barrier targets
    ///       the accepted sequence", "Concurrent flush callers own their
    ///       status", and "Flush wakes an idle worker"; failure surfacing is
    ///       `logging/file-logger`, requirement "Flush synchronizes the file".
    [[nodiscard]] core::Status flush() noexcept {
        if (!worker_.joinable()) {
            return std::unexpected(core::ErrorCode::NotInitialized); // not started yet
        }
        std::lock_guard<std::mutex> serial{flush_mutex_};
        const std::uint64_t seq = flush_.requested.fetch_add(1U, std::memory_order_release) + 1U;
        wake_idle();
        const auto deadline = std::chrono::steady_clock::now() + flush_timeout;
        std::unique_lock<std::mutex> wait_lock{flush_wait_mutex_};
        const bool drained = flush_cv_.wait_until(wait_lock, deadline, [this, seq] {
            return flush_.drained.load(std::memory_order_acquire) >= seq;
        });
        if (!drained) { // worker gone/stuck: escape hatch
            return std::unexpected(core::ErrorCode::SystemError);
        }
        const std::uint8_t err = flush_.sync_error.load(std::memory_order_acquire);
        if (err != 0U) {
            return std::unexpected(static_cast<core::ErrorCode>(err - 1U));
        }
        return {};
    }

    /// @brief Whether the consumer thread is currently running.
    ///
    /// The snapshot is derived from `core::WorkerThread::joinable()`, so it turns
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
    [[nodiscard]] bool writer_started() const noexcept { return worker_.ready(); }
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
    [[nodiscard]] const core::ThreadApplyReport& writer_thread_report() const noexcept {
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
