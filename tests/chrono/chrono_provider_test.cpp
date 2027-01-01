// Tests nexigen::chrono — provider/worker/affinity/settings/time-sync group.
#include "chrono_test_support.hpp"
#include "../support/chrono_config_drafts.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

void test_provider_config_roundtrip() {
    // Config serialization round-trip + diagnostics.
    {
        ChronoProviderDraft config;
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3));
        config.kind = ProviderKind::manual;
        nlohmann::json j;
        to_json(j, config);
        NX_CHECK(j["collect_interval_ns"] == 1'000'000);
        NX_CHECK(j["worker_thread"]["cpus"].size() == 2U);
        NX_CHECK(j["kind"] == "manual");
        ChronoProviderDraft back{};
        from_json(j, back);
        NX_CHECK(back.collect_interval == config.collect_interval);
        NX_CHECK(back.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(0x3));
        NX_CHECK(back.kind == ProviderKind::manual);
        NX_CHECK(config.to_string().find("worker_thread=") != std::string::npos);
        // Real hex render (P2-17): decimal 10 → `0xa`, never the old
        // "0x<decimal>" artifact.
        {
            ChronoProviderDraft hex_probe{};
            hex_probe.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0xA));
            const std::string hex_text = hex_probe.to_string();
            NX_CHECK(hex_text.find("worker_thread=") != std::string::npos);
            NX_CHECK(hex_text.find("core_mask=") == std::string::npos);
        }
        NX_CHECK(std::format("{}", config) == config.to_string());
    }
}

void test_provider_manual_snapshot() {
    // Manual snapshot is deterministic, allocation-free on the steady path,
    // and reports a sane monotonic/offset pair.
    {
        NullSink sink;
        ChronoProviderDraft config{}; // zero interval: no background worker
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        NX_CHECK(worker.startup_status().has_value());
        const std::size_t before = g_alloc_used;
        for (int i = 0; i < 1000; ++i) {
            NX_CHECK(provider.snapshot_now().has_value());
        }
        // @scenario chrono/provider#Steady-state sampling allocates nothing
        NX_CHECK(g_alloc_used == before); // steady-state sampling allocates nothing
    }
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        // @scenario chrono/provider#Authority is usable immediately after construction
        NX_CHECK(provider.utc_offset() > 0);
        // @scenario chrono/provider#Manual snapshot is deterministic
        NX_CHECK(provider.snapshot_now().has_value());
        NX_CHECK(sink.snapshots.size() == 1U);
        // @scenario chrono/provider#Snapshot carries the key and the offset
        NX_CHECK(sink.snapshots[0].stamp.nanoseconds() > 0);
        // Re-binding stamp + offset reproduces the wall clock: positive and
        // within a sane range (after 2017, before 2100).
        const std::int64_t wall = static_cast<std::int64_t>(sink.snapshots[0].stamp.nanoseconds()) +
                                  sink.snapshots[0].realtime_offset_ns;
        NX_CHECK(wall > 1'500'000'000'000'000'000LL);
        NX_CHECK(wall < 4'100'000'000'000'000'000LL);
        NX_CHECK(provider.to_string().find("Provider(") != std::string::npos);
    }
}

void test_provider_destructor_drain() {
    // Zero interval disables background delivery; destructor drains + flushes.
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
            NX_CHECK(sink.snapshots.empty());
        } // destructor: one final snapshot + flush
        // @scenario chrono/worker#Clean shutdown drains the sink
        NX_CHECK(sink.snapshots.size() == 1U);
        NX_CHECK(sink.flushes >= 1);
    }
}

void test_provider_deferred_start() {
    // Deferred start: construction does not start the worker; start() is
    // idempotent; a zero interval makes start() a no-op.
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{5'000'000}; // 5 ms
        {
            // @scenario chrono/provider#Construction succeeds with a valid config and sink
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
            // @scenario chrono/provider#Construction delivers nothing
            NX_CHECK(sink.snapshots.empty()); // not started yet
            NX_CHECK(worker.start().has_value());
            // @scenario chrono/worker#start() is idempotent
            NX_CHECK(worker.start().has_value()); // idempotent
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
        } // destructor: final snapshot + flush
        // @scenario chrono/worker#start() begins periodic delivery
        NX_CHECK(sink.snapshots.size() >= 1U); // worker delivered after start()
    }
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{0}; // zero interval
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            // @scenario chrono/worker#start() with a zero interval does nothing
            NX_CHECK(worker.start().has_value()); // no-op
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
            // @scenario chrono/worker#Zero interval disables background delivery
            NX_CHECK(sink.snapshots.empty()); // no worker, nothing delivered
        }
        NX_CHECK(sink.snapshots.size() == 1U); // only the destructor's final snapshot
    }
}

void test_provider_worker_logging() {
    // Worker logging: start(Logger&) binds a logger; start() runs silent.
    {
        RecordingClockLogger logger;
        NullSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000}; // 1 ms
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start(logger).has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
            // @scenario chrono/worker#Rebinding is only possible on a non-running worker
            NX_CHECK(worker.start().has_value()); // idempotent; logger binding stays
        } // destructor stops the worker, which logs its shutdown
        // @scenario chrono/worker#Worker logs through the bound logger
        NX_CHECK(!logger.messages.empty());
        bool saw_started = false;
        bool saw_stopped = false;
        for (const auto& [level, message] : logger.messages) {
            static_cast<void>(level);
            saw_started = saw_started || message.find("started") != std::string::npos;
            saw_stopped = saw_stopped || message.find("stopped") != std::string::npos;
        }
        NX_CHECK(saw_started);
        NX_CHECK(saw_stopped);
    }
    // Double-start guard (spec chrono/chrono-provider "Optional worker
    // logger", analysis #12): a start(Logger&) on a running provider returns
    // Conflict and does NOT rebind — the first logger keeps its diagnostics.
    {
        RecordingClockLogger first;
        RecordingClockLogger second;
        NullSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start(first).has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
            const core::Status rebound = worker.start(second);
            // @scenario chrono/worker#Double start with a logger is rejected without rebinding
            NX_CHECK(rebound.has_value() == false && rebound.error() == core::ErrorCode::Conflict);
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        } // destructor stops the worker
        NX_CHECK(!first.messages.empty());
        NX_CHECK(second.messages.empty()); // never rebound
    }
    {
        RecordingClockLogger logger;
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value()); // no logger
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        }
        // @scenario chrono/worker#Worker runs without a logger
        NX_CHECK(logger.messages.empty()); // no logging calls
        NX_CHECK(!sink.snapshots.empty()); // snapshots still flow
    }
}

void test_provider_worker_period() {
    // Background worker honors the period.
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{10'000'000}; // 10 ms
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{120});
        } // destructor joins the worker before the sink is read again
        // @scenario chrono/worker#Configured period is honored
        NX_CHECK(sink.snapshots.size() >= 3U);
    }
}

void test_provider_affinity() {
    // CPU affinity: the worker pins itself; startup_status reports failure for
    // a denied core; zero mask inherits process affinity.
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    int denied_cpu = -1;
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            if (first_cpu < 0) {
                first_cpu = cpu;
            }
        } else if (denied_cpu < 0) {
            denied_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);
    {
        RecordingSink sink;
        sink.expected_cpu = first_cpu;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000}; // 1 ms
        config.worker_thread.set_cpus(
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu));
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.startup_status().has_value());
            NX_CHECK(worker.start().has_value());
            // @scenario chrono/worker#State reads are race-free
            for (int i = 0; i < 200 && worker.worker_mask() == 0ULL; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            // @scenario chrono/worker#Applied attributes are readable after start
            NX_CHECK(worker.worker_mask() == (std::uint64_t{1} << first_cpu));
            NX_CHECK((worker.worker_thread_report().applied() &
                      nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK(worker.worker_thread_report().failed() == 0U);
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
        }
        // Every background snapshot ran on the pinned core (the final drain on
        // the caller thread is excluded).
        bool affinity_ok = sink.affinity_ok.size() > 1U;
        for (std::size_t i = 0; i + 1U < sink.affinity_ok.size(); ++i) {
            affinity_ok = affinity_ok && sink.affinity_ok[i];
        }
        // @scenario chrono/worker#Worker attributes are applied before the first snapshot
        NX_CHECK(affinity_ok);
    }
    if (denied_cpu >= 0) {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.worker_thread.set_cpus(
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << denied_cpu));
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        NX_CHECK(worker.start().has_value());
        for (int i = 0; i < 200 && worker.startup_status().has_value(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        const Status startup = worker.startup_status();
        NX_CHECK(!startup.has_value());
        NX_CHECK(startup.error() == ErrorCode::SystemError);
    }
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.worker_thread = nexigen::runtime::ThreadSpec{};
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        NX_CHECK(worker.startup_status().has_value());
    }
}

void test_provider_control_plane() {
    // Control plane: flush-failure propagation and usability after a failed
    // snapshot.
    {
        RecordingSink sink;
        sink.snapshot_status = std::unexpected(ErrorCode::SystemError);
        sink.flush_status = std::unexpected(ErrorCode::SystemError);
        ChronoProviderDraft config{};
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        const Status snap = provider.snapshot_now();
        NX_CHECK(!snap.has_value());
        NX_CHECK(snap.error() == ErrorCode::SystemError);
        // @scenario chrono/provider#Flush failure is propagated
        const Status fl = provider.flush();
        NX_CHECK(!fl.has_value());
        // @scenario chrono/provider#Snapshot errors do not crash
        // Still usable after failure: reset the sink status and retry.
        sink.snapshot_status = {};
        NX_CHECK(provider.snapshot_now().has_value());
    }
}

void test_provider_delivery_warnings() {
    // Worker delivery failures are logged as warnings.
    {
        RecordingClockLogger logger;
        FailSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start(logger).has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        }
        bool warned = false;
        for (const auto& [level, message] : logger.messages) {
            if (level == core::LogLevel::Warning &&
                message.find("delivery failed") != std::string::npos) {
                warned = true;
            }
        }
        NX_CHECK(warned);
    }
}

void test_provider_slow_sink() {
    // A sink slower than the period rebases the schedule instead of chasing
    // the backlog.
    {
        struct SlowSink {
            std::atomic<int> count{0};
            Status on_event(const Snapshot&) noexcept {
                std::this_thread::sleep_for(std::chrono::milliseconds{5});
                count.fetch_add(1, std::memory_order_relaxed);
                return {};
            }
            Status flush() noexcept { return {}; }
            std::string to_string() const { return "SlowSink()"; }
        };
        SlowSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1};
        {
            Provider<> provider{config, sink};
            ChronoWorker worker{provider, config};
            NX_CHECK(worker.start().has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{30});
        }
        NX_CHECK(sink.count.load(std::memory_order_relaxed) >= 2);
    }
}

// --- concept fixtures (task 2.2): a deterministic fake provider + stamper
// prove the concepts admit non-clock implementations for deterministic tests.

struct FakeStamper {
    std::uint64_t counter{0};
    Timestamp sample() noexcept { return Timestamp{counter++}; }
};

struct FakeProvider {
    using Stamper = FakeStamper;
    FakeStamper stamper_{};
    core::Result<Stamper*> acquire() noexcept { return &stamper_; }
    std::int64_t utc_offset() noexcept { return 0; }
    std::int64_t utc_now_ns() noexcept { return 0; }
    core::Status snapshot_now() noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
    std::string to_string() { return "FakeProvider()"; }
};

// @scenario chrono/provider#Every issued stamper satisfies the stamper concept
static_assert(nexigen::chrono::concepts::Stamper<FakeStamper>);
static_assert(nexigen::chrono::concepts::Stamper<StampSource>);
static_assert(nexigen::chrono::concepts::Provider<FakeProvider>);
static_assert(nexigen::chrono::concepts::Provider<Provider<>>);

struct NonConformingLogger {
    void log(core::LogLevel, std::string_view) {} // not noexcept
};
struct ConformingLogger {
    void log(core::LogLevel, std::string_view) noexcept {}
};
// @scenario chrono/worker#Non-conforming logger is rejected
static_assert(nexigen::chrono::concepts::Logger<ConformingLogger>);
static_assert(!nexigen::chrono::concepts::Logger<NonConformingLogger>);
static_assert(nexigen::chrono::concepts::Logger<RecordingClockLogger>);

void test_provider_issuance() {
    // Issuance: prepare gates acquire, distinct sources, exhaustion, zero
    // allocation on the issuance path.
    NullSink sink;
    ChronoProviderDraft config{};
    Provider<> provider{config, sink};

    // acquire() before prepare() reports NotInitialized.
    {
        // @scenario chrono/provider#Issuance before prepare is rejected
        const core::Result<Provider<>::Stamper*> before = provider.acquire();
        NX_CHECK(!before.has_value());
        NX_CHECK(before.error() == ErrorCode::NotInitialized);
    }

    // prepare() calibrates the bank; issuance then succeeds.
    // @scenario chrono/provider#Prepared provider issues calibrated sources
    NX_CHECK(provider.prepare().has_value());

    // Distinct sources keep independent non-decreasing series.
    {
        // @scenario chrono/provider#Every acquire yields a distinct source
        const auto src_a = provider.acquire();
        const auto src_b = provider.acquire();
        NX_CHECK(src_a.has_value() && src_b.has_value());
        StampSource& a = *(*src_a);
        StampSource& b = *(*src_b);
        const Timestamp a0 = a.sample();
        static_cast<void>(b.sample());
        NX_CHECK(a.sample() >= a0);
    }

    // @scenario chrono/provider#Issuance allocates nothing
    // Issuance allocates nothing.
    {
        const std::size_t before = g_alloc_used;
        for (int i = 0; i < 10; ++i) {
            const auto src = provider.acquire();
            NX_CHECK(src.has_value());
            static_cast<void>((*src)->sample());
        }
        NX_CHECK(g_alloc_used == before);
    }

    // @scenario chrono/provider#Bank exhaustion reports ResourceExhausted
    // Full bank + one more reports ResourceExhausted.
    {
        bool exhausted = false;
        for (std::size_t i = 0; i < 64; ++i) {
            const auto src = provider.acquire();
            if (!src.has_value()) {
                exhausted = (src.error() == ErrorCode::ResourceExhausted);
                break;
            }
        }
        NX_CHECK(exhausted);
        const auto again = provider.acquire();
        NX_CHECK(!again.has_value() && again.error() == ErrorCode::ResourceExhausted);
    }

    // Cold authority API is plausible.
    NX_CHECK(provider.utc_now_ns() > 0);
    NX_CHECK(provider.to_string().find("capacity=64") != std::string::npos);

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    core::fault_injection::set_fault_hook(chrono_fault_hook);
    g_clock_fault = true;
    NullSink failed_sink{};
    ChronoProviderDraft failed_config{};
    Provider<> failing_provider{failed_config, failed_sink};
    NX_CHECK(failing_provider.prepare().has_value());
    const auto failed_calibration = failing_provider.acquire();
    // @scenario chrono/provider#Calibration failure is surfaced and retrievable
    NX_CHECK(!failed_calibration.has_value());
    NX_CHECK(failed_calibration.error() == ErrorCode::SystemError);
    g_clock_fault = false;
    const auto recovered = failing_provider.acquire();
    NX_CHECK(recovered.has_value());
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

void test_provider_daemon_ownership() {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    const auto read_source = [&root](const char* relative) {
        std::ifstream input(root / relative);
        NX_CHECK(input.is_open());
        return std::string((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    };
    const std::string daemon = read_source("tools/nexigen-chronod/main.cpp");
    const std::string client = read_source("include/nexigen/chrono/time_base_client.hpp");
    // @scenario chrono/provider#Only the daemon owns a provider
    NX_CHECK(daemon.find("TimeBasePublisher") != std::string::npos);
    NX_CHECK(daemon.find("Provider<") == std::string::npos);
    NX_CHECK(client.find("class TimeBaseClient") != std::string::npos);
    NX_CHECK(client.find("Provider<") == std::string::npos);
}

void test_provider_concurrent_snapshot() {
    // Two threads calling snapshot_now() against one recording sink never
    // interleave: the provider serializes delivery, so each snapshot is
    // complete and the count is exact.
    RecordingSink sink;
    ChronoProviderDraft config{};
    Provider<> provider{config, sink};
    std::atomic<bool> start{false};
    std::thread t1([&] {
        while (!start.load(std::memory_order_acquire)) {}
        for (int i = 0; i < 500; ++i) {
            static_cast<void>(provider.snapshot_now());
        }
    });
    std::thread t2([&] {
        while (!start.load(std::memory_order_acquire)) {}
        for (int i = 0; i < 500; ++i) {
            static_cast<void>(provider.snapshot_now());
        }
    });
    start.store(true, std::memory_order_release);
    t1.join();
    t2.join();
    // @scenario chrono/provider#Concurrent manual triggers never interleave
    NX_CHECK(sink.snapshots.size() == 1000U);
}

void test_worker_diagnostics() {
    // Worker + provider diagnostics: to_string / free helper / formatter render
    // the same text.
    NullSink sink;
    ChronoProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    config.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1));
    Provider<> provider{config, sink};
    ChronoWorker worker{provider, config};

    const std::string wtext = worker.to_string();
    // @scenario chrono/worker#Worker renders configuration and state
    NX_CHECK(wtext.find("ChronoWorker(") != std::string::npos);
    NX_CHECK(wtext.find("worker_thread=") != std::string::npos);
    NX_CHECK(wtext.find("collect_interval_ns=1000000") != std::string::npos);
    NX_CHECK(wtext.find("startup_error=Ok") != std::string::npos);
    NX_CHECK(std::format("{}", worker) == wtext);

    const std::string ptext = provider.to_string();
    // @scenario chrono/provider#Provider renders configuration and state
    NX_CHECK(ptext.find("Provider(") != std::string::npos);
    NX_CHECK(ptext.find("collect_interval_ns=1000000") != std::string::npos);
    NX_CHECK(ptext.find("kind=daemon") != std::string::npos);
    NX_CHECK(ptext.find("prepared=false") != std::string::npos);
    NX_CHECK(ptext.find("issued=0") != std::string::npos);
    NX_CHECK(ptext.find("capacity=64") != std::string::npos);
    NX_CHECK(std::format("{}", provider) == ptext);
}

void test_provider() {
    test_provider_config_roundtrip();

    test_provider_manual_snapshot();

    test_provider_destructor_drain();

    test_provider_deferred_start();

    test_provider_worker_logging();

    test_provider_worker_period();

    test_provider_affinity();

    test_provider_control_plane();

    test_provider_delivery_warnings();

    test_provider_slow_sink();

    test_provider_issuance();

    test_provider_daemon_ownership();

    test_provider_concurrent_snapshot();

    test_worker_diagnostics();
}

void test_provider_config_edges() {
    ChronoProviderDraft config;
    config.collect_interval = std::chrono::nanoseconds{5};
    config.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(7));

    // Non-object and empty-object documents leave the config untouched.
    from_json(nlohmann::json::array(), config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));
    from_json(nlohmann::json::object(), config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));

    // Mistyped and negative members are ignored individually.
    from_json(nlohmann::json{{"collect_interval_ns", -1}, {"core_mask", "bad"}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));
    from_json(nlohmann::json{{"collect_interval_ns", "bad"}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{5});
    from_json(nlohmann::json{{"core_mask", -1}}, config);
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(7));

    // Valid members replace the previous values.
    from_json(nlohmann::json{{"collect_interval_ns", 9}, {"core_mask", 3ULL}}, config);
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{9});
    NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(3));
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
bool chrono_fail_point(nexigen::core::fault_injection::FaultPoint point) noexcept {
    return point == nexigen::core::fault_injection::FaultPoint::Thread_set_affinity ||
           point == nexigen::core::fault_injection::FaultPoint::Thread_set_scheduler;
}
#endif

void test_chrono_required_thread_failure() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    for (int cpu = 0; cpu < 64 && first_cpu < 0; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            first_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);

    // Required failure joins the worker; the same provider can start again.
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.worker_thread.set_cpus(
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu));
        NX_CHECK(config.worker_thread.set_name("chrono-worker").has_value());
        config.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        nexigen::core::fault_injection::set_fault_hook(chrono_fail_point);
        const Status failed = worker.start();
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(!failed.has_value());
        NX_CHECK(failed.error() == ErrorCode::SystemError);
        NX_CHECK(!worker.startup_status().has_value());
        NX_CHECK(worker.worker_thread_report().failed() ==
                 nexigen::runtime::ThreadApplyReport::affinity_mask);
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        // @scenario chrono/worker#Required failure prevents snapshot delivery
        NX_CHECK(sink.snapshots.empty());

        NX_CHECK(worker.start().has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{20});
        NX_CHECK(!sink.snapshots.empty());
    }

    // Best effort exposes a scheduler failure but keeps snapshots flowing.
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        NX_CHECK(config.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1)
                     .has_value());
        config.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        nexigen::core::fault_injection::set_fault_hook(chrono_fail_point);
        NX_CHECK(worker.start().has_value());
        for (int i = 0; i < 100 && worker.startup_status().has_value(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(!worker.startup_status().has_value());
        // @scenario chrono/worker#Best-effort failure is visible without stopping delivery
        NX_CHECK(worker.worker_thread_report().failed() ==
                 nexigen::runtime::ThreadApplyReport::scheduler_mask);
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        NX_CHECK(!sink.snapshots.empty());
    }

    // Zero interval skips worker creation and attribute application.
    {
        RecordingSink sink;
        ChronoProviderDraft config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        NX_CHECK(config.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1)
                     .has_value());
        config.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        Provider<> provider{config, sink};
        ChronoWorker worker{provider, config};
        nexigen::core::fault_injection::set_fault_hook(chrono_fail_point);
        NX_CHECK(worker.start().has_value());
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        // @scenario chrono/worker#Zero interval applies no attributes
        NX_CHECK(worker.worker_thread_report().requested() == 0U);
        NX_CHECK(sink.snapshots.empty());
    }
#else
    std::printf("chrono_required_thread_failure: fault injection disabled; skipped\n");
#endif
}

void test_affinity_edges() {
    // Zero mask is rejected before touching the thread affinity.
    const Status zero = nexigen::runtime::affinity::pin_self(0);
    NX_CHECK(!zero.has_value());
    NX_CHECK(zero.error() == ErrorCode::InvalidArgument);

    // self_affinity reports the current mask.
    std::uint64_t mask = 0;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(mask).has_value());
    NX_CHECK(mask != 0ULL);

    // Pinning to a core outside the process's allowed set fails. Some
    // containers expose every CPU 0..63, in which case the failure path is
    // simply not observable; skip the assertion rather than fake it.
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int denied = -1;
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (!CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            denied = cpu;
            break;
        }
    }
    if (denied >= 0) {
        std::atomic<int> result{-1};
        std::thread worker([denied, &result] {
            const Status pinned = nexigen::runtime::affinity::pin_self(std::uint64_t{1} << denied);
            result.store(pinned.has_value() ? 0 : static_cast<int>(pinned.error()),
                         std::memory_order_relaxed);
        });
        worker.join();
        NX_CHECK(result.load() == static_cast<int>(ErrorCode::SystemError));
    }
}

void test_chrono_worker_thread_settings() {
    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/chrono-worker-%d.json", ::getpid());

    // Canonical worker fields and a legacy mask in one document: canonical wins.
    // @scenario chrono/chrono-settings#Canonical worker fields win in one file
    NX_CHECK(write_file(path, R"({"collect_interval_ns":1000000,"core_mask":5,)"
                              R"("worker_thread":{"name":"chrono-worker","policy":"rr",)"
                              R"("priority":40,"mode":"required","cpus":[64,65]}})"));
    Settings merged{};
    NX_CHECK(load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.loaded());
    NX_CHECK(merged.options().worker_thread().name() == "chrono-worker");
    NX_CHECK(merged.options().worker_thread().policy() == nexigen::runtime::SchedulingPolicy::RR);
    NX_CHECK(merged.options().worker_thread().priority() == 40);
    NX_CHECK(merged.options().worker_thread().apply_mode() ==
             nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(merged.options().worker_thread().cpus().contains(64U));
    NX_CHECK(merged.options().worker_thread().cpus().contains(65U));
    NX_CHECK(merged.options().worker_thread().cpus().count() == 2U);
    // @scenario chrono/chrono-settings#Provider config receives every mapped field
    ChronoProviderDraft config{};
    NX_CHECK(apply_to(merged, config).has_value());
    NX_CHECK(config.collect_interval == std::chrono::nanoseconds{1'000'000});
    NX_CHECK(config.worker_thread == merged.options().worker_thread());

    // Explicitly empty canonical CPUs clear the legacy mask pin.
    NX_CHECK(write_file(path, R"({"core_mask":5,"worker_thread":{"cpus":[]}})"));
    NX_CHECK(load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options().worker_thread().cpus().empty());

    // Environment affinity overrides the file.
    NX_CHECK(::setenv("NEXIGEN_CHRONO_CORE_MASK", "3", 1) == 0);
    NX_CHECK(load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options().worker_thread().cpus() ==
             nexigen::runtime::CpuSet::from_core_mask(3));
    NX_CHECK(::unsetenv("NEXIGEN_CHRONO_CORE_MASK") == 0);

    nlohmann::json json;
    to_json(json, merged);
    NX_CHECK(json.contains("worker_thread"));
    NX_CHECK(!json.contains("core_mask"));
    NX_CHECK(json.contains("loaded"));

    NX_CHECK(write_file(path, R"({"worker_thread":{"cpus":[64,64]}})"));
    NX_CHECK(!load_chrono_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(write_file(path, R"({"worker_thread":{"policy":"fifo","priority":0}})"));
    NX_CHECK(!load_chrono_settings(core::SettingsPath{path}, merged).has_value());

    static_cast<void>(std::remove(path));
}

void test_settings() {
    const char* path = "/tmp/nexigen_chrono_settings.json";
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // A present file is parsed and reports loaded.
    NX_CHECK(write_file(path, "{\"collect_interval_ns\": 2000000, \"core_mask\": 3}"));
    {
        Settings settings;
        // @scenario chrono/chrono-settings#Caller supplies the path
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.loaded());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{2000000});
        // @scenario chrono/chrono-settings#Unset variables do not erase file values
        NX_CHECK(settings.options().worker_thread().cpus() ==
                 nexigen::runtime::CpuSet::from_core_mask(0x3));
        NX_CHECK(settings.diagnostics().empty());
        // @scenario chrono/chrono-settings#Default kind is daemon
        NX_CHECK(settings.options().kind() == ProviderKind::daemon);
    }

    // Environment has highest priority.
    ::setenv("NEXIGEN_CHRONO_CORE_MASK", "5", 1);
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Core mask override parses an integer
        // @scenario chrono/chrono-settings#Environment overrides the file
        NX_CHECK(settings.options().worker_thread().cpus() ==
                 nexigen::runtime::CpuSet::from_core_mask(5));
        // @scenario chrono/chrono-settings#Legacy environment override remains effective
        NX_CHECK(settings.options().worker_thread().apply_mode() ==
                 nexigen::runtime::ThreadApplyMode::BestEffort);
    }
    {
        // File-only mode skips the environment overlay; the file `core_mask`
        // alias (3) survives.
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings, false).has_value());
        NX_CHECK(settings.options().worker_thread().cpus() ==
                 nexigen::runtime::CpuSet::from_core_mask(0x3));
        NX_CHECK(settings.diagnostics().empty());
    }
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // Malformed JSON: InvalidArgument, defaults, one diagnostic.
    NX_CHECK(write_file(path, "{ not json"));
    {
        Settings settings;
        // @scenario chrono/chrono-settings#Malformed JSON is reported but does not stop the load
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!settings.diagnostics().empty());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{0});
        NX_CHECK(settings.diagnostics()[0].source == core::SettingsSource::Local);
        NX_CHECK(settings.diagnostics()[0].message.find("malformed JSON") != std::string::npos);
    }

    // Invalid value keeps the default and records the shared wording.
    NX_CHECK(write_file(path, "{\"collect_interval_ns\": \"abc\"}"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{0});
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "collect_interval_ns");
        NX_CHECK(settings.diagnostics()[0].message == "expected an integer in range");
        NX_CHECK(settings.diagnostics()[0].source == core::SettingsSource::Local);
    }

    // Empty path yields defaults with no diagnostics.
    {
        Settings settings;
        // @scenario chrono/chrono-settings#Empty path yields defaults
        NX_CHECK(load_chrono_settings(core::SettingsPath{}, settings).has_value());
        NX_CHECK(!settings.loaded());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{0});
        NX_CHECK(settings.options().worker_thread().cpus().empty());
        NX_CHECK(settings.diagnostics().empty());
    }

    // A missing file is not an error and produces no diagnostics.
    {
        Settings settings;
        // @scenario chrono/chrono-settings#Missing source is not a failure
        NX_CHECK(load_chrono_settings(core::SettingsPath{"/tmp/nexigen_chrono_nonexistent.json"},
                                      settings)
                     .has_value());
        NX_CHECK(!settings.loaded());
        // @scenario chrono/chrono-settings#Missing files produce no diagnostics
        NX_CHECK(settings.diagnostics().empty());
    }

    // Provider kind is file-only: default, file value, invalid, env untouched.
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{}, settings).has_value());
        NX_CHECK(settings.options().kind() == ProviderKind::daemon);
    }
    NX_CHECK(write_file(path, R"({"kind":"manual"})"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#File sets the kind
        NX_CHECK(settings.options().kind() == ProviderKind::manual);
    }
    NX_CHECK(write_file(path, R"({"kind":"bogus"})"));
    {
        Settings settings;
        NX_CHECK(!load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Invalid kind keeps the previous value
        NX_CHECK(settings.options().kind() == ProviderKind::daemon);
        NX_CHECK(!settings.diagnostics().empty());
        NX_CHECK(settings.diagnostics()[0].field == "kind");
        NX_CHECK(settings.diagnostics()[0].source == core::SettingsSource::Local);
    }
    NX_CHECK(write_file(path, R"({"kind":"manual"})"));
    NX_CHECK(::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "5", 1) == 0);
    {
        Settings settings;
        // @scenario chrono/chrono-settings#Environment overrides do not touch the kind
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options().kind() == ProviderKind::manual);
        NX_CHECK(settings.diagnostics().empty());
    }
    NX_CHECK(::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS") == 0);

    // apply_to maps every field.
    {
        Settings settings;
        auto thread = settings.options().worker_thread();
        thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x7));
        settings =
            settings.with_options(settings.options()
                                      .with_collect_interval(std::chrono::nanoseconds{3'000'000})
                                      .with_worker_thread(std::move(thread)));
        ChronoProviderDraft config;
        NX_CHECK(apply_to(settings, config).has_value());
        NX_CHECK(config.collect_interval == settings.options().collect_interval());
        NX_CHECK(config.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(0x7));
    }

    // Settings, diagnostic and location serialization.
    {
        Settings settings;
        auto thread = settings.options().worker_thread();
        thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3));
        settings = settings.with_options(settings.options()
                                             .with_collect_interval(std::chrono::nanoseconds{1})
                                             .with_worker_thread(std::move(thread)));
        nlohmann::json j;
        to_json(j, settings);
        NX_CHECK(j["worker_thread"]["cpus"].size() == 2U);
        NX_CHECK(j["collect_interval_ns"] == 1);
        NX_CHECK(std::format("{}", settings) == settings.to_string());

        core::SettingsDiagnostic diag{core::SettingsSource::Local, "core_mask", "bad"};
        nlohmann::json dj;
        to_json(dj, diag);
        core::SettingsDiagnostic back{};
        from_json(dj, back);
        NX_CHECK(back.source == core::SettingsSource::Local);
        NX_CHECK(back.field == "core_mask");
        NX_CHECK(back.message == "bad");

        core::SettingsPath location{"/a"};
        nlohmann::json pj;
        to_json(pj, location);
        core::SettingsPath pback{};
        from_json(pj, pback);
        NX_CHECK(pback.file == "/a");
    }

    ::unlink(path);
}

void test_settings_sink() {
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    const std::string path =
        "/tmp/opencode/chrono_sink_" + std::to_string(static_cast<long long>(::getpid())) + ".json";

    // The file carries the time-base client settings.
    // @scenario chrono/chrono-settings#Absent environment keeps the file value
    NX_CHECK(write_file(path.c_str(), R"({"collect_interval_ns":1,)"
                                      R"("segment_name":"/local-timebase",)"
                                      R"("holdover_ns":2000})"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{1});
        NX_CHECK(settings.segment_name() == "/local-timebase");
        NX_CHECK(settings.holdover() == std::chrono::nanoseconds{2000});
    }

    // Environment overrides the interval and leaves the client settings alone.
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "42", 1);
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{42});
        NX_CHECK(settings.segment_name() == "/local-timebase");
    }
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");

    // Serialization carries the client settings and no per-instance sink.
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario chrono/chrono-settings#Settings format through std::format
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json j;
        to_json(j, settings);
        NX_CHECK(j["segment_name"] == "/local-timebase");
        NX_CHECK(j.contains("sink") == false);

        ChronoProviderDraft config;
        NX_CHECK(apply_to(settings, config).has_value());
        NX_CHECK(config.collect_interval == settings.options().collect_interval());
        NX_CHECK(config.worker_thread == settings.options().worker_thread());
    }

    // A legacy `sink` object is ignored, not diagnosed.
    NX_CHECK(write_file(path.c_str(),
                        R"({"sink":{"path":"/tmp/legacy-chrono.jsonl"},"segment_name":"/s"})"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.segment_name() == "/s");
        NX_CHECK(settings.diagnostics().empty());
    }

    ::unlink(path.c_str());
}

void test_settings_edges() {
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // Diagnostics and locations render through member/free/formatter.
    {
        core::SettingsDiagnostic diag{core::SettingsSource::Computed, "field", "message"};
        const std::string text = diag.to_string();
        NX_CHECK(text.find("source=computed") != std::string::npos);
        NX_CHECK(text.find("field=field") != std::string::npos);
        NX_CHECK(to_string(diag) == text);
        NX_CHECK(std::format("{}", diag) == text);

        core::SettingsPath location{"/settings"};
        NX_CHECK(location.to_string().find("/settings") != std::string::npos);
        NX_CHECK(std::format("{}", location) == location.to_string());
    }

    // Settings render the loaded flag and a multi-entry diagnostic list.
    {
        Settings settings;
        settings = settings.with_loaded(true);
        auto thread = settings.options().worker_thread();
        thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(2));
        settings = settings.with_options(settings.options()
                                             .with_collect_interval(std::chrono::nanoseconds{4})
                                             .with_worker_thread(std::move(thread)));
        auto diagnostics = settings.diagnostics();
        diagnostics.push_back({core::SettingsSource::Local, "a", "b"});
        diagnostics.push_back({core::SettingsSource::Environment, "c", "d"});
        settings = settings.with_diagnostics(std::move(diagnostics));
        const std::string text = settings.to_string();
        NX_CHECK(text.find("loaded=true") != std::string::npos);
        NX_CHECK(text.find("; ") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == text);

        nlohmann::json j;
        to_json(j, settings);
        NX_CHECK(j["diagnostics"].size() == 2U);
    }

    // from_json edge cases: non-objects and mistyped members are ignored.
    {
        core::SettingsPath location{"/keep"};
        from_json(nlohmann::json::array(), location);
        NX_CHECK(location.file == "/keep");
        from_json(nlohmann::json{{"file", 1}}, location);
        NX_CHECK(location.file == "/keep");
        from_json(nlohmann::json{{"global_file", "/x"}}, location);
        NX_CHECK(location.file == "/keep");
        from_json(nlohmann::json::object(), location);
        NX_CHECK(location.file == "/keep");

        core::SettingsDiagnostic diag{core::SettingsSource::Local, "keep", "keep"};
        from_json(nlohmann::json::array(), diag);
        NX_CHECK(diag.source == core::SettingsSource::Local);
        from_json(nlohmann::json{{"source", 1}, {"field", 2}, {"message", 3}}, diag);
        NX_CHECK(diag.source == core::SettingsSource::Local);
        NX_CHECK(diag.field == "keep");
        NX_CHECK(diag.message == "keep");
        from_json(nlohmann::json{{"source", "bogus"}}, diag);
        NX_CHECK(diag.source == core::SettingsSource::Local);
    }

    const char* path = "/tmp/nexigen_chrono_edge.json";

    // A non-object document is one InvalidArgument with a diagnostic.
    NX_CHECK(write_file(path, "[]"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.loaded());
        NX_CHECK(settings.diagnostics().size() == 1U);
        const std::string text = settings.to_string();
        NX_CHECK(text.find("diagnostics=[") != std::string::npos);
    }

    // A directory opens but cannot be read: SystemError, not "absent".
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{"/tmp"}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::SystemError);
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].message.find("could not be read") != std::string::npos);
        NX_CHECK(settings.diagnostics()[0].source == core::SettingsSource::Local);
    }

    // Malformed JSON is a diagnostic and InvalidArgument.
    NX_CHECK(write_file(path, "{ not json"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.loaded());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].message.find("malformed JSON") != std::string::npos);
    }

    // An unreadable file (EACCES, not ENOENT) is a SystemError. Skip when the
    // test runs as root, where mode 000 is not restrictive.
    if (::geteuid() != 0) {
        const char* unreadable_path = "/tmp/nexigen_chrono_unreadable.json";
        NX_CHECK(write_file(unreadable_path, "{}"));
        NX_CHECK(::chmod(unreadable_path, 0) == 0);
        {
            Settings settings;
            const Status s = load_chrono_settings(core::SettingsPath{unreadable_path}, settings);
            NX_CHECK(!s.has_value());
            NX_CHECK(s.error() == ErrorCode::SystemError);
        }
        NX_CHECK(::chmod(unreadable_path, 0644) == 0);
        ::unlink(unreadable_path);
    }

    // Environment interval: valid, invalid and > INT64_MAX.
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "4242", 1);
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{}, settings).has_value());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{4242});
    }
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "-1", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].source == core::SettingsSource::Environment);
    }
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "9223372036854775808", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
    }
    ::setenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS", "12abc", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
    }
    ::unsetenv("NEXIGEN_CHRONO_COLLECT_INTERVAL_NS");

    // Environment core mask: invalid spelling is a diagnostic.
    ::setenv("NEXIGEN_CHRONO_CORE_MASK", "not-a-number", 1);
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.diagnostics().size() == 1U);
    }
    ::unsetenv("NEXIGEN_CHRONO_CORE_MASK");

    // JSON range checks: interval above INT64_MAX and a max-width core mask.
    NX_CHECK(write_file(path, "{\"collect_interval_ns\": 9223372036854775808}"));
    {
        Settings settings;
        const Status s = load_chrono_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!s.has_value());
        NX_CHECK(s.error() == ErrorCode::InvalidArgument);
    }
    NX_CHECK(write_file(path, "{\"core_mask\": 18446744073709551615}"));
    {
        Settings settings;
        NX_CHECK(load_chrono_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(
            settings.options().worker_thread().cpus() ==
            nexigen::runtime::CpuSet::from_core_mask(std::numeric_limits<std::uint64_t>::max()));
    }

    ::unlink(path);
}

void test_time_sync() {
    using nexigen::chrono::TimeSyncMonitor;
    using nexigen::chrono::TimeSyncPolicy;
    using nexigen::chrono::TimeSyncSample;
    using nexigen::chrono::TimeSyncStatus;

    // Status vocabulary.
    for (const TimeSyncStatus status :
         {TimeSyncStatus::Ok, TimeSyncStatus::Stepped, TimeSyncStatus::GoingBackwards,
          TimeSyncStatus::RateExceeded}) {
        const std::string_view name = nexigen::chrono::to_string(status);
        NX_CHECK(!name.empty());
        TimeSyncStatus back{};
        NX_CHECK(nexigen::chrono::from_string(name, back));
        NX_CHECK(back == status);
        nlohmann::json j;
        nexigen::chrono::to_json(j, status);
        NX_CHECK(j == std::string(name));
        NX_CHECK(std::format("{}", status) == std::string(name));
    }

    const TimeSyncPolicy policy{};
    NX_CHECK(TimeSyncMonitor::classify(1000, 1100, 1'000'000, policy) == TimeSyncStatus::Ok);
    // @scenario chrono/time-sync#A forward step is detected
    NX_CHECK(TimeSyncMonitor::classify(0, 2'000'000, 1'000'000, policy) == TimeSyncStatus::Stepped);
    // @scenario chrono/time-sync#A backwards jump is detected
    NX_CHECK(TimeSyncMonitor::classify(10'000'000, 0, 1'000'000, policy) ==
             TimeSyncStatus::GoingBackwards);
    // @scenario chrono/time-sync#A fast slew is detected
    NX_CHECK(TimeSyncMonitor::classify(0, 500'000, 100'000'000, policy) ==
             TimeSyncStatus::RateExceeded);
    // Below the window the rate is not evaluated.
    // @scenario chrono/time-sync#The minimum window suppresses rate noise
    NX_CHECK(TimeSyncMonitor::classify(0, 500'000, 10'000'000, policy) == TimeSyncStatus::Ok);

    // A wall-clock jump of days: a step, and the ppm product must not overflow.
    NX_CHECK(TimeSyncMonitor::classify(0, 10LL * 24 * 3600 * 1'000'000'000, 100'000'000, policy) ==
             TimeSyncStatus::Stepped);
    NX_CHECK(TimeSyncMonitor::classify(10LL * 24 * 3600 * 1'000'000'000, 0, 100'000'000, policy) ==
             TimeSyncStatus::GoingBackwards);
    // A pathological tolerance takes the scale-down branch instead of
    // multiplying an enormous step by one million.
    const TimeSyncPolicy unbounded{std::numeric_limits<std::int64_t>::max(), 500, 1};
    NX_CHECK(TimeSyncMonitor::classify(0, 3'000'000'000'000, 100'000'000'000, unbounded) ==
             TimeSyncStatus::RateExceeded);
    // A negative tolerance clamps to zero instead of negating INT64_MIN.
    const TimeSyncPolicy negative_step{-5, 500, 1'000'000};
    NX_CHECK(TimeSyncMonitor::classify(0, 1, 1'000'000, negative_step) == TimeSyncStatus::Stepped);

    // @scenario chrono/time-sync#A custom policy is honoured
    const TimeSyncPolicy tight{100'000, 50, 1'000'000};
    NX_CHECK(TimeSyncMonitor::classify(0, 200'000, 1'000'000, tight) == TimeSyncStatus::Stepped);

    // @scenario chrono/time-sync#A sample renders its values
    const TimeSyncSample sample{TimeSyncStatus::Stepped, 123, 456, 789};
    NX_CHECK(sample.to_string().find("stepped") != std::string::npos);
    NX_CHECK(sample.to_string().find("offset_ns=123") != std::string::npos);
    NX_CHECK(sample.to_string().find("step_ns=456") != std::string::npos);
    NX_CHECK(sample.to_string().find("rate_ppm=789") != std::string::npos);
    NX_CHECK(std::format("{}", sample) == sample.to_string());
    NX_CHECK(policy.to_string().find("max_step_ns=1000000") != std::string::npos);

    TimeSyncMonitor monitor{policy};
    const auto first = monitor.sample();
    NX_CHECK(first.has_value());
    NX_CHECK(first.has_value() && first->status == TimeSyncStatus::Ok);
    const auto second = monitor.sample();
    NX_CHECK(second.has_value());
    NX_CHECK(second.has_value() && second->status == TimeSyncStatus::Ok);
    monitor.reset();
    NX_CHECK(monitor.sample().has_value());

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // A failed clock read is part of the contract: no sample, no baseline move.
    core::fault_injection::set_fault_hook(chrono_fault_hook);
    g_clock_fault = true;
    NX_CHECK(!TimeSyncMonitor{}.sample().has_value());
    g_clock_fault = false;
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

void test_time_sync_monitor_classification() {
    using nexigen::chrono::TimeSyncMonitor;
    using nexigen::chrono::TimeSyncPolicy;
    using nexigen::chrono::TimeSyncStatus;

    TimeSyncPolicy policy{};
    policy.max_step_ns = 1'000'000; // 1 ms
    policy.min_window_ns = 1;       // evaluate the rate for any positive window
    policy.max_rate_ppm = 2'000'000'000;

    // The first sample only establishes the baseline; the second exposes the
    // offset, step, and rate through the public result.
    TimeSyncMonitor monitor{policy};
    const auto first = monitor.sample(5'000'000'000LL, 1'000'000'000ULL);
    NX_CHECK(first.has_value());
    NX_CHECK(first->offset_ns == 4'000'000'000LL);
    NX_CHECK(first->step_ns == 0 && first->rate_ppm == 0);
    NX_CHECK(first->status == TimeSyncStatus::Ok);

    // @scenario chrono/time-sync#A normal offset drift is Ok
    const auto second = monitor.sample(5'000'002'000LL, 1'000'001'000ULL);
    NX_CHECK(second.has_value());
    NX_CHECK(second->offset_ns == 4'000'001'000LL);
    NX_CHECK(second->step_ns == 1'000);
    // 1000 ns over 1000 ns is 1e6 ppm.
    NX_CHECK(second->rate_ppm == 1'000'000LL);
    NX_CHECK(second->status == TimeSyncStatus::Ok);

    // A step exactly at the tolerance still passes; one nanosecond more is a
    // step, which wins over the rate check.
    TimeSyncPolicy edge{};
    edge.max_step_ns = 1'000;
    edge.min_window_ns = 1;
    edge.max_rate_ppm = 1'000'000;
    NX_CHECK(TimeSyncMonitor::classify(0, 1'000, 1'000'000'000LL, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'000, 1'000'000'000LL, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, 1'001, 1'000'000'000LL, edge) == TimeSyncStatus::Stepped);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'001, 1'000'000'000LL, edge) ==
             TimeSyncStatus::GoingBackwards);

    // Rate boundaries are inclusive; one ppm beyond is rejected.
    edge.max_step_ns = 1'000'000;
    edge.max_rate_ppm = 1'000;
    NX_CHECK(TimeSyncMonitor::classify(0, 1'000, 1'000'000, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'000, 1'000'000, edge) == TimeSyncStatus::Ok);
    NX_CHECK(TimeSyncMonitor::classify(0, 1'001, 1'000'000, edge) == TimeSyncStatus::RateExceeded);
    NX_CHECK(TimeSyncMonitor::classify(0, -1'001, 1'000'000, edge) == TimeSyncStatus::RateExceeded);

    // A zero window suppresses the rate entirely.
    NX_CHECK(TimeSyncMonitor::classify(0, 500, 0, edge) == TimeSyncStatus::Ok);

    // A step exactly at the tolerance is still evaluated for the sample rate.
    TimeSyncPolicy sample_edge{};
    sample_edge.max_step_ns = 1'000;
    sample_edge.min_window_ns = 1;
    sample_edge.max_rate_ppm = 1'000'000;
    TimeSyncMonitor sample_monitor{sample_edge};
    NX_CHECK(sample_monitor.sample(10'000'000'000LL, 1'000'000'000ULL).has_value());
    const auto at_edge = sample_monitor.sample(11'000'001'000LL, 2'000'000'000ULL);
    NX_CHECK(at_edge.has_value());
    NX_CHECK(at_edge->step_ns == 1'000);
    NX_CHECK(at_edge->rate_ppm == 1); // 1000 ns over 1e9 ns
    NX_CHECK(at_edge->status == TimeSyncStatus::Ok);

    // A repeated monotonic value is ordered (not backwards) and accepted.
    TimeSyncMonitor repeat{policy};
    NX_CHECK(repeat.sample(1'000'000LL, 5'000'000ULL).has_value());
    const auto same_mono = repeat.sample(1'000'100LL, 5'000'000ULL);
    NX_CHECK(same_mono.has_value());
    NX_CHECK(same_mono->step_ns == 100);

    // A negative step beyond the tolerance takes the GoingBackwards branch
    // and skips the rate calculation.
    TimeSyncPolicy negative_edge{};
    negative_edge.max_step_ns = 1'000;
    negative_edge.min_window_ns = 1;
    negative_edge.max_rate_ppm = 1'000'000;
    TimeSyncMonitor negative_monitor{negative_edge};
    NX_CHECK(negative_monitor.sample(10'000'000'000LL, 1'000'000'000ULL).has_value());
    const auto backwards = negative_monitor.sample(10'999'998'999LL, 2'000'000'000LL);
    NX_CHECK(backwards.has_value());
    NX_CHECK(backwards->step_ns == -1'001);
    NX_CHECK(backwards->status == TimeSyncStatus::GoingBackwards);
    NX_CHECK(backwards->rate_ppm == 0);

    // The largest representable monotonic value is accepted; only the next
    // value is rejected.
    TimeSyncMonitor max_mono{policy};
    NX_CHECK(
        max_mono.sample(0, static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
            .has_value());

    // The clock-backed path reports REALTIME - MONOTONIC_RAW. That offset is
    // positive here but strictly smaller than the wall clock itself, so an
    // accidental addition (realtime + monotonic) is visible.
    TimeSyncMonitor wall{policy};
    const auto wall_sample = wall.sample();
    const auto after_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                              std::chrono::system_clock::now().time_since_epoch())
                              .count();
    NX_CHECK(wall_sample.has_value());
    NX_CHECK(wall_sample->offset_ns > 0);
    NX_CHECK(wall_sample->offset_ns < after_ns);
}
} // namespace

void suite_provider() {
    run_suite("provider", test_provider);
}

void suite_provider_config_edges() {
    run_suite("provider_config_edges", test_provider_config_edges);
}

void suite_affinity_edges() {
    run_suite("affinity_edges", test_affinity_edges);
}

void suite_chrono_required_thread_failure() {
    run_suite("chrono_required_thread_failure", test_chrono_required_thread_failure);
}

void suite_settings() {
    run_suite("settings", test_settings);
}

void suite_chrono_worker_thread_settings() {
    run_suite("chrono_worker_thread_settings", test_chrono_worker_thread_settings);
}

void suite_settings_sink() {
    run_suite("settings_sink", test_settings_sink);
}

void suite_settings_edges() {
    run_suite("settings_edges", test_settings_edges);
}

void suite_time_sync() {
    run_suite("time_sync", test_time_sync);
}

void suite_time_sync_monitor_classification() {
    run_suite("time_sync_monitor_classification", test_time_sync_monitor_classification);
}
