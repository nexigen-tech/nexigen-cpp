// nexigen::logging — anti-spam configuration, sink policy, storm bounds, and
// producer counter tests (change wire-logging-suppression).
#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <nexigen/logging/com_logger.hpp>

#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include <nexigen/logging/producer.hpp>

#define NX_CHECK_EQ(actual, expected) NX_CHECK((actual) == (expected))

namespace {

using ProducerMax = nexigen::logging::detail::Producer<65536, 128, 8, CountingMeter>;

/// @brief Read one counter value.
/// @param counter Counter slot.
/// @return Relaxed snapshot.
std::uint64_t value(const CountingMeter::Counter& counter) noexcept {
    return counter.value.load(std::memory_order_relaxed);
}

// --- config surface ----------------------------------------------------------

void test_config_surface() {
    ConsoleLogDraft console{};
    NX_CHECK(!console.policy.spam_protection.enable_repeat_suppression);
    console.policy.spam_protection.enable_repeat_suppression = true;
    console.policy.spam_protection.repeat_suppression_window_ms = 7U;
    nlohmann::json console_json;
    to_json(console_json, console);
    ConsoleLogDraft console_back{};
    from_json(console_json, console_back);
    NX_CHECK(console_back.policy.spam_protection.enable_repeat_suppression);
    NX_CHECK(console_back.policy.spam_protection.repeat_suppression_window_ms == 7U);
    NX_CHECK(std::format("{}", console) == console.to_string());
    NX_CHECK(console.to_string().find("spam_protection") != std::string::npos);

    FileLogDraft file{};
    NX_CHECK(!file.policy.spam_protection.enable_repeat_suppression);
    file.policy.spam_protection.enable_repeat_suppression = true;
    file.policy.spam_protection.max_messages_per_sec_per_shard = 13U;
    nlohmann::json file_json;
    to_json(file_json, file);
    FileLogDraft file_back{};
    from_json(file_json, file_back);
    NX_CHECK(file_back.policy.spam_protection.enable_repeat_suppression);
    NX_CHECK(file_back.policy.spam_protection.max_messages_per_sec_per_shard == 13U);
    NX_CHECK(std::format("{}", file) == file.to_string());
    NX_CHECK(file.to_string().find("spam_protection") != std::string::npos);

    ComLogDraft ice{};
    NX_CHECK(!ice.policy.spam_protection.enable_repeat_suppression);
    ice.policy.spam_protection.bypass_min_level = LogLevel::Fatal;
    ice.policy.spam_protection.repeat_suppression_window_ms = 11U;
    nlohmann::json ice_json;
    to_json(ice_json, ice);
    ComLogDraft ice_back{};
    from_json(ice_json, ice_back);
    NX_CHECK(ice_back.policy.spam_protection.repeat_suppression_window_ms == 11U);
    NX_CHECK(std::format("{}", ice) == ice.to_string());
    NX_CHECK(ice.to_string().find("spam_protection") != std::string::npos);
}

// --- sink policy application -------------------------------------------------

void test_console_applies_policy() {
    using Logger = ConsoleLogger<128, 128, 32, CountingMeter>;
    CountingMeter meter{};
    Logger logger{};
    ConsoleLogDraft cfg{};
    cfg.policy.initial_level = LogLevel::Info;
    cfg.policy.spam_protection.enable_repeat_suppression = true;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0; // isolate repeat suppression
    NX_CHECK(logger.initialize(cfg, &meter).has_value());
    for (int i = 0; i < 10; ++i) {
        logger.info("suppressed console line");
    }
    logger.info("different console line");
    NX_CHECK(logger.flush().has_value());
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{9});
    // @scenario logging/console-logger#Console logger applies the configured policy
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{2});
    NX_CHECK_EQ(value(meter.rate_limited), std::uint64_t{0});
}

void test_file_applies_policy() {
    using Logger = FileLogger<4096, 128, 32, CountingMeter>;
    alignas(64) static char base[512];
    static const bool initialized = [] {
        std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-suppression-%d", ::getpid());
        reset_path(base); // a recycled PID must not seed this run with stale files
        return true;
    }();
    (void)initialized;
    CountingMeter meter{};
    static Logger logger{}; // large shard storage: BSS, not the test stack
    FileLogDraft cfg{};
    cfg.base_dir = base;
    cfg.file_name = "suppression.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.initial_level = LogLevel::Info;
    cfg.policy.spam_protection.enable_repeat_suppression = true;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg, &meter).has_value());
    for (int i = 0; i < 10; ++i) {
        logger.info("suppressed file line");
    }
    logger.info("different file line");
    NX_CHECK(logger.flush().has_value());
    // @scenario logging/file-logger#File logger applies the configured policy
    // @scenario logging/spam-protection#Suppressed repeats accumulate in the counter
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{9});
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{2});

    std::ifstream stream(std::string(base) + "/suppression.jsonl");
    const std::string content((std::istreambuf_iterator<char>(stream)),
                              std::istreambuf_iterator<char>());
    const std::size_t summary = content.find("[SUPPRESSED] Last message repeated 10 times");
    const std::size_t replacement = content.find("different file line");
    // @scenario logging/spam-protection#Suppressed summary is emitted on transition
    NX_CHECK(summary != std::string::npos);
    NX_CHECK(replacement != std::string::npos);
    NX_CHECK(summary < replacement);
}

// --- token bucket and bypass -------------------------------------------------

void test_token_bucket_counts_and_fatal_passes() {
    nexigen::logging::detail::Producer<128, 128, 1, CountingMeter> producer{};
    CountingMeter meter{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);
    producer.set_spam_protection_config(
        nexigen::test_support::spam_config(false, 1000U, 2U, LogLevel::Fatal));
    const std::size_t arena_before = g_alloc_used;
    producer.emit(LogLevel::Info, "one");
    producer.emit(LogLevel::Info, "two");
    producer.emit(LogLevel::Info, "three");
    // @scenario logging/spam-protection#Messages at or above bypass_min_level always pass
    producer.emit(LogLevel::Fatal, "critical");
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{3});
    NX_CHECK_EQ(value(meter.suppressed_rate), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.rate_limited), std::uint64_t{0});
}

void test_throttle_and_spam_are_independent() {
    using Producer = nexigen::logging::detail::Producer<64, 128, 1, CountingMeter>;
    {
        Producer producer{};
        CountingMeter meter{};
        NX_CHECK(producer.bind_meter(&meter).has_value());
        NX_CHECK(producer.initialize().has_value());
        producer.set_level(LogLevel::Info);
        producer.configure_throttle(
            nexigen::test_support::throttle_config(true, 1U, 1'000'000'000ULL));
        SpamProtectionConfig open{};
        open = open.with_max_messages_per_sec_per_shard(0);
        producer.set_spam_protection_config(open);
        producer.emit(LogLevel::Info, "throttle one");
        producer.emit(LogLevel::Info, "throttle two");
        NX_CHECK_EQ(value(meter.accepted), std::uint64_t{1});
        NX_CHECK_EQ(value(meter.rate_limited), std::uint64_t{1});
        NX_CHECK_EQ(value(meter.suppressed_rate), std::uint64_t{0});
    }
    {
        Producer producer{};
        CountingMeter meter{};
        NX_CHECK(producer.bind_meter(&meter).has_value());
        NX_CHECK(producer.initialize().has_value());
        producer.set_level(LogLevel::Info);
        SpamProtectionConfig quota{};
        quota = quota.with_max_messages_per_sec_per_shard(1U);
        producer.set_spam_protection_config(quota);
        producer.emit(LogLevel::Info, "spam one");
        producer.emit(LogLevel::Info, "spam two");
        NX_CHECK_EQ(value(meter.accepted), std::uint64_t{1});
        NX_CHECK_EQ(value(meter.rate_limited), std::uint64_t{0});
        NX_CHECK_EQ(value(meter.suppressed_rate), std::uint64_t{1});
    }
}

// --- storm bounds ------------------------------------------------------------

void test_storm_repeat_off_accepts_all() {
    nexigen::logging::detail::Producer<16384, 128, 1, CountingMeter> producer{};
    CountingMeter meter{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);
    SpamProtectionConfig policy{};
    policy = policy.with_max_messages_per_sec_per_shard(0);
    producer.set_spam_protection_config(policy);
    const std::size_t arena_before = g_alloc_used;
    // @scenario logging/spam-protection#Disabled repeat suppression keeps every message
    for (int i = 0; i < 10'000; ++i) {
        producer.emit(LogLevel::Info, "repeat me");
    }
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{10'000});
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{0});
    NX_CHECK_EQ(producer.dropped().total(), std::uint64_t{0});
    std::printf("storm repeat_off: accepted=%llu suppressed_repeat=%llu suppressed_rate=%llu "
                "dropped=%llu\n",
                static_cast<unsigned long long>(value(meter.accepted)),
                static_cast<unsigned long long>(value(meter.suppressed_repeat)),
                static_cast<unsigned long long>(value(meter.suppressed_rate)),
                static_cast<unsigned long long>(producer.dropped().total()));
}

void test_storm_repeat_on_collapses() {
    nexigen::logging::detail::Producer<16384, 128, 1, CountingMeter> producer{};
    CountingMeter meter{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);
    SpamProtectionConfig policy{};
    policy = policy.with_enable_repeat_suppression(true);
    policy = policy.with_max_messages_per_sec_per_shard(0);
    producer.set_spam_protection_config(policy);
    const std::size_t arena_before = g_alloc_used;
    // @scenario logging/spam-protection#Identical consecutive messages are collapsed
    for (int i = 0; i < 10'000; ++i) {
        producer.emit(LogLevel::Info, "repeat me");
    }
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{9'999});
    NX_CHECK_EQ(producer.ring_size(), std::size_t{1});
    std::printf("storm repeat_on: accepted=%llu suppressed_repeat=%llu suppressed_rate=%llu "
                "ring=%zu\n",
                static_cast<unsigned long long>(value(meter.accepted)),
                static_cast<unsigned long long>(value(meter.suppressed_repeat)),
                static_cast<unsigned long long>(value(meter.suppressed_rate)),
                producer.ring_size());
}

void test_storm_bounded_ring() {
    nexigen::logging::detail::Producer<8, 128, 1, CountingMeter> producer{};
    CountingMeter meter{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);
    SpamProtectionConfig policy{};
    policy = policy.with_max_messages_per_sec_per_shard(0);
    producer.set_spam_protection_config(policy);
    const std::size_t arena_before = g_alloc_used;
    for (int i = 0; i < 10'000; ++i) {
        producer.emit(LogLevel::Info, "bounded");
    }
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(producer.ring_size() <= 8U);
    NX_CHECK_EQ(value(meter.accepted) + producer.dropped().total(), std::uint64_t{10'000});
    NX_CHECK_EQ(value(meter.buffer_full), producer.dropped().buffer_full);
    std::printf("storm bounded: accepted=%llu dropped=%llu ring=%zu\n",
                static_cast<unsigned long long>(value(meter.accepted)),
                static_cast<unsigned long long>(producer.dropped().total()), producer.ring_size());
}

// --- late binding and multi-producer ----------------------------------------

void test_late_binding_counts_only_after_publish() {
    nexigen::logging::detail::Producer<64, 128, 1, CountingMeter> producer{};
    CountingMeter meter{};
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);
    producer.emit(LogLevel::Info, "before one");
    producer.emit(LogLevel::Info, "before two");
    NX_CHECK(producer.bind_meter(&meter).has_value());
    producer.emit(LogLevel::Info, "after one");
    producer.emit(LogLevel::Info, "after two");
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{2});
}

void test_multi_producer_counts_without_race() {
    using Logger = FileLogger<65536, 128, 8, CountingMeter>;
    alignas(64) static char base[512];
    static const bool initialized = [] {
        std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-mp-%d", ::getpid());
        reset_path(base); // a recycled PID must not seed this run with stale files
        return true;
    }();
    (void)initialized;
    CountingMeter meter{};
    static Logger logger{}; // large shard storage: BSS, not the test stack
    FileLogDraft cfg{};
    cfg.base_dir = base;
    cfg.file_name = "multi.jsonl";
    cfg.policy.initial_level = LogLevel::Info;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg, &meter).has_value());

    constexpr int kThreads = 8;
    constexpr int kPerThread = 2'000;
    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([t] {
            for (int i = 0; i < kPerThread; ++i) {
                logger.info("multi {} {}", t, i);
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    NX_CHECK(logger.flush().has_value());
    // @scenario logging/multi-producer#Multi-threaded producers count without a race
    NX_CHECK_EQ(value(meter.accepted),
                static_cast<std::uint64_t>(kThreads) * static_cast<std::uint64_t>(kPerThread));
}

/// @brief Reused slots must not inherit the previous owner's repeat state.
void test_slot_reuse_resets_spam_state() {
    using Producer = nexigen::logging::detail::Producer<64, 128, 1, CountingMeter>;
    Producer producer{};
    CountingMeter meter{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);
    producer.set_spam_protection_config(
        nexigen::test_support::spam_config(true, 1000U, 0U, LogLevel::Fatal));

    std::jthread first([&] {
        for (int i = 0; i < 5; ++i) {
            producer.emit(LogLevel::Info, "same adopted line");
        }
    });
    first.join();
    LogRecord<128> rec{};
    while (producer.pop(rec)) {}
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{4});

    std::jthread second([&] { producer.emit(LogLevel::Info, "same adopted line"); });
    second.join();
    while (producer.pop(rec)) {}
    // @scenario logging/multi-producer#New owner is not suppressed by the previous owner's repeats
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{2});
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{4});
}

void test_suppression_counters_are_separate() {
    using Producer = nexigen::logging::detail::Producer<8, 127, 1, CountingMeter>;
    Producer producer{};
    CountingMeter meter{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);
    SpamProtectionConfig cfg{};
    cfg = cfg.with_enable_repeat_suppression(true);
    cfg = cfg.with_repeat_suppression_window_ms(1000U);
    cfg = cfg.with_max_messages_per_sec_per_shard(3U);
    cfg = cfg.with_bypass_min_level(LogLevel::Fatal);
    producer.set_spam_protection_config(cfg);
    for (int i = 0; i < 4; ++i) {
        producer.emit(LogLevel::Info, "same suppression message");
    }

    // @scenario logging/multi-producer#Suppression causes have their own counters
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{2});
    NX_CHECK_EQ(value(meter.suppressed_rate), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.rate_limited), std::uint64_t{0});
    NX_CHECK_EQ(value(meter.buffer_full), std::uint64_t{0});
    NX_CHECK_EQ(value(meter.slot_exhausted), std::uint64_t{0});
    NX_CHECK_EQ(producer.dropped().rate_limited, std::uint64_t{0});
    NX_CHECK_EQ(producer.dropped().buffer_full, std::uint64_t{0});
    NX_CHECK_EQ(producer.dropped().slot_exhausted, std::uint64_t{0});
}

/// Default FileLogDraft carries the default anti-spam policy and no throttle.
void test_default_file_config_anti_spam_policy() {
    const FileLogDraft cfg{};
    const SpamProtectionConfig defaults{};
    // @scenario logging/file-logger#Default file config uses the default anti-spam policy
    NX_CHECK(cfg.policy.spam_protection.enable_repeat_suppression ==
             defaults.enable_repeat_suppression());
    NX_CHECK(cfg.policy.spam_protection.repeat_suppression_window_ms ==
             defaults.repeat_suppression_window_ms());
    NX_CHECK(cfg.policy.spam_protection.max_messages_per_sec_per_shard ==
             defaults.max_messages_per_sec_per_shard());
    NX_CHECK(cfg.policy.spam_protection.bypass_min_level == defaults.bypass_min_level());
    NX_CHECK(defaults.enable_repeat_suppression() == false);
    NX_CHECK(defaults.repeat_suppression_window_ms() == 1000U);
    NX_CHECK(defaults.max_messages_per_sec_per_shard() == 100000U);
    NX_CHECK(defaults.bypass_min_level() == LogLevel::Fatal);
    NX_CHECK(!cfg.throttle.enabled);
}

/// A file config with both throttle and anti-spam enabled keeps each rejection
/// on its own counter path.
void test_file_throttle_and_spam_are_independent() {
    using Logger = FileLogger<2048, 128, 32, CountingMeter>;
    const std::string base = fresh_path("file-throttle-spam");
    CountingMeter meter{};
    static Logger logger{};
    FileLogDraft cfg{};
    cfg.base_dir = base;
    cfg.file_name = "independent.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.initial_level = LogLevel::Info;
    cfg.throttle = nexigen::test_support::throttle_config(true, 5ULL, 1'000'000'000ULL);
    cfg.policy.spam_protection.enable_repeat_suppression = true;
    cfg.policy.spam_protection.repeat_suppression_window_ms = 1000U;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 4U;
    cfg.policy.spam_protection.bypass_min_level = LogLevel::Fatal;
    NX_CHECK(logger.initialize(cfg, &meter).has_value());
    for (int i = 0; i < 2; ++i) {
        logger.info("duplicate");
    }
    logger.info("rate slot one");
    logger.info("rate slot two");
    logger.info("rate slot three");   // token bucket exhausted (4 accepted checks)
    logger.info("window over limit"); // window throttle exhausted (5 tokens used)
    NX_CHECK(logger.flush().has_value());

    // @scenario logging/file-logger#Anti-spam and throttle stay independent
    NX_CHECK_EQ(value(meter.accepted), std::uint64_t{3});
    NX_CHECK_EQ(value(meter.rate_limited), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.suppressed_rate), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.suppressed_repeat), std::uint64_t{1});
    NX_CHECK_EQ(value(meter.buffer_full), std::uint64_t{0});
    const DroppedStats dropped = logger.dropped();
    NX_CHECK(dropped.rate_limited == 1U);
    NX_CHECK(dropped.throttled == 1U);
    NX_CHECK(dropped.buffer_full == 0U);
    NX_CHECK(dropped.slot_exhausted == 0U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

} // namespace

void suite_suppression() {
    test_config_surface();
    test_console_applies_policy();
    test_file_applies_policy();
    test_token_bucket_counts_and_fatal_passes();
    test_throttle_and_spam_are_independent();
    test_storm_repeat_off_accepts_all();
    test_storm_repeat_on_collapses();
    test_storm_bounded_ring();
    test_late_binding_counts_only_after_publish();
    test_multi_producer_counts_without_race();
    test_slot_reuse_resets_spam_state();
    test_suppression_counters_are_separate();
    test_default_file_config_anti_spam_policy();
    test_file_throttle_and_spam_are_independent();
}
