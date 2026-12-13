// nexigen latency benchmark — in-process suite tick harness.
//
// Benchmark-only. The harness object is compiled into `nexigen-latency`, not
// into a production library; it includes the exec private runtime-state header
// and calls the benchmark-only bridge defined by the supervisor translation
// unit (change latency-baseline, scenario 2.1 follow-up).
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace nexigen::latency {

/// @brief One in-process suite supervisor driven by an injected clock.
///
/// `create()` builds a minimal suite with one application parked on a future
/// restart timer, so a tick only scans the stop file, reaps children, walks the
/// application vector and samples the (empty) execution-time probe set. The
/// caller supplies `now` on every `tick()`; no wall-clock read or sleep is part
/// of the measured path.
class SuiteTickBenchmark {
public:
    /// @brief Build the harness around `suite_dir`.
    /// @param suite_dir Directory used for the stop-file probe; must exist.
    /// @return The harness, or `nullptr` when the minimal suite cannot be built.
    [[nodiscard]] static std::unique_ptr<SuiteTickBenchmark> create(std::string suite_dir);

    /// @brief Release the harness and its runtime suite.
    ~SuiteTickBenchmark();

    /// @brief Move the harness.
    SuiteTickBenchmark(SuiteTickBenchmark&& other) noexcept;
    /// @brief Move-assign the harness.
    SuiteTickBenchmark& operator=(SuiteTickBenchmark&& other) noexcept;

    SuiteTickBenchmark(const SuiteTickBenchmark&) = delete;
    SuiteTickBenchmark& operator=(const SuiteTickBenchmark&) = delete;

    /// @brief Run one supervisor tick at the injected instant.
    /// @param now_ns Monotonic-raw nanoseconds supplied by the harness clock.
    void tick(std::uint64_t now_ns) noexcept;

private:
    struct Impl;

    explicit SuiteTickBenchmark(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

} // namespace nexigen::latency
