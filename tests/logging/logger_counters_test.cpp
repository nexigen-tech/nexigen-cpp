// nexigen::logging — meter counters on the producer path.
#include <cstdio>
#include <string>
#include <string_view>
#include <thread>

#include "logging_test_support.hpp"

#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/throttle_config.hpp>
#include <nexigen/logging/detail/producer.hpp>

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
    throttled.set_spam_protection_config(SpamProtectionConfig{.enable_repeat_suppression = false,
                                                              .max_messages_per_sec_per_shard = 1});
    throttled.emit(LogLevel::Info, "one");
    throttled.emit(LogLevel::Info, "two");
    throttled.emit(LogLevel::Info, "three");
    NX_CHECK(throttled.dropped().throttled == 2U);
    NX_CHECK(throttled.pending_dropped().throttled == 2U);
    NX_CHECK(meter2.suppressed_rate.value == 2U);
    NX_CHECK(meter2.accepted.value == 1U);
}

void suite_logger_counters() {
    run_suite("logger_counters", test_logger_counters_body);
}
