// nexigen::logging — meter counters on the producer path.
#include <cstdio>
#include "../support/logging_config_drafts.hpp"
#include <string>
#include <string_view>
#include <thread>

#include "logging_test_support.hpp"

#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/throttle_config.hpp>
#include <nexigen/logging/producer.hpp>

namespace {

struct FakeMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter accepted{};
    Counter rate_limited{};
    Counter buffer_full{};
    Counter slot_exhausted{};
    Counter suppressed_repeat{};
    Counter suppressed_rate{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "accepted") return &accepted;
        if (name == "dropped.rate_limited") return &rate_limited;
        if (name == "dropped.buffer_full") return &buffer_full;
        if (name == "dropped.slot_exhausted") return &slot_exhausted;
        if (name == "suppressed_repeat_total") return &suppressed_repeat;
        if (name == "suppressed_rate_total") return &suppressed_rate;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<FakeMeter>);

/// @brief Meter that fails creation of one required producer counter.
struct FailingMeter {
    struct Counter {
        void add(std::uint64_t) noexcept {}
        void inc() noexcept {}
    };

    Counter counter{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "dropped.slot_exhausted") {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
        return &counter;
    }
};

static_assert(nexigen::core::concepts::MeterLike<FailingMeter>);

} // namespace

void test_logger_counters_body() {
    using nexigen::core::LogLevel;
    using Producer = nexigen::logging::detail::Producer<1, 128, 1, FakeMeter>;

    FakeMeter meter{};
    Producer producer{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(LogLevel::Info);

    producer.emit(LogLevel::Info, "first");
    producer.emit(LogLevel::Info, "second");

    const auto dropped = producer.dropped();
    NX_CHECK(dropped.buffer_full == 1U);
    // @scenario logging/multi-producer#Accepted record increments the counter
    NX_CHECK(meter.accepted.value == 1U);
    NX_CHECK(meter.buffer_full.value == 1U);
    NX_CHECK(meter.buffer_full.value == dropped.buffer_full);

    // Token-bucket throttled drops advance both the pending/cumulative
    // snapshot cells and the meter counter.
    using ThrottleProducer = nexigen::logging::detail::Producer<4, 128, 1, FakeMeter>;
    FakeMeter meter2{};
    ThrottleProducer throttled{};
    NX_CHECK(throttled.bind_meter(&meter2).has_value());
    NX_CHECK(throttled.initialize().has_value());
    throttled.set_level(LogLevel::Info);
    throttled.set_spam_protection_config(
        nexigen::test_support::spam_config(false, 1000U, 1U, nexigen::core::LogLevel::Fatal));
    throttled.emit(LogLevel::Info, "one");
    throttled.emit(LogLevel::Info, "two");
    throttled.emit(LogLevel::Info, "three");
    NX_CHECK(throttled.dropped().throttled == 2U);
    NX_CHECK(throttled.pending_dropped().throttled == 2U);
    NX_CHECK(meter2.suppressed_rate.value == 2U);
    NX_CHECK(meter2.accepted.value == 1U);
}

void test_logger_counters_throttled_three() {
    using Producer = nexigen::logging::detail::Producer<4, 127, 1, CountingMeter>;
    CountingMeter meter{};
    Producer producer{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(nexigen::core::LogLevel::Info);
    producer.set_spam_protection_config(
        nexigen::test_support::spam_config(false, 1000U, 1U, nexigen::core::LogLevel::Fatal));
    for (int i = 0; i < 4; ++i) {
        producer.emit(nexigen::core::LogLevel::Info, "tick {}", i);
    }

    // @scenario logging/multi-producer#Throttled drops are a separate audited cause
    // @scenario logging/spam-protection#Throttled records are counted
    NX_CHECK(producer.dropped().throttled == 3U);
    NX_CHECK(producer.pending_dropped().throttled == 3U);
    NX_CHECK(producer.dropped().rate_limited == 0U);
    NX_CHECK(meter.suppressed_rate.value.load(std::memory_order_relaxed) == 3U);
    NX_CHECK(meter.rate_limited.value.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) == 1U);
}

void test_logger_counters_each_drop_cause() {
    using Producer = nexigen::logging::detail::Producer<1, 126, 1, CountingMeter>;
    CountingMeter meter{};
    Producer producer{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(nexigen::core::LogLevel::Info);
    producer.configure_throttle(
        nexigen::test_support::throttle_config(true, 1ULL, 10'000'000'000ULL));
    producer.emit(nexigen::core::LogLevel::Info, "accepted");
    NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) == 1U);

    producer.emit(nexigen::core::LogLevel::Info, "rate limited");
    NX_CHECK(meter.rate_limited.value.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(meter.buffer_full.value.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(meter.slot_exhausted.value.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(meter.suppressed_rate.value.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(meter.suppressed_repeat.value.load(std::memory_order_relaxed) == 0U);

    producer.configure_throttle(ThrottleConfig{});
    producer.emit(nexigen::core::LogLevel::Info, "buffer full");
    NX_CHECK(meter.buffer_full.value.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(meter.rate_limited.value.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(meter.slot_exhausted.value.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) == 1U);

    std::thread overflow([&] { producer.emit(nexigen::core::LogLevel::Info, "slot exhausted"); });
    overflow.join();

    // @scenario logging/multi-producer#Each drop cause has its own counter
    NX_CHECK(meter.slot_exhausted.value.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(meter.buffer_full.value.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(meter.rate_limited.value.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(meter.suppressed_rate.value.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(meter.suppressed_repeat.value.load(std::memory_order_relaxed) == 0U);
}

void test_logger_counters_snapshot_agreement() {
    using Producer = nexigen::logging::detail::Producer<1, 125, 1, CountingMeter>;
    CountingMeter meter{};
    Producer producer{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(nexigen::core::LogLevel::Info);
    producer.configure_throttle(
        nexigen::test_support::throttle_config(true, 2ULL, 10'000'000'000ULL));
    producer.set_spam_protection_config(
        nexigen::test_support::spam_config(false, 1000U, 1U, nexigen::core::LogLevel::Fatal));
    for (int i = 0; i < 3; ++i) {
        producer.emit(nexigen::core::LogLevel::Info, "cause {}", i);
    }
    producer.configure_throttle(ThrottleConfig{});
    SpamProtectionConfig open{};
    open = open.with_max_messages_per_sec_per_shard(0U);
    producer.set_spam_protection_config(open);
    producer.emit(nexigen::core::LogLevel::Info, "ring full");
    std::thread overflow([&] { producer.emit(nexigen::core::LogLevel::Info, "no slot"); });
    overflow.join();
    const DroppedStats dropped = producer.dropped();

    // @scenario logging/multi-producer#Snapshot and counters agree
    NX_CHECK(dropped.rate_limited == meter.rate_limited.value.load(std::memory_order_relaxed));
    NX_CHECK(dropped.rate_limited == 1U);
    NX_CHECK(dropped.buffer_full == meter.buffer_full.value.load(std::memory_order_relaxed));
    NX_CHECK(dropped.buffer_full == 1U);
    NX_CHECK(dropped.slot_exhausted == meter.slot_exhausted.value.load(std::memory_order_relaxed));
    NX_CHECK(dropped.slot_exhausted == 1U);
    NX_CHECK(dropped.throttled == meter.suppressed_rate.value.load(std::memory_order_relaxed));
    NX_CHECK(dropped.throttled == 1U);
    NX_CHECK(meter.accepted.value.load(std::memory_order_relaxed) == 1U);
}

void test_logger_counters_throttled_summary() {
    using Producer = nexigen::logging::detail::Producer<8, 127, 1, CountingMeter>;
    static Producer producer{};
    CountingMeter meter{};
    NX_CHECK(producer.bind_meter(&meter).has_value());
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(nexigen::core::LogLevel::Info);
    producer.set_spam_protection_config(
        nexigen::test_support::spam_config(false, 1000U, 1U, nexigen::core::LogLevel::Fatal));
    for (int i = 0; i < 4; ++i) {
        producer.emit(nexigen::core::LogLevel::Info, "throttled summary {}", i);
    }
    char arena[4096]{};
    detail::AsyncWorker<Producer, LinesSink<LogRecord<127>>> worker{};
    NX_CHECK(
        worker.start(producer, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
    for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.writer_started());
    NX_CHECK(worker.flush().has_value());
    const LinesSink<LogRecord<127>> probe(arena, sizeof arena);
    // @scenario logging/logger-concept#Throttled drops are auditable
    NX_CHECK(producer.dropped().throttled == 3U);
    NX_CHECK(meter.suppressed_rate.value.load(std::memory_order_relaxed) == 3U);
    NX_CHECK(probe.find("throttled: 3"));
    NX_CHECK(producer.pending_dropped().throttled == 0U);
    NX_CHECK(producer.dropped().throttled == 3U);
    worker.stop();
}

void test_logger_counters_creation_failure() {
    using Logger = ConsoleLogger<64, 128, 32, FailingMeter>;
    FailingMeter meter{};
    Logger logger{};
    ConsoleLogDraft cfg{};
    cfg.policy.initial_level = nexigen::core::LogLevel::Info;
    const core::Status status = logger.initialize(cfg, &meter);

    // @scenario logging/multi-producer#Counter creation failure fails initialization
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == nexigen::core::ErrorCode::SystemError);
    NX_CHECK(!logger.writer_started());
    const core::Status flushed = logger.flush();
    NX_CHECK(!flushed.has_value());
    NX_CHECK(flushed.error() == nexigen::core::ErrorCode::NotInitialized);
}

void suite_logger_counters() {
    run_suite("logger_counters", test_logger_counters_body);
    run_suite("logger_counters_throttled_three", test_logger_counters_throttled_three);
    run_suite("logger_counters_each_drop_cause", test_logger_counters_each_drop_cause);
    run_suite("logger_counters_snapshot_agreement", test_logger_counters_snapshot_agreement);
    run_suite("logger_counters_throttled_summary", test_logger_counters_throttled_summary);
    run_suite("logger_counters_creation_failure", test_logger_counters_creation_failure);
}
