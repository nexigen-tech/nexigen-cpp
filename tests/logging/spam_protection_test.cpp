// Split from logging_test.cpp: nexigen::logging spam protection.

#include "logging_test_support.hpp"

namespace {

// --- spam_protection suite (change rework-logging-hot-path-engine, task 5.3 /
// spec logging/spam-protection): repeat suppression, token bucket, bypass.
void test_spam_protection() {
    // Repeat suppression: identical messages collapsed.
    {
        detail::SpamProtection sp{
            nexigen::test_support::spam_config(true, 1000U, 100000U, LogLevel::Fatal)};
        detail::SpamShardState st{};
        const std::uint64_t h1 = detail::message_hash("f.cpp", 1, "msg", nullptr, 0);
        const std::uint64_t h2 = detail::message_hash("f.cpp", 2, "other", nullptr, 0);
        NX_CHECK(sp.check_repeat(st, h1, 1000));  // first: pass
        NX_CHECK(!sp.check_repeat(st, h1, 2000)); // duplicate: suppress
        NX_CHECK(!sp.check_repeat(st, h1, 3000)); // duplicate: suppress
        NX_CHECK(sp.check_repeat(st, h2, 4000));  // different: pass
    }

    // Repeat suppression disabled: all pass.
    {
        detail::SpamProtection sp{
            nexigen::test_support::spam_config(false, 1000U, 100000U, LogLevel::Fatal)};
        detail::SpamShardState st{};
        const std::uint64_t h = detail::message_hash("f.cpp", 1, "msg", nullptr, 0);
        // @scenario logging/logger-options#Repeat suppression is opt-in
        for (int i = 0; i < 10; ++i) {
            NX_CHECK(sp.check_repeat(st, h, static_cast<std::uint64_t>(i)));
        }
    }

    // Token bucket: messages below bypass_min_level throttled at quota.
    {
        SpamProtectionConfig cfg{};
        cfg = cfg.with_max_messages_per_sec_per_shard(3);
        cfg = cfg.with_bypass_min_level(LogLevel::Fatal);
        detail::SpamProtection sp{cfg};
        detail::SpamShardState st{};
        // 3 messages pass (Info < Critical).
        for (int i = 0; i < 3; ++i) {
            NX_CHECK(sp.check_rate_limit(st, LogLevel::Info, 1000));
        }
        // 4th is throttled.
        NX_CHECK(!sp.check_rate_limit(st, LogLevel::Info, 1000));
        NX_CHECK(st.throttled_count.load() == 1);
        // bypass_min_level always passes.
        NX_CHECK(sp.check_rate_limit(st, LogLevel::Fatal, 1000));
    }

    // No limit (0): all pass.
    {
        SpamProtectionConfig cfg{};
        cfg = cfg.with_max_messages_per_sec_per_shard(0);
        detail::SpamProtection sp{cfg};
        detail::SpamShardState st{};
        for (int i = 0; i < 100; ++i) {
            NX_CHECK(sp.check_rate_limit(st, LogLevel::Info, 1000));
        }
    }

    // Runtime reconfiguration: set_config changes quotas.
    {
        SpamProtectionConfig cfg{};
        cfg = cfg.with_max_messages_per_sec_per_shard(100000);
        detail::SpamProtection sp{cfg};
        detail::SpamShardState st{};
        NX_CHECK(sp.check_rate_limit(st, LogLevel::Info, 1000)); // 1 token used
        // Tighten quota to 1: tokens_used is already 1, so next call throttles.
        cfg = cfg.with_max_messages_per_sec_per_shard(1);
        sp.set_config(cfg);
        NX_CHECK(!sp.check_rate_limit(st, LogLevel::Info, 1000)); // throttled (tokens_used >= 1)
        // Reset window: new second, tokens reset.
        NX_CHECK(sp.check_rate_limit(st, LogLevel::Info, 2'000'000'000ULL));  // 1st in new window
        NX_CHECK(!sp.check_rate_limit(st, LogLevel::Info, 2'000'000'000ULL)); // 2nd throttled
    }

    // The token-bucket hot path is wait-free: an exhausted bucket check stays
    // allocation-free and completes a large loop in bounded time.
    // @scenario logging/spam-protection#Rate limiting is wait-free
    SpamProtectionConfig wait_cfg{};
    wait_cfg = wait_cfg.with_max_messages_per_sec_per_shard(1);
    detail::SpamProtection wait_sp{wait_cfg};
    detail::SpamShardState wait_st{};
    NX_CHECK(wait_sp.check_rate_limit(wait_st, LogLevel::Info, 1000));
    const std::size_t wait_arena = g_alloc_used;
    const std::size_t wait_heap = heap_in_use();
    const auto wait_start = std::chrono::steady_clock::now();
    for (int i = 0; i < 200'000; ++i) {
        static_cast<void>(wait_sp.check_rate_limit(wait_st, LogLevel::Info, 1000));
    }
    const auto wait_elapsed = std::chrono::steady_clock::now() - wait_start;
    NX_CHECK(g_alloc_used == wait_arena);
    NX_CHECK(heap_in_use() == wait_heap);
    NX_CHECK(wait_elapsed < std::chrono::seconds(2));

    std::printf("spam_protection: repeat suppression, token bucket, bypass, reconfig verified\n");
}

// --- spam-config race suite (change fix-p1-races-process-correctness, spec
// logging/spam-protection "Dynamic quota updates are race-free"): one thread
// reconfigures anti-spam quotas while three application threads emit through
// the real worker. The reconfiguration path is
// Producer::set_spam_protection_config → SpamProtection::set_config
// (per-field relaxed stores); producers load the same fields relaxed on
// every emit. TSan (task 3.4) is the verdict; these assertions only check
// the barrier-ordered visible end state.
char g_spam_race_arena[16384]{};

void test_spam_config_race() {
    using P = detail::Producer<4, 128, 4>;
    using RecordT = LogRecord<128>;
    P prod{};
    NX_CHECK(prod.initialize().has_value());

    detail::AsyncWorker<P, LinesSink<RecordT>> worker{};
    NX_CHECK(worker
                 .start(prod, nexigen::runtime::ThreadSpec{}, g_spam_race_arena,
                        sizeof g_spam_race_arena)
                 .has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());

    const SpamProtectionConfig quota_cfg =
        SpamProtectionConfig{}.with_max_messages_per_sec_per_shard(
            5); // tiny quota → throttle waves
    const SpamProtectionConfig open_cfg =
        SpamProtectionConfig{}.with_max_messages_per_sec_per_shard(0); // no limit

    // @scenario logging/spam-protection#No torn quota read
    // @scenario logging/spam-protection#Config change takes effect without stopping producers
    std::atomic<bool> stop_flag{false};
    std::jthread reconfigurer([&] {
        std::uint64_t flips = 0;
        while (!stop_flag.load(std::memory_order_relaxed)) {
            prod.set_spam_protection_config((flips & 1ULL) == 0ULL ? quota_cfg : open_cfg);
            ++flips;
            std::this_thread::yield();
        }
    });
    auto emitter = [](detail::Producer<4, 128, 4>& producer, std::int32_t lane,
                      std::atomic<bool>& stop) {
        // Wave pacing (2 records per 2 ms): the 16 KiB shared arena must keep
        // capacity for the late flush-time summaries, so a 150 ms run stays
        // inside the render budget while the tiny quota throttles the rest.
        for (int wave = 0; !stop.load(std::memory_order_relaxed); ++wave) {
            for (int i = 0; i < 2; ++i) {
                producer.emit(LogLevel::Info, "spam-race {} {}", static_cast<std::int64_t>(lane),
                              static_cast<std::int64_t>(wave * 2 + i));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    };
    std::jthread e0(emitter, std::ref(prod), 0, std::ref(stop_flag));
    std::jthread e1(emitter, std::ref(prod), 1, std::ref(stop_flag));
    std::jthread e2(emitter, std::ref(prod), 2, std::ref(stop_flag));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    stop_flag.store(true, std::memory_order_release);
    e0.join();
    e1.join();
    e2.join();
    reconfigurer.join();

    NX_CHECK(worker.flush().has_value()); // final barrier: drained + synced
    // Some first-window records were accepted under whichever quota was
    // published at the time, and the tiny quota made throttling pending —
    // both show up in the sink stream after the barrier.
    const LinesSink<RecordT> probe(g_spam_race_arena, sizeof g_spam_race_arena);
    NX_CHECK(probe.count("spam-race") >= 4);
    NX_CHECK(probe.find("throttled: "));

    std::printf("spam_config_race: reconfiguration vs concurrent emitters "
                "verified\n");
}

void test_throttled_survives_slot_adoption() {
    using RecordT = LogRecord<128>;
    static detail::Producer<4, 128, 1> prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    SpamProtectionConfig cfg{};
    cfg = cfg.with_max_messages_per_sec_per_shard(1);
    cfg = cfg.with_bypass_min_level(LogLevel::Fatal);
    prod.set_spam_protection_config(cfg);

    // Owner A: one accepted, one throttled, then exit and let the consumer
    // free the now-draining slot.
    std::jthread first([&] {
        prod.emit(LogLevel::Info, "adoption first");
        prod.emit(LogLevel::Info, "adoption throttled");
    });
    first.join();
    RecordT rec{};
    while (prod.pop(rec)) {}
    NX_CHECK(prod.pending_dropped().throttled == 1U);

    // Owner B adopts the same slot and logs once; the token window starts
    // clean, but the unreported throttled count must survive adoption.
    std::jthread second([&] { prod.emit(LogLevel::Info, "adoption second"); });
    second.join();
    while (prod.pop(rec)) {}
    // @scenario logging/multi-producer#Unreported throttled drops survive adoption
    // @scenario logging/spam-protection#Unreported throttled count survives slot adoption
    NX_CHECK(prod.pending_dropped().throttled == 1U);

    RecordT summary{};
    NX_CHECK(prod.synthesize_flush_summary(summary));
    NX_CHECK(
        std::string_view(summary.arg_payload_.data(), summary.arg_length).find("throttled: 1") !=
        std::string_view::npos);
    NX_CHECK(prod.pending_dropped().throttled == 0U);
    NX_CHECK(prod.dropped().throttled == 1U);
}

/// Producers observe whole old-or-new quota fields across concurrent
/// reconfiguration of both the limit and the bypass level; the documented
/// per-call mixture is tolerated and TSan must report no data race.
void test_spam_config_boundary_mixture() {
    using P = detail::Producer<8, 128, 2>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    const SpamProtectionConfig low =
        nexigen::test_support::spam_config(false, 1000U, 1U, LogLevel::Fatal);
    const SpamProtectionConfig high =
        nexigen::test_support::spam_config(false, 1000U, 1000U, LogLevel::Info);
    prod.set_spam_protection_config(low);

    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> emits{0};
    std::jthread reconfigurer([&] {
        while (!stop.load(std::memory_order_relaxed)) {
            prod.set_spam_protection_config(low);
            prod.set_spam_protection_config(high);
        }
    });
    std::jthread emitter([&] {
        while (!stop.load(std::memory_order_relaxed)) {
            prod.emit(LogLevel::Info, "boundary mixture");
            emits.fetch_add(1U, std::memory_order_relaxed);
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    stop.store(true, std::memory_order_release);
    reconfigurer.join();
    emitter.join();
    NX_CHECK(emits.load(std::memory_order_relaxed) > 0U);

    LogRecord<128> rec{};
    while (prod.pop(rec)) {}
    const std::uint64_t throttled_before = prod.dropped().throttled;
    prod.set_spam_protection_config(low);
    // @scenario logging/spam-protection#Boundary mixture of fields is tolerated
    prod.emit(LogLevel::Fatal, "fatal bypass");
    prod.emit(LogLevel::Info, "accepted first");
    prod.emit(LogLevel::Info, "throttled second");
    // @scenario logging/logger-options#Runtime reconfiguration never blocks producers
    NX_CHECK(prod.dropped().throttled == throttled_before + 1U);
}

} // namespace

void suite_spam_protection() {
    run_suite("spam_protection", test_spam_protection);
}

void suite_spam_config_race() {
    run_suite("spam_config_race", test_spam_config_race);
    run_suite("spam_config_boundary_mixture", test_spam_config_boundary_mixture);
}

void suite_throttled_slot_adoption() {
    run_suite("throttled_slot_adoption", test_throttled_survives_slot_adoption);
}
