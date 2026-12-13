// nexigen latency benchmark — scenario contract and shared result types.
//
// One executable measures all five declared scenarios; each scenario fills the
// per-repeat percentile arrays and the common emitter computes the median of
// the repeats (change latency-baseline, design D5).
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nexigen::latency {

/// @brief Harness revision recorded in the artifact `method` column.
///
/// Bump this by hand whenever a scenario's measured path, the clock, the
/// pinning, or the sample/repeat policy changes: the artifact history then
/// shows that two rows are not directly comparable.
inline constexpr std::string_view method_revision = "latency-1";

/// @brief Immutable measurement parameters for one run.
struct RunConfig {
    std::size_t samples{10'000};  ///< Measured samples per repeat (N).
    std::size_t repeats{5};       ///< Repeats per scenario.
    double warmup_fraction{0.25}; ///< Untimed warmup as a fraction of N.
    int cpu{-1};                  ///< CPU the thread was pinned to.
    std::string file_dir{};       ///< Writable directory for file scenarios.
    std::string output{};         ///< Artifact file; empty writes to stdout.
};

/// @brief Per-repeat percentile values for one scenario.
struct ScenarioStats {
    std::vector<std::uint64_t> p50{};   ///< p50 of each repeat.
    std::vector<std::uint64_t> p99{};   ///< p99 of each repeat.
    std::vector<std::uint64_t> p99_9{}; ///< p99.9 of each repeat.
    std::vector<std::uint64_t> max{};   ///< max of each repeat.
};

/// @brief A scenario's success or its loud failure reason.
struct ScenarioOutcome {
    bool ok{false};      ///< `true` when every repeat completed.
    std::string error{}; ///< Empty on success, otherwise the reason.
};

/// @brief Scenario measurement function.
using ScenarioFn = ScenarioOutcome (*)(const RunConfig& config, ScenarioStats& stats);

/// @brief One row-producing scenario.
struct ScenarioEntry {
    std::string_view name; ///< Artifact row name.
    ScenarioFn run;        ///< Measurement function.
};

/// @brief The five declared scenarios in artifact order.
[[nodiscard]] std::span<const ScenarioEntry> scenario_entries() noexcept;

/// @brief `com_publish_receive`; COM builds implement it in com_scenarios.cpp.
[[nodiscard]] ScenarioOutcome run_com_publish_receive(const RunConfig& config,
                                                      ScenarioStats& stats);

/// @brief `supervisor_tick` — one in-process supervisor tick.
[[nodiscard]] ScenarioOutcome run_supervisor_tick(const RunConfig& config, ScenarioStats& stats);

/// @brief `logging_emit_drain` — wait-free emit to consumer drain.
[[nodiscard]] ScenarioOutcome run_logging_emit_drain(const RunConfig& config, ScenarioStats& stats);

/// @brief `recorder_capture_pwrite` — record capture to the segment write.
[[nodiscard]] ScenarioOutcome run_recorder_capture_pwrite(const RunConfig& config,
                                                          ScenarioStats& stats);

/// @brief `waitset_try_wait_drain`; COM builds implement it in com_scenarios.cpp.
[[nodiscard]] ScenarioOutcome run_waitset_try_wait_drain(const RunConfig& config,
                                                         ScenarioStats& stats);

} // namespace nexigen::latency
