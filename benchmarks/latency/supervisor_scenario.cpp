// nexigen latency benchmark — `supervisor_tick`.
//
// Drives the real exec suite tick in-process through the benchmark-only private
// seam. The harness owns a minimal suite whose single application is parked on
// a future restart timer; the caller supplies the clock, so the measured path
// has no sleep and no wall-clock read (change latency-baseline, scenario 2.1).
#include "scenarios.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <system_error>

#include <malloc.h>

#include "suite_tick_benchmark.hpp"

#include "clock.hpp"
#include "scenario_support.hpp"

namespace nexigen::latency {

namespace {

/// @brief Injected tick cadence: 100 ms per tick, the production poll interval.
constexpr std::uint64_t tick_step_ns = 100'000'000ULL;

[[nodiscard]] std::size_t heap_in_use() noexcept {
    return static_cast<std::size_t>(mallinfo2().uordblks);
}

[[nodiscard]] std::filesystem::path harness_dir(const RunConfig& config) {
    std::error_code error;
    const std::filesystem::path base = std::filesystem::absolute(config.file_dir, error);
    return (error ? std::filesystem::path{config.file_dir} : base) / "latency-supervisor-tick";
}

} // namespace

ScenarioOutcome run_supervisor_tick(const RunConfig& config, ScenarioStats& stats) {
    const std::filesystem::path directory = harness_dir(config);
    std::error_code cleanup_error;
    std::filesystem::create_directories(directory, cleanup_error);
    if (cleanup_error) {
        return {false, "cannot create the tick harness directory"};
    }

    auto harness = SuiteTickBenchmark::create(directory.string());
    if (!harness) {
        std::filesystem::remove_all(directory, cleanup_error);
        return {false, "cannot build the in-process suite tick harness"};
    }

    std::uint64_t now = raw_monotonic_ns();
    bool allocated = false;
    ScenarioOutcome outcome = collect_repeats(
        config, stats, [&](std::size_t warmup, std::uint64_t* samples, std::size_t measured) {
            for (std::size_t index = 0; index < warmup; ++index) {
                harness->tick(now);
                now += tick_step_ns;
            }
            const std::size_t before = heap_in_use();
            for (std::size_t index = 0; index < measured; ++index) {
                const std::uint64_t start = raw_monotonic_ns();
                harness->tick(now);
                const std::uint64_t end = raw_monotonic_ns();
                samples[index] = end >= start ? end - start : 0U;
                now += tick_step_ns;
            }
            if (heap_in_use() != before) {
                allocated = true;
                return false;
            }
            return true;
        });

    if (allocated) {
        outcome = {false, "the supervisor tick allocated after warmup"};
    }
    harness.reset();
    std::filesystem::remove_all(directory, cleanup_error);
    return outcome;
}

} // namespace nexigen::latency
