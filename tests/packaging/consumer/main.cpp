// Packaging smoke test: consumes the installed nexigen package only through
// find_package(nexigen CONFIG REQUIRED). Link nexigen::logging, nexigen::metrics
// and nexigen::recorder; dependencies (Threads, nlohmann_json) must resolve from
// the package config.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/app_state.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/recorder/storage_settings.hpp>

int main() {
    // The old exec include path keeps compiling through the forwarding shim.
    static_assert(std::is_same_v<nexigen::exec::AppState, nexigen::contracts::AppState>);
    const nexigen::contracts::AppState state = nexigen::exec::AppState::Running;
    if (state != nexigen::contracts::AppState::Running) {
        std::fputs("shim alias mismatch\n", stderr);
        return 1;
    }

    nexigen::logging::NullLogger logger{};
    logger.info("installed consumer {}", 1);

    nexigen::metrics::NullMetricSink sink{};
    nexigen::metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    nexigen::metrics::MetricProvider provider{config, sink};

    const auto meter = provider.get_meter("consumer", "1.0.0");
    if (!meter) {
        std::fputs("get_meter failed\n", stderr);
        return 1;
    }

    const auto ticks = (*meter)
                           ->create_counter<nexigen::metrics::ConcurrencyPolicy::SingleThreaded,
                                            nexigen::metrics::AccessPolicy::Readable,
                                            nexigen::metrics::ResetPolicy::Cumulative>("ticks");
    if (!ticks) {
        std::fputs("create_counter failed\n", stderr);
        return 1;
    }

    (*ticks)->add(3);
    const std::uint64_t value = (*ticks)->read();
    if (value != 3) {
        std::fputs("counter read mismatch\n", stderr);
        return 1;
    }

    nexigen::recorder::StorageSettings storage{};
    storage.session_root = "/tmp/nexigen-consumer";
    storage.session_id = "consumer";
    if (!storage.validate().has_value()) {
        std::fputs("recorder settings validation failed\n", stderr);
        return 1;
    }

    std::printf("installed consumer: ticks=%llu recorder=ok\n",
                static_cast<unsigned long long>(value));
    return 0;
}
