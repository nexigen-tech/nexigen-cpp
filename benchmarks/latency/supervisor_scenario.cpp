// nexigen latency benchmark — `supervisor_tick`.
//
// Drives the real exec suite tick in-process through the benchmark-only private
// seam. The harness owns a minimal suite whose single application is parked on
// a future restart timer; the caller supplies the clock, so the measured path
// has no sleep and no wall-clock read (change latency-baseline, scenario 2.1).
#include "scenarios.hpp"

#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <system_error>
#include <thread>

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

/// @brief Parse the benchmark-only delay injection from the environment.
///
/// The hook exists only in this benchmark harness, never in a production
/// target. A normal run has the variable unset (or zero) and follows the same
/// measured loop; an invalid value fails loudly instead of silently disabling
/// the proof.
[[nodiscard]] bool injected_delay_ns(std::uint64_t& value, std::string& error) {
    value = 0;
    const char* const text = std::getenv("NEXIGEN_LATENCY_INJECT_NS");
    if (text == nullptr || *text == '\0') {
        return true;
    }
    const char* const end = text + std::char_traits<char>::length(text);
    std::uint64_t parsed = 0;
    const auto result = std::from_chars(text, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end) {
        error = "NEXIGEN_LATENCY_INJECT_NS must be a non-negative integer";
        return false;
    }
    value = parsed;
    return true;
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

    std::uint64_t inject_ns = 0;
    std::string inject_error;
    if (!injected_delay_ns(inject_ns, inject_error)) {
        harness.reset();
        std::filesystem::remove_all(directory, cleanup_error);
        return {false, inject_error};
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
                if (inject_ns != 0U) {
                    std::this_thread::sleep_for(std::chrono::nanoseconds(inject_ns));
                }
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
