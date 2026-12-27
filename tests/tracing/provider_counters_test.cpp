// nexigen::tracing — provider-owned meter counters.
#include <atomic>
#include "../support/tracing_config_drafts.hpp"
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <thread>

#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>
#include <nexigen/tracing/tracer_provider.hpp>
#include <nexigen/tracing/detail/tracer_provider_impl.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>

#include "tracing_test_support.hpp"

namespace {
struct FakeMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };
    Counter started{};
    Counter buffer_full{};
    Counter slot_exhausted{};

    template <class... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "started") return &started;
        if (name == "dropped.buffer_full") return &buffer_full;
        if (name == "dropped.slot_exhausted") return &slot_exhausted;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};
static_assert(nexigen::core::concepts::MeterLike<FakeMeter>);
} // namespace

void test_provider_counters() {
    FakeMeter meter{};
    nexigen::tracing::NullTraceSink sink{};
    nexigen::tracing::TraceProviderDraft config{};
    nexigen::tracing::TracerProvider<64, 4> provider{config, sink, &meter};
    NX_CHECK(provider.initialize().has_value());
    auto tracer = provider.get_tracer("counter-test");
    NX_CHECK(tracer.has_value());
    if (!tracer.has_value()) {
        return;
    }
    {
        auto span = (*tracer)->start_span("span", nexigen::tracing::SpanKind::Internal);
        static_cast<void>(span);
    }
    NX_CHECK(provider.flush().has_value());
    // @scenario tracing/tracer-provider#Started span increments the counter
    NX_CHECK(meter.started.value == 1U);
    NX_CHECK(meter.buffer_full.value == 0U);
    NX_CHECK(meter.slot_exhausted.value == 0U);

    FakeMeter slot_meter{};
    nexigen::tracing::TracerProvider<64, 1> single{config, sink, &slot_meter};
    NX_CHECK(single.initialize().has_value());
    auto single_tracer = single.get_tracer("slot-test");
    NX_CHECK(single_tracer.has_value());
    if (!single_tracer.has_value()) {
        return;
    }
    {
        auto held = (*single_tracer)->start_span("held", nexigen::tracing::SpanKind::Internal);
        std::thread other([&single_tracer] {
            auto span = (*single_tracer)->start_span("other", nexigen::tracing::SpanKind::Internal);
            static_cast<void>(span);
        });
        other.join();
        NX_CHECK(slot_meter.slot_exhausted.value == 1U);
        NX_CHECK(slot_meter.buffer_full.value == 0U);
        NX_CHECK(slot_meter.slot_exhausted.value == single.dropped().slot_exhausted);
        NX_CHECK(slot_meter.buffer_full.value == single.dropped().buffer_full);
    }

    // Full shard: only dropped.buffer_full advances; rate-limited is absent.
    {
        nexigen::tracing::NullTraceSink fill_sink{};
        FakeMeter fill_meter{};
        nexigen::tracing::TracerProvider<2, 1> fill{config, fill_sink, &fill_meter};
        auto fill_tracer = fill.get_tracer("fill-test");
        NX_CHECK(fill_tracer.has_value());
        if (fill_tracer.has_value()) {
            std::thread producer([&fill_tracer] {
                for (int i = 0; i < 5; ++i) {
                    auto span =
                        (*fill_tracer)->start_span("fill", nexigen::tracing::SpanKind::Internal);
                    static_cast<void>(span);
                }
            });
            producer.join();
            // @scenario tracing/tracer-provider#Each drop cause has its own counter
            NX_CHECK(fill_meter.buffer_full.value == 3U);
            NX_CHECK(fill_meter.slot_exhausted.value == 0U);
            NX_CHECK(fill_meter.started.value == 5U);
            // @scenario tracing/tracer-provider#Snapshot and counters agree
            NX_CHECK(fill_meter.buffer_full.value == fill.dropped().buffer_full);
            NX_CHECK(fill_meter.slot_exhausted.value == fill.dropped().slot_exhausted);
        }
    }

    // Rate-limited spans advance the snapshot only, never a metric counter.
    {
        nexigen::tracing::NullTraceSink rate_sink{};
        FakeMeter rate_meter{};
        nexigen::tracing::TraceProviderDraft rate_config{};
        rate_config.max_spans_per_window = 1;
        rate_config.window_ns = 1'000'000'000;
        nexigen::tracing::TracerProvider<64, 4> rate{rate_config, rate_sink, &rate_meter};
        auto rate_tracer = rate.get_tracer("rate-test");
        NX_CHECK(rate_tracer.has_value());
        if (rate_tracer.has_value()) {
            std::thread producer([&rate_tracer] {
                for (int i = 0; i < 2; ++i) {
                    auto span =
                        (*rate_tracer)->start_span("rate", nexigen::tracing::SpanKind::Internal);
                    NX_CHECK(span.active() == (i == 0));
                }
            });
            producer.join();
            // @scenario tracing/tracer-provider#Rate-limited drops stay in the snapshot
            NX_CHECK(rate.dropped().rate_limited == 1U);
            NX_CHECK(rate_meter.started.value == 1U);
            NX_CHECK(rate_meter.buffer_full.value == 0U);
            NX_CHECK(rate_meter.slot_exhausted.value == 0U);
        }
    }

    // Control-plane writes are independent: concurrent enable/sampling changes
    // must not lose each other's bit (CAS loop, not load-modify-store). Four
    // rounds make the stress regression catch a lost update reliably.
    for (int round = 0; round < 4; ++round) {
        provider.set_enabled(true);
        provider.set_sampling(nexigen::tracing::SamplingDecision::RecordAndSample);
        std::atomic<bool> go{false};
        std::thread disable([&provider, &go] {
            while (!go.load(std::memory_order_acquire)) {}
            for (int i = 0; i < 50'000; ++i) {
                provider.set_enabled(false);
            }
        });
        std::thread drop([&provider, &go] {
            while (!go.load(std::memory_order_acquire)) {}
            for (int i = 0; i < 50'000; ++i) {
                provider.set_sampling(nexigen::tracing::SamplingDecision::Drop);
            }
        });
        go.store(true, std::memory_order_release);
        disable.join();
        drop.join();
        NX_CHECK(!provider.is_enabled());
        NX_CHECK(provider.sampling() == nexigen::tracing::SamplingDecision::Drop);
    }
}
