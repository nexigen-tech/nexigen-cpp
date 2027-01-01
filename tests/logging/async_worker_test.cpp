// Split from logging_test.cpp: nexigen::logging AsyncWorker drop visibility and shutdown.

#include "logging_test_support.hpp"

namespace {

struct MissingStopSink {
    [[nodiscard]] core::Status start() noexcept { return {}; }
    core::Status on_event(const LogRecord<128>&) noexcept { return {}; }
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

struct HandleOnlySink {
    core::Status handle(const LogRecord<128>&) noexcept { return {}; }
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

// @scenario logging/multi-producer#Sink is checked at compile time
static_assert(nexigen::core::concepts::LifecycleSink<LinesSink<LogRecord<128>>, LogRecord<128>>);
static_assert(detail::RecordSink<LinesSink<LogRecord<128>>, LogRecord<128>>);
static_assert(!nexigen::core::concepts::LifecycleSink<MissingStopSink, LogRecord<128>>);
static_assert(!nexigen::core::concepts::LifecycleSink<HandleOnlySink, LogRecord<128>>);
static_assert(!detail::RecordSink<MissingStopSink, LogRecord<128>>);
static_assert(!detail::RecordSink<HandleOnlySink, LogRecord<128>>);

// --- flush_summary race suite (change fix-p0-critical-defects): the owner
// thread floods its own shard (buffer-full drops pile up) while three
// application threads hammer flush() concurrently — every summary comes from
// the worker (consumer) thread, so the SPSC "only the owner pushes" invariant
// holds while owners keep emitting. TSan (task 4.2) is the verdict; these
// assertions only check the final, barrier-ordered visible state.
char g_flush_race_arena[16384]{};
char g_summary_claim_arena[262144]{};

/// @brief Sum every `buffer-full: N` value found in the sink stream.
///
/// @param text Captured sink text.
/// @return Sum of the parsed values; malformed tails are ignored.
std::uint64_t sum_buffer_full_reports(std::string_view text) noexcept {
    constexpr std::string_view needle = "buffer-full: ";
    std::uint64_t sum = 0;
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string_view::npos) {
        pos += needle.size();
        std::uint64_t value = 0;
        const auto parsed = std::from_chars(text.data() + pos, text.data() + text.size(), value);
        if (parsed.ec != std::errc{}) {
            continue;
        }
        sum += value;
        pos = static_cast<std::size_t>(parsed.ptr - text.data());
    }
    return sum;
}

void test_flush_summary_race() {
    using P = detail::Producer<4, 128, 4>;
    using RecordT = LogRecord<128>;
    P prod{};
    NX_CHECK(prod.initialize().has_value());

    detail::AsyncWorker<P, LinesSink<RecordT>> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, g_flush_race_arena,
                        sizeof g_flush_race_arena)
                 .has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    std::atomic<bool> stop_flag{false};
    std::jthread owner([&] {
        // Waves of 8 emits: the first 4 land in the empty ring, the rest hit
        // the full ring and are counted as buffer-full drops while flush
        // loops hammer the barrier.
        for (int wave = 0; !stop_flag.load(std::memory_order_relaxed); ++wave) {
            for (int i = 0; i < 8; ++i) {
                prod.emit(LogLevel::Info, "flood {} {}", wave, i);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    auto flusher = [&] {
        while (!stop_flag.load(std::memory_order_relaxed)) {
            static_cast<void>(worker.flush()); // barriers complete or escape-hatch
        }
    };
    std::jthread f1(flusher);
    std::jthread f2(flusher);
    std::jthread f3(flusher);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    stop_flag.store(true, std::memory_order_release);
    owner.join();
    f1.join();
    f2.join();
    f3.join();

    NX_CHECK(worker.flush().has_value()); // final barrier: drained + synced
    // The race kept buffer_full pending through whole waves, so the worker
    // synthesized summaries into the shared arena — and no thread ever
    // pushed them into a foreign ring (TSan-clean under task 4.2).
    const LinesSink<RecordT> probe(g_flush_race_arena, sizeof g_flush_race_arena);
    NX_CHECK(probe.count("Dropped") >= 1);
    NX_CHECK(probe.find("buffer-full: "));
    NX_CHECK(probe.find("flood")); // user records flowed from the flooded owner
    std::printf("flush_summary_race: concurrent flush vs flooding owner verified\n");
}

// --- shutdown drain race (analysis #6 test-gap "destruction-while-running"):
// the AsyncWorker is destroyed (jthread stop-request → join → final drain)
// while producer threads are STILL emitting through the pool. The producer
// workload is finite (bounded per-lane counts), so the shutdown drain stays
// finite even with emitters racing it, and the destruction order (worker
// scope exits BEFORE the producer pool's jthreads are joined) makes the
// stop-under-load real. Consumers reference only the alive producer object;
// the worker never outlives its own join — TSan is the true verdict, the
// assertions below check the conservation of accepted + dropped counts.

void test_shutdown_drain_race() {
    using P = detail::Producer<4, 128, 4>;
    using RecordT = LogRecord<128>;
    P prod{};
    NX_CHECK(prod.initialize().has_value());

    constexpr int producers = 3;
    constexpr int per_producer = 12'000;
    std::atomic<int> finished{0};
    std::size_t drained = 0;
    struct CountSink {
        std::atomic<std::uint64_t>* received{nullptr};
        [[nodiscard]] core::Status start() noexcept { return {}; }
        core::Status on_event(const RecordT&) noexcept {
            received->fetch_add(1, std::memory_order_relaxed);
            return {};
        }
        [[nodiscard]] core::Status flush() noexcept { return {}; }
        void stop() noexcept {}
    };
    std::atomic<std::uint64_t> sink_received{0};

    // Declared OUTSIDE the worker block on purpose: the producers outlive
    // the worker's scope exit, so the destructor's stop-request/join/
    // final-drain sequence happens while emitters still push.
    std::vector<std::jthread> pool;
    pool.reserve(producers);
    {
        detail::AsyncWorker<P, CountSink> worker{};
        NX_CHECK(worker.start(prod, nexigen::runtime::ThreadSpec{}, &sink_received).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());

        for (int p = 0; p < producers; ++p) {
            pool.emplace_back([&, p] {
                for (int i = 0; i < per_producer; ++i) {
                    prod.emit(LogLevel::Info, "shutdown-race {} {}", p, i);
                }
                finished.fetch_add(1, std::memory_order_relaxed);
            });
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        // Overlap window: let the producers saturate the small shards while
        // the main thread leaves the scope — the destructor races real
        // emission.
        while (finished.load(std::memory_order_relaxed) < 1) {
            std::this_thread::yield();
        }
    } // AsyncWorker destroyed HERE, producers still hammering
    pool.clear(); // join remaining producers (all finite)

    // All producers must have completed (the join inside the destructor is
    // not allowed to hang: their workload is finite by construction).
    NX_CHECK(finished.load() == producers);

    // After the worker is gone the main thread is the only consumer: the
    // queue tail (records emitted after the final drain observed empty)
    // drains synchronously and without loss beyond counted drops.
    RecordT rec{};
    while (prod.pop(rec)) {
        ++drained;
    }

    // Conservation of every emitted record: worker-delivered + main-tail
    // drained + counted buffer-full drops == total emitted. Nothing else
    // may appear beside those three outcomes.
    const std::uint64_t total = static_cast<std::uint64_t>(producers * per_producer);
    NX_CHECK(sink_received.load() + drained + prod.dropped().buffer_full == total);
    NX_CHECK(sink_received.load() >= 1);
    NX_CHECK(prod.dropped().rate_limited == 0); // throttle config untouched

    std::printf("shutdown_drain_race: destructor join+drain under load "
                "verified\n");
}

// --- drop_visibility suite (change ensure-drop-visibility, reworked by
// fix-p0-critical-defects): worker-synthesized flush-time summary, all four
// causes in summary, counters reset after a summary carries them.
void test_drop_visibility() {
    // Flush-time summary with buffer_full, CROSS-THREAD: the owner thread
    // filled its shard while the flushing thread is a different one. The
    // worker synthesizes the summary straight into the sink (no ring push);
    // exact counts; reported cells reset after the summary.
    {
        using P = detail::Producer<4, 128, 1>;
        static P prod{};
        NX_CHECK(prod.initialize().has_value());
        std::jthread t1([&] {
            // Fill the ring (4 slots), then 2 more are dropped.
            for (int i = 0; i < 6; ++i) {
                prod.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
            }
        });
        t1.join();
        // @scenario logging/logger-concept#Silent drop is still auditable
        NX_CHECK(prod.dropped().buffer_full == 2);

        char arena[4096]{};
        detail::AsyncWorker<P, LinesSink<LogRecord<128>>> worker{};
        NX_CHECK(
            worker.start(prod, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());
        NX_CHECK(worker.flush().has_value()); // synthesize + drain + sync
        NX_CHECK(prod.ring_empty());          // all accepted records handled

        const LinesSink<LogRecord<128>> probe(arena, sizeof arena);
        NX_CHECK(probe.count("v ") == 4); // 4 user records
        // @scenario logging/multi-producer#Flush-time summary content is unchanged
        NX_CHECK(probe.count("Dropped 2 record(s)") == 1); // exactly one summary
        NX_CHECK(probe.find("rate-limited: 0"));
        NX_CHECK(probe.find("buffer-full: 2"));
        NX_CHECK(probe.find("slot-exhausted: 0"));
        NX_CHECK(probe.find("throttled: 0"));
        // @scenario logging/logger-concept#A summary does not shrink the public totals
        NX_CHECK(prod.pending_dropped().buffer_full == 0); // reported cells reset
        NX_CHECK(prod.dropped().buffer_full == 2);         // cumulative total stays
        // A summary-less second flush does not re-report the same counts.
        // @scenario logging/multi-producer#Reported counters are not re-reported
        NX_CHECK(worker.flush().has_value());
        NX_CHECK(probe.count("Dropped 2 record(s)") == 1);
    }

    // Reported cells reset after synthesis; fresh drops accumulate into the
    // next summary (the previous report is not double-counted).
    {
        static detail::Producer<2, 128, 1> prod2{};
        NX_CHECK(prod2.initialize().has_value());
        prod2.emit(LogLevel::Info, "a");
        prod2.emit(LogLevel::Info, "b");
        NX_CHECK(prod2.dropped().buffer_full == 0);
        prod2.emit(LogLevel::Info, "c");
        prod2.emit(LogLevel::Info, "d");
        NX_CHECK(prod2.dropped().buffer_full == 2);

        char arena[4096]{};
        detail::AsyncWorker<detail::Producer<2, 128, 1>, LinesSink<LogRecord<128>>> worker{};
        NX_CHECK(
            worker.start(prod2, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());
        NX_CHECK(worker.flush().has_value());
        const LinesSink<LogRecord<128>> probe(arena, sizeof arena);
        NX_CHECK(probe.count("Dropped 2 record(s)") == 1);
        NX_CHECK(prod2.pending_dropped().buffer_full == 0);
        NX_CHECK(prod2.dropped().buffer_full == 2);

        // The worker keeps draining, so burst extra records through the
        // small ring (main thread racing the worker): TSan scheduling can
        // free slots mid-loop, so the staleness bound is a range, not an
        // exact 2 — whatever pending buffer-full count accumulated (0..~30)
        // must surface as exactly ONE additional summary at the barrier
        // below and reset.
        for (int i = 4; prod2.pending_dropped().buffer_full < 2 && i < 32; ++i) {
            prod2.emit(LogLevel::Info, "extra {}", i);
        }
        const std::uint64_t pending =
            prod2.pending_dropped().buffer_full; // old 2 drops were already reported
        NX_CHECK(worker.flush().has_value());
        if (pending != 0) {
            // One new summary carries exactly one cause group: "Dropped N
            // record(s)" prefixed line; no dual-counting ("Dropped 4") may
            // appear because the first summary's cells were reset.
            NX_CHECK(probe.count("Dropped") == 2);
            NX_CHECK(probe.count("Dropped 4") == 0);
        }
        NX_CHECK(prod2.pending_dropped().buffer_full == 0);
    }

    // Summary includes slot_exhausted: register beyond the pool, then flush.
    {
        static detail::Producer<4, 128, 2> prod3{};
        NX_CHECK(prod3.initialize().has_value());
        prod3.emit(LogLevel::Info, "slot0");
        std::jthread t2([&] { prod3.emit(LogLevel::Info, "slot1"); });
        t2.join();
        // Third thread: slot exhausted (global counter stays cumulative).
        std::jthread t3([&] { prod3.emit(LogLevel::Info, "overflow"); });
        t3.join();
        NX_CHECK(prod3.dropped().slot_exhausted == 1);

        char arena[4096]{};
        detail::AsyncWorker<detail::Producer<4, 128, 2>, LinesSink<LogRecord<128>>> worker{};
        NX_CHECK(
            worker.start(prod3, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());
        NX_CHECK(worker.flush().has_value());
        const LinesSink<LogRecord<128>> probe(arena, sizeof arena);
        // @scenario logging/multi-producer#Slot exhaustion is reported once
        NX_CHECK(probe.count("Dropped") == 1);
        NX_CHECK(probe.find("slot-exhausted: 1"));
        NX_CHECK(prod3.pending_dropped().slot_exhausted == 0);
        NX_CHECK(prod3.dropped().slot_exhausted == 1);
        // The cumulative slot-exhausted total must not be re-reported.
        NX_CHECK(worker.flush().has_value());
        NX_CHECK(probe.count("Dropped") == 1);
    }

    std::printf("drop_visibility: worker-synthesized summary, all causes, resets verified\n");
}

// Owner window summaries and worker flush summaries race for the same pending
// cells. Atomic claims must make every buffer-full drop appear exactly once.
void test_summary_claim_race() {
    using P = detail::Producer<4, 128, 1>;
    using RecordT = LogRecord<128>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    prod.configure_throttle(nexigen::test_support::throttle_config(true, 1000ULL, 1'000'000ULL));

    detail::AsyncWorker<P, LinesSink<RecordT>> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, g_summary_claim_arena,
                        sizeof g_summary_claim_arena)
                 .has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    std::atomic<bool> stop{false};
    std::jthread owner([&] {
        for (int iteration = 0; iteration < 20; ++iteration) {
            for (int i = 0; i < 16; ++i) {
                prod.emit(LogLevel::Info, "claim flood");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            prod.emit(LogLevel::Info, "claim tick"); // crosses the 1 ms window
        }
    });
    auto flusher = [&] {
        while (!stop.load(std::memory_order_relaxed)) {
            static_cast<void>(worker.flush());
        }
    };
    std::jthread f1(flusher);
    std::jthread f2(flusher);
    owner.join();
    stop.store(true, std::memory_order_release);
    f1.join();
    f2.join();

    NX_CHECK(worker.flush().has_value());
    worker.stop();
    const LinesSink<RecordT> probe(g_summary_claim_arena, sizeof g_summary_claim_arena);
    const std::uint64_t reported = sum_buffer_full_reports(
        std::string_view(g_summary_claim_arena, sizeof g_summary_claim_arena));
    // @scenario logging/multi-producer#Owner and worker summaries do not double-report
    NX_CHECK(probe.count("Dropped") >= 1U);
    // @scenario logging/multi-producer#Consumer is the only resetter of reported cells
    NX_CHECK(reported == prod.dropped().buffer_full);
    std::printf("summary_claim_race: %llu buffer-full drops reported exactly once\n",
                static_cast<unsigned long long>(reported));
}

// --- event_failure_reporting suite (change fix-ice-publish-observability):
// the worker must turn a sink's on_event() failure into a single flush() error
// without stopping the drain. The failing sink is in-process so the contract is
// pinned without a live transport failure.
/// @brief Sink whose `on_event()` and `flush()` can fail on demand.
///
/// Satisfies `detail::RecordSink<FailingSink, LogRecord<128>>`. Rejections and
/// successful deliveries are counted; `start()`/`stop()` always answer OK. The
/// flush failure uses a *different* code (`Conflict`) so a test can prove the
/// earlier event failure (`SystemError`) actually wins.
struct FailingSink {
    std::atomic<bool>* fail_events{nullptr};        ///< When true, reject events.
    std::atomic<bool>* fail_flush{nullptr};         ///< When true, fail flush with Conflict.
    std::atomic<std::uint64_t>* delivered{nullptr}; ///< Count of accepted events.
    std::atomic<std::uint64_t>* rejected{nullptr};  ///< Count of rejected events.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Accept or reject one record according to `fail_events`.
    /// @return OK on delivery, `SystemError` when the flag is set.
    core::Status on_event(const LogRecord<128>&) noexcept {
        if (fail_events->load(std::memory_order_relaxed)) {
            rejected->fetch_add(1U, std::memory_order_relaxed);
            return std::unexpected(core::ErrorCode::SystemError);
        }
        delivered->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Sink-side flush: `Conflict` when `fail_flush` is set, then OK.
    [[nodiscard]] core::Status flush() noexcept {
        if (fail_flush->load(std::memory_order_relaxed)) {
            return std::unexpected(core::ErrorCode::Conflict);
        }
        return {};
    }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
};

void test_event_failure_reporting() {
    using P = detail::Producer<64, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());

    std::atomic<bool> fail_events{false};
    std::atomic<bool> fail_flush{false};
    std::atomic<std::uint64_t> delivered{0};
    std::atomic<std::uint64_t> rejected{0};

    detail::AsyncWorker<P, FailingSink> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, &fail_events, &fail_flush, &delivered,
                        &rejected)
                 .has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    NX_CHECK(worker.flush().has_value()); // clean baseline before the failure

    // First on_event failure is surfaced exactly once, and a later successful
    // event before the barrier must not mask it.
    fail_events.store(true, std::memory_order_relaxed);
    prod.emit(LogLevel::Info, "first failure");
    for (int i = 0; i < 5000 && rejected.load(std::memory_order_relaxed) == 0U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(rejected.load(std::memory_order_relaxed) >= 1U);
    fail_events.store(false, std::memory_order_relaxed);
    prod.emit(LogLevel::Info, "success after failure");
    const core::Status first = worker.flush();
    // @scenario logging/multi-producer#Sink event failure is surfaced by the next flush
    // @scenario logging/com-logger#Publish failure is reported by the next flush
    NX_CHECK(!first.has_value());
    NX_CHECK(first.error() == core::ErrorCode::SystemError);
    // @scenario logging/multi-producer#Failure report is cleared and draining continues
    NX_CHECK(worker.flush().has_value()); // the report was cleared

    // Records after the failed event still reach the sink.
    const std::uint64_t before = delivered.load(std::memory_order_relaxed);
    prod.emit(LogLevel::Info, "after failure a");
    prod.emit(LogLevel::Info, "after failure b");
    NX_CHECK(worker.flush().has_value());
    NX_CHECK(delivered.load(std::memory_order_relaxed) == before + 2U);

    // A fresh failure after the clear is reported again.
    fail_events.store(true, std::memory_order_relaxed);
    prod.emit(LogLevel::Info, "second failure");
    const core::Status second = worker.flush();
    NX_CHECK(!second.has_value());
    NX_CHECK(second.error() == core::ErrorCode::SystemError);
    fail_events.store(false, std::memory_order_relaxed);
    NX_CHECK(worker.flush().has_value());

    // An earlier event failure wins over a later sink flush failure: the sink
    // reports Conflict from flush(), the worker must still surface SystemError.
    fail_events.store(true, std::memory_order_relaxed);
    fail_flush.store(true, std::memory_order_relaxed);
    prod.emit(LogLevel::Info, "event and flush failure");
    const core::Status combined = worker.flush();
    NX_CHECK(!combined.has_value());
    NX_CHECK(combined.error() == core::ErrorCode::SystemError);
    fail_events.store(false, std::memory_order_relaxed);
    fail_flush.store(false, std::memory_order_relaxed);
    NX_CHECK(worker.flush().has_value());

    // Sanity: a flush-only failure is surfaced with its own code, so the
    // precedence assertion above is not vacuous.
    fail_flush.store(true, std::memory_order_relaxed);
    const core::Status flush_only = worker.flush();
    // @scenario logging/multi-producer#Flush uses the shared name
    NX_CHECK(!flush_only.has_value());
    NX_CHECK(flush_only.error() == core::ErrorCode::Conflict);
    fail_flush.store(false, std::memory_order_relaxed);
    NX_CHECK(worker.flush().has_value());

    worker.stop();
    std::printf("event_failure_reporting: failure surfaced once, cleared, "
                "later success and flush failure do not mask it\n");
}

// --- batch_boundary suite (change add-logging-throughput-and-batching):
// the worker signals an optional on_batch_end() hook after every non-empty
// batch and after the shutdown drain. Sinks without the hook stay
// source-compatible.
/// @brief Sink that counts events and every `on_batch_end()` boundary.
///
/// Records the event count observed at each hook so a test can prove the hook
/// follows a non-empty batch. Satisfies `detail::RecordSink` over
/// `LogRecord<128>`; the hook is optional in the contract.
struct BatchCountingSink {
    std::atomic<std::uint64_t>* events{nullptr};         ///< Delivered events.
    std::atomic<std::uint64_t>* hooks{nullptr};          ///< Batch-boundary calls.
    std::atomic<std::uint64_t>* events_at_hook{nullptr}; ///< Event count at the last hook.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Count one delivered record.
    core::Status on_event(const LogRecord<128>&) noexcept {
        events->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Sink-side flush: always OK.
    [[nodiscard]] core::Status flush() noexcept { return {}; }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
    /// @brief Batch boundary: snapshot the event count, then count the hook.
    void on_batch_end() noexcept {
        events_at_hook->store(events->load(std::memory_order_relaxed), std::memory_order_relaxed);
        hooks->fetch_add(1U, std::memory_order_relaxed);
    }
};

/// @brief Sink without `on_batch_end()`: the worker must still compile and run.
struct NoHookSink {
    std::atomic<std::uint64_t>* events{nullptr}; ///< Delivered events.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Count one delivered record.
    core::Status on_event(const LogRecord<128>&) noexcept {
        events->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Sink-side flush: always OK.
    [[nodiscard]] core::Status flush() noexcept { return {}; }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
};

template <class S>
concept HasBatchEndHook = requires(S& sink) { sink.on_batch_end(); };
static_assert(HasBatchEndHook<BatchCountingSink>,
              "BatchCountingSink must expose the optional hook");
static_assert(!HasBatchEndHook<NoHookSink>, "NoHookSink must not expose the optional hook");

/// @brief Sink whose batch hook is not `noexcept`: the worker must treat it as absent.
///
/// The hook expression is valid, but the worker's probe also requires
/// `noexcept`; a throwing hook is never called from the `noexcept` worker.
struct ThrowingBatchSink {
    std::atomic<std::uint64_t>* events{nullptr}; ///< Delivered events.
    std::atomic<std::uint64_t>* hooks{nullptr};  ///< Must stay zero.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Count one delivered record.
    core::Status on_event(const LogRecord<128>&) noexcept {
        events->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Sink-side flush: always OK.
    [[nodiscard]] core::Status flush() noexcept { return {}; }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
    /// @brief Non-noexcept batch hook: valid shape, rejected by the worker probe.
    void on_batch_end() { hooks->fetch_add(1U, std::memory_order_relaxed); }
};

static_assert(HasBatchEndHook<ThrowingBatchSink>, "the hook expression itself is valid");
static_assert(
    !requires(ThrowingBatchSink& sink) {
        { sink.on_batch_end() } noexcept;
    }, "the throwing hook must not satisfy the worker's noexcept probe");

void test_batch_boundary() {
    // A distinct shard capacity keeps this suite's thread-local pool cache
    // separate from other Producer<64, ...> fixtures in the binary.
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    std::atomic<std::uint64_t> events{0};
    std::atomic<std::uint64_t> hooks{0};
    std::atomic<std::uint64_t> events_at_hook{0};

    detail::AsyncWorker<P, BatchCountingSink> worker{};
    NX_CHECK(worker.start(prod, nexigen::runtime::ThreadSpec{}, &events, &hooks, &events_at_hook)
                 .has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    prod.emit(LogLevel::Info, "batch boundary");
    for (int i = 0; i < 5000 && hooks.load(std::memory_order_relaxed) == 0U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(events.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(hooks.load(std::memory_order_relaxed) >= 1U);
    // @scenario logging/multi-producer#Batch-aware sink receives the batch boundary
    NX_CHECK(hooks.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(events_at_hook.load(std::memory_order_relaxed) == 1U); // non-empty batch

    NX_CHECK(worker.flush().has_value());
    const std::uint64_t hooks_before_stop = hooks.load(std::memory_order_relaxed);
    worker.stop();
    // One more boundary for the final shutdown drain, and it covers every
    // event the worker delivered.
    NX_CHECK(hooks.load(std::memory_order_relaxed) == hooks_before_stop + 1U);
    NX_CHECK(events_at_hook.load(std::memory_order_relaxed) ==
             events.load(std::memory_order_relaxed));

    // A sink without the hook compiles against the same worker and still
    // receives records; the `if constexpr` probe emits no call.
    static P plain_prod{};
    NX_CHECK(plain_prod.initialize().has_value());
    std::atomic<std::uint64_t> plain_events{0};
    detail::AsyncWorker<P, NoHookSink> plain{};
    NX_CHECK(plain.start(plain_prod, nexigen::runtime::ThreadSpec{}, &plain_events).has_value());
    for (int i = 0; i < 5000 && !plain.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(plain.writer_started());
    plain_prod.emit(LogLevel::Info, "no hook");
    NX_CHECK(plain.flush().has_value());
    NX_CHECK(plain_events.load(std::memory_order_relaxed) == 1U);
    // A sink without the optional snapshot reports zero skipped records.
    NX_CHECK(plain.skipped_records() == 0U);
    NX_CHECK(worker.skipped_records() == 0U); // BatchCountingSink tracks no skips
    plain.stop();

    // A non-noexcept hook is treated as absent: the records still arrive, but
    // the worker never invokes the throwing boundary.
    static P throwing_prod{};
    NX_CHECK(throwing_prod.initialize().has_value());
    std::atomic<std::uint64_t> throwing_events{0};
    std::atomic<std::uint64_t> throwing_hooks{0};
    detail::AsyncWorker<P, ThrowingBatchSink> throwing{};
    NX_CHECK(
        throwing
            .start(throwing_prod, nexigen::runtime::ThreadSpec{}, &throwing_events, &throwing_hooks)
            .has_value());
    for (int i = 0; i < 5000 && !throwing.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(throwing.writer_started());
    throwing_prod.emit(LogLevel::Info, "throwing hook");
    NX_CHECK(throwing.flush().has_value());
    NX_CHECK(throwing_events.load(std::memory_order_relaxed) == 1U);
    throwing.stop();
    NX_CHECK(throwing_hooks.load(std::memory_order_relaxed) == 0U);

    std::printf("batch_boundary: one hook per non-empty batch + shutdown boundary; "
                "no-hook sink compiles and runs\n");
}

// --- flush control plane (change fix-flush-control-plane, tasks 2.1-2.3): the
// barrier targets accepted positions rather than an empty ring, concurrent
// callers own their status, and an idle worker is woken by flush/stop instead
// of waiting out the poll ceiling.

/// @brief Sink that fails exactly one `flush()` call, then succeeds.
///
/// Armed with a one-shot flag: the first `flush()` consumes the flag and fails
/// with `Conflict`, later calls are OK. Used to prove that two serialized
/// callers each get their own barrier status (exactly one error, one OK).
struct OneShotFlushFailSink {
    std::atomic<bool>* fail_once{nullptr};        ///< Armed one-shot failure.
    std::atomic<std::uint64_t>* flushes{nullptr}; ///< Total sink flush calls.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Accept every record.
    core::Status on_event(const LogRecord<128>&) noexcept { return {}; }
    /// @brief Fail the first armed call, then answer OK.
    [[nodiscard]] core::Status flush() noexcept {
        flushes->fetch_add(1U, std::memory_order_relaxed);
        if (fail_once->exchange(false, std::memory_order_acq_rel)) {
            return std::unexpected(core::ErrorCode::Conflict);
        }
        return {};
    }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
};

void test_concurrent_flush_status() {
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());

    std::atomic<bool> fail_once{true};
    std::atomic<std::uint64_t> flushes{0};
    detail::AsyncWorker<P, OneShotFlushFailSink> worker{};
    NX_CHECK(worker.start(prod, nexigen::runtime::ThreadSpec{}, &fail_once, &flushes).has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    std::atomic<int> errors{0};
    std::atomic<int> ok{0};
    std::atomic<bool> go{false};
    const auto call = [&] {
        while (!go.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        const core::Status status = worker.flush();
        if (status.has_value()) {
            ok.fetch_add(1, std::memory_order_relaxed);
        } else {
            errors.fetch_add(1, std::memory_order_relaxed);
        }
    };
    std::jthread first(call);
    std::jthread second(call);
    go.store(true, std::memory_order_release);
    first.join();
    second.join();

    // Serialized callers: the armed failure reaches exactly one of them, and
    // each barrier consumed exactly one sink flush.
    // @scenario logging/multi-producer#One failure reaches one caller
    NX_CHECK(errors.load() == 1);
    NX_CHECK(ok.load() == 1);
    NX_CHECK(flushes.load() == 2U);

    // A later clean barrier is OK (the failure was not latched globally).
    // @scenario logging/multi-producer#A later clean barrier is OK
    NX_CHECK(worker.flush().has_value());
    NX_CHECK(flushes.load() == 3U);
    worker.stop();
    std::printf("concurrent_flush_status: one failure, one OK, per-caller status\n");
}

/// @brief Sink that counts events and blocks its first `flush()` call.
///
/// The first flush snapshots the delivered-event count, announces that it
/// entered (`flush_entered`), and spins until `gate` opens. This lets a test
/// enqueue a record after the barrier target was captured but before the
/// barrier publishes, proving the late record is not part of this barrier.
struct GatedFlushSink {
    std::atomic<std::uint64_t>* events{nullptr};          ///< Delivered records.
    std::atomic<std::uint64_t>* events_at_flush{nullptr}; ///< Events at first flush.
    std::atomic<bool>* flush_entered{nullptr};            ///< First flush entered.
    std::atomic<bool>* gate{nullptr};                     ///< Releases the first flush.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Count one delivered record.
    core::Status on_event(const LogRecord<128>&) noexcept {
        events->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Snapshot events, and block the first call until the gate opens.
    [[nodiscard]] core::Status flush() noexcept {
        events_at_flush->store(events->load(std::memory_order_relaxed), std::memory_order_relaxed);
        bool expected = false;
        if (flush_entered->compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            while (!gate->load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        }
        return {};
    }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
};

void test_barrier_ignores_late_records() {
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());

    std::atomic<std::uint64_t> events{0};
    std::atomic<std::uint64_t> events_at_flush{0};
    std::atomic<bool> flush_entered{false};
    std::atomic<bool> gate{false};

    detail::AsyncWorker<P, GatedFlushSink> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, &events, &events_at_flush,
                        &flush_entered, &gate)
                 .has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    // The early record is accepted before the barrier request, so the target
    // covers it.
    prod.emit(LogLevel::Info, "early");
    std::atomic<int> flush_ok{0};
    std::jthread flusher(
        [&] { flush_ok.store(worker.flush().has_value() ? 1 : 0, std::memory_order_relaxed); });
    for (int i = 0; i < 5000 && !flush_entered.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(flush_entered.load(std::memory_order_acquire));

    // Enqueued after the target snapshot: this barrier must not wait for it.
    prod.emit(LogLevel::Info, "late");
    gate.store(true, std::memory_order_release);
    flusher.join();
    NX_CHECK(flush_ok.load() == 1);
    // @scenario logging/multi-producer#Records after the barrier do not extend it
    NX_CHECK(events_at_flush.load() == 1U); // only the early record at publish time

    // The late record is drained by the next barrier.
    NX_CHECK(worker.flush().has_value());
    NX_CHECK(events.load() == 2U);
    worker.stop();
    std::printf("barrier_ignores_late_records: target frozen before the late record\n");
}

/// @brief Sink that only counts delivered events.
struct EventCountSink {
    std::atomic<std::uint64_t>* events{nullptr}; ///< Delivered records.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Count one delivered record.
    core::Status on_event(const LogRecord<128>&) noexcept {
        events->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Sink-side flush: always OK.
    [[nodiscard]] core::Status flush() noexcept { return {}; }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
};

void test_sustained_producer_barrier() {
    using P = detail::Producer<64, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    std::atomic<std::uint64_t> events{0};

    detail::AsyncWorker<P, EventCountSink> worker{};
    NX_CHECK(worker.start(prod, nexigen::runtime::ThreadSpec{}, &events).has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    // A producer keeps the ring non-empty for the whole test. A barrier that
    // waited for an empty ring would starve into the 10 s escape hatch.
    std::atomic<bool> stop_producer{false};
    std::jthread producer([&] {
        std::uint64_t value = 0;
        while (!stop_producer.load(std::memory_order_relaxed)) {
            prod.emit(LogLevel::Info, "flood {}", value++);
        }
    });
    bool all_fast = true;
    for (int round = 0; round < 5; ++round) {
        const auto started = std::chrono::steady_clock::now();
        const core::Status status = worker.flush();
        const auto elapsed = std::chrono::steady_clock::now() - started;
        if (!status.has_value() || elapsed >= std::chrono::seconds(2)) {
            all_fast = false;
        }
    }
    stop_producer.store(true, std::memory_order_release);
    producer.join();
    // @scenario logging/multi-producer#Sustained production does not starve the barrier
    NX_CHECK(all_fast);
    NX_CHECK(worker.flush().has_value()); // final barrier drains the tail
    worker.stop();
    std::printf("sustained_producer_barrier: 5 barriers completed under flood\n");
}

void test_idle_flush_and_stop_wake() {
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    std::atomic<std::uint64_t> events{0};

    detail::AsyncWorker<P, EventCountSink> worker{};
    // Max poll ceiling with no spin budget: once idle the worker sits in a
    // 100 ms wait unless the request/stop notification wakes it.
    nexigen::runtime::WorkerTuning tuning{};
    tuning.poll_interval_us = nexigen::runtime::WorkerTuning::max_poll_interval_us;
    tuning.spin_budget = 0U;
    worker.set_tuning(tuning);
    NX_CHECK(worker.start(prod, nexigen::runtime::ThreadSpec{}, &events).has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    // Settle into the long idle wait, then flush: the wake must complete the
    // barrier promptly. Use a generous bound so load-induced scheduling delay
    // does not turn a healthy wake into a false failure.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const auto flush_started = std::chrono::steady_clock::now();
    // @scenario logging/multi-producer#Idle flush does not wait for the poll ceiling
    NX_CHECK(worker.flush().has_value());
    const auto flush_elapsed = std::chrono::steady_clock::now() - flush_started;
    NX_CHECK(flush_elapsed < std::chrono::seconds(1));

    // Same for stop: request_stop + wake must end the idle wait promptly.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const auto stop_started = std::chrono::steady_clock::now();
    worker.stop();
    const auto stop_elapsed = std::chrono::steady_clock::now() - stop_started;
    // @scenario logging/multi-producer#Stop wakes an idle worker
    NX_CHECK(stop_elapsed < std::chrono::seconds(1));
    std::printf("idle_flush_and_stop_wake: flush=%lld us stop=%lld us (ceiling 100 ms)\n",
                static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::microseconds>(flush_elapsed).count()),
                static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::microseconds>(stop_elapsed).count()));
}

// --- bounded flush diagnostics (change harden-flush-diagnostics): one deadline
// bounds both the serialization lock and the barrier wait, the last failure is
// readable, and a later request supersedes an abandoned target.

/// @brief Wait until the worker published its drain loop.
template <class Worker> void wait_worker_started(Worker& worker) {
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());
}

void test_flush_timeout_then_success() {
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());

    std::atomic<std::uint64_t> events{0};
    std::atomic<std::uint64_t> events_at_flush{0};
    std::atomic<bool> flush_entered{false};
    std::atomic<bool> gate{false};

    detail::AsyncWorker<P, GatedFlushSink> worker{};
    worker.set_flush_timeout(std::chrono::milliseconds(100));
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, &events, &events_at_flush,
                        &flush_entered, &gate)
                 .has_value());
    wait_worker_started(worker);

    // Nothing attempted yet: no diagnostic to report.
    NX_CHECK(worker.flush_diagnostic().empty());

    // The sink blocks the first flush; the injected deadline fires.
    const auto started = std::chrono::steady_clock::now();
    const core::Status timed_out = worker.flush();
    const auto elapsed = std::chrono::steady_clock::now() - started;
    // @scenario logging/multi-producer#Timeout is reported and then cleared
    NX_CHECK(!timed_out.has_value());
    NX_CHECK(timed_out.error() == core::ErrorCode::SystemError);
    NX_CHECK(elapsed >= std::chrono::milliseconds(50)); // used the injected deadline
    NX_CHECK(elapsed < std::chrono::seconds(2));        // and nothing longer
    // @scenario logging/logger-concept#Timeout is readable
    NX_CHECK(worker.flush_diagnostic() == "flush timed out");

    // Release the sink: the barrier publishes and the next request is accepted
    // and completes, clearing the diagnostic.
    gate.store(true, std::memory_order_release);
    NX_CHECK(worker.flush().has_value());
    // @scenario logging/logger-concept#Successful flush clears the diagnostic
    NX_CHECK(worker.flush_diagnostic().empty());
    worker.stop();
    std::printf("flush_timeout_then_success: %lld us deadline, cleared by the next flush\n",
                static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()));
}

void test_flush_busy_caller_bounded() {
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());

    std::atomic<std::uint64_t> events{0};
    std::atomic<std::uint64_t> events_at_flush{0};
    std::atomic<bool> flush_entered{false};
    std::atomic<bool> gate{false};

    detail::AsyncWorker<P, GatedFlushSink> worker{};
    // The first caller budgets a long wait; it reads this before entering the
    // sink, so the shorter deadline below only affects later callers.
    worker.set_flush_timeout(std::chrono::seconds(1));
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, &events, &events_at_flush,
                        &flush_entered, &gate)
                 .has_value());
    wait_worker_started(worker);

    // First caller owns the serialization lock and waits inside the blocked sink.
    std::atomic<int> first_result{0}; // 0 pending, 1 OK, 2 SystemError
    std::jthread first([&] {
        const core::Status status = worker.flush();
        first_result.store(status.has_value() ? 1 : 2, std::memory_order_release);
    });
    for (int i = 0; i < 5000 && !flush_entered.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(flush_entered.load(std::memory_order_acquire));

    // The first caller already computed its deadline, so shortening the member
    // here (ordered after that read by the flush_entered handshake) gives the
    // second caller a budget far shorter than the owner's remaining wait.
    worker.set_flush_timeout(std::chrono::milliseconds(50));
    const auto started = std::chrono::steady_clock::now();
    const core::Status second = worker.flush();
    const auto elapsed = std::chrono::steady_clock::now() - started;
    // @scenario logging/multi-producer#A busy caller is bounded by its deadline
    NX_CHECK(!second.has_value());
    NX_CHECK(second.error() == core::ErrorCode::SystemError);
    NX_CHECK(elapsed < std::chrono::milliseconds(500)); // its own deadline only
    NX_CHECK(!gate.load(std::memory_order_acquire));    // the first sink is still blocked
    NX_CHECK(worker.flush_diagnostic() == "another flush is in progress");

    // Release the sink: the owner's barrier completes normally.
    gate.store(true, std::memory_order_release);
    first.join();
    NX_CHECK(first_result.load(std::memory_order_acquire) == 1);
    NX_CHECK(worker.flush().has_value());
    NX_CHECK(worker.flush_diagnostic().empty());
    worker.stop();
    std::printf("flush_busy_caller_bounded: second caller %lld us, busy diagnostic\n",
                static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()));
}

// --- supersede an abandoned target (spec logging/multi-producer, scenario "A
// newer barrier supersedes an abandoned target"): with the worker parked at a
// batch boundary and the old barrier target still undrained, a newer request
// must recapture the target and publish only its own barrier. The sink flush
// count is the observable: the abandoned barrier never reaches `sink.flush()`.

/// @brief Sink that parks the worker at every batch boundary while `hold` is set.
///
/// `hold` freezes the drain after one batch; `releases` hands out one token per
/// parked boundary so the test can resume the worker step by step. `flushes`
/// counts the published barriers (every `publish_sync` calls `flush()`), which
/// proves how many barrier sequences were satisfied.
struct BatchGatedSink {
    std::atomic<std::uint64_t>* flushes{nullptr}; ///< Published barrier count.
    std::atomic<bool>* hold{nullptr};             ///< Park every boundary while true.
    std::atomic<int>* entered{nullptr};           ///< Parked boundaries so far.
    std::atomic<int>* releases{nullptr};          ///< Tokens that unpark one boundary.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Accept every record.
    core::Status on_event(const LogRecord<128>&) noexcept { return {}; }
    /// @brief Count one published barrier.
    [[nodiscard]] core::Status flush() noexcept {
        flushes->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
    /// @brief Park the boundary until the test hands over a release token.
    void on_batch_end() noexcept {
        if (!hold->load(std::memory_order_acquire)) {
            return;
        }
        entered->fetch_add(1, std::memory_order_release);
        while (releases->load(std::memory_order_acquire) == 0) {
            std::this_thread::yield();
        }
        releases->fetch_sub(1, std::memory_order_acq_rel);
    }
};

void test_newer_barrier_supersedes_abandoned_target() {
    using P = detail::Producer<512, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());

    std::atomic<std::uint64_t> flushes{0};
    std::atomic<bool> hold{true};
    std::atomic<int> entered{0};
    std::atomic<int> releases{0};

    detail::AsyncWorker<P, BatchGatedSink> worker{};
    worker.set_flush_timeout(std::chrono::milliseconds(50));
    NX_CHECK(
        worker.start(prod, nexigen::runtime::ThreadSpec{}, &flushes, &hold, &entered, &releases)
            .has_value());
    wait_worker_started(worker);

    const auto wait_entered = [&](int count) {
        for (int i = 0; i < 5000 && entered.load(std::memory_order_acquire) < count; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return entered.load(std::memory_order_acquire) >= count;
    };

    // Phase 1: the worker drains the seed records and parks at the first batch
    // boundary, before any barrier exists.
    for (int i = 0; i < 32; ++i) {
        prod.emit(LogLevel::Info, "seed {}", i);
    }
    NX_CHECK(wait_entered(1));

    // The first caller requests a barrier while the worker is parked, so the
    // request is recorded; the caller's 50 ms deadline expires before release.
    std::atomic<int> first_result{0}; // 0 pending, 1 OK, 2 SystemError
    std::jthread first([&] {
        const core::Status status = worker.flush();
        first_result.store(status.has_value() ? 1 : 2, std::memory_order_release);
    });
    first.join();
    NX_CHECK(first_result.load(std::memory_order_acquire) == 2);
    NX_CHECK(worker.flush_diagnostic() == "flush timed out");

    // Grow the target, then release phase 1: the worker accepts the abandoned
    // barrier (target = all 332 accepted records) and parks again after one
    // batch, with the target still undrained.
    for (int i = 0; i < 300; ++i) {
        prod.emit(LogLevel::Info, "tail {}", i);
    }
    releases.store(1, std::memory_order_release);
    NX_CHECK(wait_entered(2));

    // A newer request arrives while the old barrier is active and undrained.
    // Wait until the request sequence is actually recorded before the worker is
    // released, so scheduling delay cannot let the abandoned barrier publish.
    worker.set_flush_timeout(std::chrono::seconds(1));
    std::atomic<int> second_result{0}; // 0 pending, 1 OK, 2 SystemError
    const std::uint64_t requests_before = worker.flush_request_count_for_test();
    std::jthread second([&] {
        const core::Status status = worker.flush();
        second_result.store(status.has_value() ? 1 : 2, std::memory_order_release);
    });
    for (int i = 0; i < 5000 && worker.flush_request_count_for_test() <= requests_before; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.flush_request_count_for_test() > requests_before);
    hold.store(false, std::memory_order_release);
    releases.store(1, std::memory_order_release);
    second.join();

    // @scenario logging/multi-producer#A newer barrier supersedes an abandoned target
    NX_CHECK(second_result.load(std::memory_order_acquire) == 1);
    NX_CHECK(worker.flush_diagnostic().empty());
    // The abandoned barrier never reached the sink: only the newer sequence was
    // published, so exactly one synchronization happened for this work.
    NX_CHECK(flushes.load(std::memory_order_acquire) == 1U);
    NX_CHECK(prod.ring_empty());
    worker.stop();
    std::printf("newer_barrier_supersedes: one sink flush for the recaptured target\n");
}

void test_sink_failure_diagnostic() {
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());

    std::atomic<bool> fail_events{false};
    std::atomic<bool> fail_flush{false};
    std::atomic<std::uint64_t> delivered{0};
    std::atomic<std::uint64_t> rejected{0};

    detail::AsyncWorker<P, FailingSink> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, &fail_events, &fail_flush, &delivered,
                        &rejected)
                 .has_value());
    wait_worker_started(worker);

    NX_CHECK(worker.flush().has_value());
    NX_CHECK(worker.flush_diagnostic().empty());

    // A sink flush failure names its ErrorCode, and the following clean flush
    // clears the diagnostic.
    fail_flush.store(true, std::memory_order_relaxed);
    const core::Status failed = worker.flush();
    // @scenario logging/multi-producer#Sink failure is named
    NX_CHECK(!failed.has_value());
    NX_CHECK(failed.error() == core::ErrorCode::Conflict);
    // @scenario logging/logger-concept#Sink failure names its code
    NX_CHECK(worker.flush_diagnostic() == core::to_string(core::ErrorCode::Conflict));
    NX_CHECK(worker.flush_diagnostic().find("Conflict") != std::string_view::npos);
    fail_flush.store(false, std::memory_order_relaxed);
    NX_CHECK(worker.flush().has_value());
    NX_CHECK(worker.flush_diagnostic().empty());

    // A never-started worker names the not-initialized outcome.
    detail::AsyncWorker<P, EventCountSink> idle{};
    NX_CHECK(idle.flush_diagnostic().empty());
    const core::Status not_started = idle.flush();
    NX_CHECK(!not_started.has_value());
    NX_CHECK(not_started.error() == core::ErrorCode::NotInitialized);
    NX_CHECK(idle.flush_diagnostic() == "not initialized");

    worker.stop();
    std::printf(
        "sink_failure_diagnostic: sink code named and cleared; idle names not-initialized\n");
}

/// @brief Sink whose first event stalls like a blocked disk write.
struct StalledWriteSink {
    std::atomic<bool>* entered{nullptr};            ///< Set once the first event stalls.
    std::atomic<bool>* release{nullptr};            ///< Releases the stalled worker.
    std::atomic<std::uint64_t>* delivered{nullptr}; ///< Delivered event count.

    /// @brief Lifecycle start: nothing to set up.
    [[nodiscard]] core::Status start() noexcept { return {}; }
    /// @brief Stall the first event until the test releases the gate.
    core::Status on_event(const LogRecord<128>&) noexcept {
        bool expected = false;
        if (entered->compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            while (!release->load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        }
        delivered->fetch_add(1U, std::memory_order_relaxed);
        return {};
    }
    /// @brief Sink-side flush: always OK.
    [[nodiscard]] core::Status flush() noexcept { return {}; }
    /// @brief Lifecycle stop: nothing to tear down.
    void stop() noexcept {}
};

/// The producer never waits for a stalled sink: calls stay bounded and excess
/// records are counted as drops instead of blocking.
void test_producer_not_blocked_by_stalled_sink() {
    using P = detail::Producer<8, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);

    std::atomic<bool> entered{false};
    std::atomic<bool> release{false};
    std::atomic<std::uint64_t> delivered{0};
    detail::AsyncWorker<P, StalledWriteSink> worker{};
    NX_CHECK(worker.start(prod, nexigen::runtime::ThreadSpec{}, &entered, &release, &delivered)
                 .has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    prod.emit(LogLevel::Info, "stalled first");
    for (int i = 0; i < 5000 && !entered.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(entered.load(std::memory_order_acquire));

    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    const auto started = std::chrono::steady_clock::now();
    for (int i = 0; i < 64; ++i) {
        prod.emit(LogLevel::Info, "during stall {}", i);
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    // @scenario logging/file-logger#Producer is never exposed to disk behavior
    // @scenario logging/log-record#Stalled consumer does not propagate
    NX_CHECK(elapsed < std::chrono::seconds(1));
    NX_CHECK(prod.dropped().buffer_full > 0U);
    NX_CHECK(prod.dropped().rate_limited == 0U);
    NX_CHECK(delivered.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);

    release.store(true, std::memory_order_release);
    NX_CHECK(worker.flush().has_value());
    NX_CHECK(delivered.load(std::memory_order_relaxed) >= 2U);
    worker.stop();
}

void test_empty_barrier_completes_immediately() {
    using P = detail::Producer<32, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);

    std::atomic<std::uint64_t> events{0};
    std::atomic<std::uint64_t> events_at_flush{0};
    std::atomic<bool> flush_entered{false};
    std::atomic<bool> gate{false};

    detail::AsyncWorker<P, GatedFlushSink> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, &events, &events_at_flush,
                        &flush_entered, &gate)
                 .has_value());
    NX_CHECK(wait_until_test([&] { return worker.writer_started(); }));

    std::atomic<int> flush_ok{0};
    std::jthread flusher(
        [&] { flush_ok.store(worker.flush().has_value() ? 1 : 0, std::memory_order_relaxed); });
    NX_CHECK(wait_until_test([&] { return flush_entered.load(std::memory_order_acquire); }));

    prod.emit(LogLevel::Info, "late after empty barrier");
    gate.store(true, std::memory_order_release);
    flusher.join();

    // @scenario logging/multi-producer#An empty barrier completes immediately
    NX_CHECK(flush_ok.load(std::memory_order_acquire) == 1);
    NX_CHECK(events_at_flush.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(worker.flush().has_value());
    NX_CHECK(events.load(std::memory_order_relaxed) == 1U);
    worker.stop();
}

/// @brief Sink that stalls on the first event and records drop summaries.
struct SummaryGateSink {
    std::atomic<std::uint64_t>* events{nullptr};
    std::atomic<std::uint64_t>* summaries{nullptr};
    std::atomic<std::uint64_t>* flushes{nullptr};
    std::atomic<bool>* entered{nullptr};
    std::atomic<bool>* release{nullptr};
    char* summary_text{nullptr};
    std::size_t summary_capture{0};

    [[nodiscard]] core::Status start() noexcept { return {}; }
    core::Status on_event(const LogRecord<128>& rec) noexcept {
        if (entered != nullptr && !entered->exchange(true, std::memory_order_acq_rel)) {
            while (!release->load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        }
        events->fetch_add(1U, std::memory_order_relaxed);
        char msg[256];
        const std::size_t n = rec.render_into(msg, sizeof msg);
        if (std::string_view(msg, n).find("Dropped") != std::string_view::npos) {
            summaries->fetch_add(1U, std::memory_order_relaxed);
            if (summary_text != nullptr && summary_capture > 0U) {
                const std::size_t take = n < summary_capture - 1U ? n : summary_capture - 1U;
                std::memcpy(summary_text, msg, take);
                summary_text[take] = '\0';
            }
        }
        return {};
    }
    [[nodiscard]] core::Status flush() noexcept {
        if (flushes != nullptr) {
            flushes->fetch_add(1U, std::memory_order_relaxed);
        }
        return {};
    }
    void stop() noexcept {}
};

void test_foreign_flush_summary_not_pushed_into_owner_ring() {
    using P = detail::Producer<4, 128, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);

    std::atomic<std::uint64_t> events{0};
    std::atomic<std::uint64_t> summaries{0};
    std::atomic<std::uint64_t> flushes{0};
    std::atomic<bool> entered{false};
    std::atomic<bool> gate{false};
    char summary_text[256]{};

    detail::AsyncWorker<P, SummaryGateSink> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, &events, &summaries, &flushes,
                        &entered, &gate, summary_text, sizeof summary_text)
                 .has_value());
    NX_CHECK(wait_until_test([&] { return worker.writer_started(); }));

    std::atomic<bool> fill_go{false};
    std::atomic<bool> drops_ready{false};
    std::atomic<bool> owner_logging{false};
    std::atomic<bool> owner_stop{false};
    std::jthread owner([&] {
        prod.emit(LogLevel::Info, "owner trigger");
        while (!fill_go.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        for (int i = 0; i < 8; ++i) {
            prod.emit(LogLevel::Info, "owner fill {}", i);
        }
        drops_ready.store(true, std::memory_order_release);
        while (!owner_logging.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        std::uint64_t sequence = 0;
        while (!owner_stop.load(std::memory_order_relaxed)) {
            prod.emit(LogLevel::Info, "owner live {}", sequence++);
        }
    });
    NX_CHECK(wait_until_test([&] { return entered.load(std::memory_order_acquire); }));
    fill_go.store(true, std::memory_order_release);
    NX_CHECK(wait_until_test([&] { return drops_ready.load(std::memory_order_acquire); }));
    NX_CHECK(prod.dropped().buffer_full >= 4U);

    const std::uint64_t requests_before = worker.flush_request_count_for_test();
    std::atomic<int> flush_result{0};
    std::jthread flusher(
        [&] { flush_result.store(worker.flush().has_value() ? 1 : 2, std::memory_order_release); });
    NX_CHECK(
        wait_until_test([&] { return worker.flush_request_count_for_test() > requests_before; }));
    owner_logging.store(true, std::memory_order_release);
    gate.store(true, std::memory_order_release);
    flusher.join();
    owner_stop.store(true, std::memory_order_release);
    owner.join();
    NX_CHECK(flush_result.load(std::memory_order_acquire) == 1);
    NX_CHECK(summaries.load(std::memory_order_acquire) == 1U);
    worker.stop();

    // @scenario logging/multi-producer#Foreign-thread flush never touches another shard's ring
    NX_CHECK(summaries.load(std::memory_order_acquire) == 1U);
    NX_CHECK(std::string_view(summary_text).find("buffer-full: ") != std::string_view::npos);
}

} // namespace

void suite_concurrent_flush_status() {
    run_suite("concurrent_flush_status", test_concurrent_flush_status);
}

void suite_barrier_ignores_late_records() {
    run_suite("barrier_ignores_late_records", test_barrier_ignores_late_records);
    run_suite("empty_barrier_completes", test_empty_barrier_completes_immediately);
}

void suite_sustained_producer_barrier() {
    run_suite("sustained_producer_barrier", test_sustained_producer_barrier);
}

void suite_idle_flush_and_stop_wake() {
    run_suite("idle_flush_and_stop_wake", test_idle_flush_and_stop_wake);
}

void suite_flush_summary_race() {
    run_suite("flush_summary_race", test_flush_summary_race);
    run_suite("foreign_flush_summary", test_foreign_flush_summary_not_pushed_into_owner_ring);
}

void suite_shutdown_drain_race() {
    run_suite("shutdown_drain_race", test_shutdown_drain_race);
}

void suite_drop_visibility() {
    run_suite("drop_visibility", test_drop_visibility);
}

void suite_summary_claim_race() {
    run_suite("summary_claim_race", test_summary_claim_race);
}

void suite_event_failure_reporting() {
    run_suite("event_failure_reporting", test_event_failure_reporting);
}

void suite_batch_boundary() {
    run_suite("batch_boundary", test_batch_boundary);
}

void suite_flush_timeout_then_success() {
    run_suite("flush_timeout_then_success", test_flush_timeout_then_success);
}

void suite_flush_busy_caller_bounded() {
    run_suite("flush_busy_caller_bounded", test_flush_busy_caller_bounded);
}

void suite_newer_barrier_supersedes() {
    run_suite("newer_barrier_supersedes", test_newer_barrier_supersedes_abandoned_target);
}

void suite_sink_failure_diagnostic() {
    run_suite("sink_failure_diagnostic", test_sink_failure_diagnostic);
    run_suite("producer_stalled_sink", test_producer_not_blocked_by_stalled_sink);
}
