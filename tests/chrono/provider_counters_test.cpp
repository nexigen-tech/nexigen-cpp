// nexigen::chrono — provider-owned meter counters.
#include <cstdint>
#include "../support/chrono_config_drafts.hpp"
#include <cstdio>
#include <string_view>
#include <type_traits>

#include <nexigen/core/fault_injection.hpp>
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/chrono/provider.hpp>
#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/result.hpp>

namespace {
int g_failures = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (false)

struct FakeMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };
    Counter calibration_failed{};
    Counter acquire_exhausted{};
    Counter snapshot_failed{};

    template <class... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "calibration_failed") return &calibration_failed;
        if (name == "acquire_exhausted") return &acquire_exhausted;
        if (name == "snapshot_failed") return &snapshot_failed;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};
static_assert(nexigen::core::concepts::MeterLike<FakeMeter>);
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
bool failing_clock_hook(nexigen::core::fault_injection::FaultPoint point) noexcept {
    return point == nexigen::core::fault_injection::FaultPoint::Chrono_clock_gettime;
}
#endif

struct FailingSink {
    [[nodiscard]] nexigen::core::Status on_event(const nexigen::chrono::Snapshot&) noexcept {
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
    [[nodiscard]] nexigen::core::Status flush() noexcept { return {}; }
};

} // namespace

int main() {
    using namespace nexigen::chrono;
    // @scenario chrono/provider#Null meter removes counter code
    static_assert(std::is_same_v<Provider<1>, Provider<1, nexigen::core::NullMeter>>);
    {
        NullSink null_sink{};
        ChronoProviderDraft null_config{};
        Provider<1> null_provider{null_config, null_sink};
        CHECK(null_provider.prepare().has_value());
        CHECK(null_provider.acquire().has_value());
        const auto null_exhausted = null_provider.acquire();
        CHECK(!null_exhausted.has_value());
        CHECK(null_exhausted.error() == nexigen::core::ErrorCode::ResourceExhausted);
        FailingSink failing_sink{};
        Provider<1> null_failing{null_config, failing_sink};
        CHECK(!null_failing.snapshot_now().has_value());
    }
    FakeMeter meter{};
    NullSink sink{};
    ChronoProviderDraft config{};
    Provider<1, FakeMeter> provider{config, sink, &meter};
    CHECK(provider.prepare().has_value());

    auto first = provider.acquire();
    CHECK(first.has_value());
    auto second = provider.acquire();
    CHECK(!second.has_value());
    CHECK(meter.acquire_exhausted.value == 1U);

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    {
        FakeMeter failed_meter{};
        NullSink failed_sink{};
        Provider<1, FakeMeter> failed_provider{config, failed_sink, &failed_meter};
        CHECK(failed_provider.prepare().has_value());
        nexigen::core::fault_injection::set_fault_hook(failing_clock_hook);
        g_clock_fault_for_test = true;
        const auto failed = failed_provider.acquire();
        g_clock_fault_for_test = false;
        // @scenario chrono/provider#Calibration failure increments the counter
        CHECK(!failed.has_value());
        CHECK(failed_meter.calibration_failed.value == 1U);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
    }
#endif

    FakeMeter snapshot_meter{};
    FailingSink failing{};
    Provider<1, FakeMeter> snapshot_provider{config, failing, &snapshot_meter};
    CHECK(!snapshot_provider.snapshot_now().has_value());
    CHECK(snapshot_meter.snapshot_failed.value == 1U);

    std::printf("chrono provider counters: %d failures\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
