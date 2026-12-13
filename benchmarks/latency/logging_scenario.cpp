// nexigen latency benchmark — `logging_emit_drain`.
//
// Emits through the production producer/shard/worker pipeline and records the
// per-record delay between the record's raw-monotonic stamp and the consumer's
// `on_event`. A benchmark-local sink is the consumer side of the production
// sink contract; the producer, shards, worker and deferred-format machinery are
// the shipped code (change latency-baseline, scenario 2.3).
#include "scenarios.hpp"

#include <atomic>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/log_record.hpp>
#include <nexigen/logging/logger_core.hpp>
#include <nexigen/logging/spam_protection_config.hpp>
#include <nexigen/runtime/thread_management.hpp>

#include "clock.hpp"
#include "scenario_support.hpp"

namespace nexigen::latency {

namespace {

constexpr std::size_t shard_capacity = 65'536;
constexpr std::size_t message_capacity = 128;
constexpr std::uint32_t worker_poll_interval_us = 100;
constexpr std::uint64_t record_marker = 1;

/// @brief Producer/consumer handoff for one measured run.
struct DrainWindow {
    std::uint64_t* samples{nullptr};   ///< Drain timestamps, one per record.
    std::size_t capacity{0};           ///< Capacity of `samples`.
    std::atomic<std::size_t> count{0}; ///< Records the sink has drained.
};

/// @brief Sink that records the emit-to-drain delay on the consumer thread.
class DrainSink {
public:
    /// @param window Shared window; must outlive the worker.
    explicit DrainSink(DrainWindow* window) noexcept : window_(window) {}

    /// @brief Sink lifecycle: nothing to open.
    [[nodiscard]] core::Status start() noexcept { return {}; }

    /// @brief Record one drained record's delay.
    [[nodiscard]] core::Status
    on_event(const logging::LogRecord<message_capacity>& record) noexcept {
        const std::uint64_t now = raw_monotonic_ns();
        const std::uint64_t stamp = record.stamp.nanoseconds();
        const std::size_t index = window_->count.load(std::memory_order_relaxed);
        if (index < window_->capacity) {
            window_->samples[index] = now >= stamp ? now - stamp : 0U;
            window_->count.store(index + 1U, std::memory_order_release);
        }
        return {};
    }

    /// @brief Sink lifecycle: no buffered state to flush.
    [[nodiscard]] core::Status flush() noexcept { return {}; }

    /// @brief Sink lifecycle: nothing to close.
    void stop() noexcept {}

    /// @brief Number of records the sink consumed.
    [[nodiscard]] std::size_t drained() const noexcept {
        return window_->count.load(std::memory_order_acquire);
    }

private:
    DrainWindow* window_;
};

using BenchCore =
    logging::detail::LoggerCore<DrainSink, shard_capacity, message_capacity, 1, core::NullMeter>;

/// @brief Production logging pipeline with the benchmark sink.
class BenchLogger : public BenchCore {
public:
    /// @brief Start the producer and the pinning-free background worker.
    [[nodiscard]] core::Status initialize(DrainWindow* window) noexcept {
        logging::SpamProtectionConfig spam{};
        spam.max_messages_per_sec_per_shard = 0; // measure the ring, not the quota
        const core::Status prepared =
            this->prepare(worker_poll_interval_us, core::LogLevel::Info, spam, nullptr);
        if (!prepared) {
            return prepared;
        }
        return this->start_worker(runtime::ThreadSpec{}, window);
    }
};

/// @brief Wait until the sink consumed `target` records or the deadline passes.
[[nodiscard]] bool wait_drained(const DrainWindow& window, std::size_t target) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (window.count.load(std::memory_order_acquire) < target) {
        if (std::chrono::steady_clock::now() > deadline) {
            return false;
        }
        std::this_thread::yield();
    }
    return true;
}

} // namespace

ScenarioOutcome run_logging_emit_drain(const RunConfig& config, ScenarioStats& stats) {
    const std::size_t warmup = warmup_samples(config);
    const std::size_t per_repeat = warmup + config.samples;
    std::vector<std::uint64_t> recorded(per_repeat * config.repeats, 0U);
    DrainWindow window{recorded.data(), recorded.size(), {}};

    // The 65 536-record ring is ~12 MiB; keep it out of the thread stack.
    static BenchLogger logger;
    if (const core::Status started = logger.initialize(&window); !started) {
        return {false, "logging pipeline failed to start"};
    }

    for (std::size_t repeat_index = 0; repeat_index < config.repeats; ++repeat_index) {
        for (std::size_t sample = 0; sample < per_repeat; ++sample) {
            logger.log(core::LogLevel::Info, "latency {}", record_marker);
        }
        if (!wait_drained(window, per_repeat * (repeat_index + 1U))) {
            static_cast<void>(logger.quiesce());
            return {false, "the consumer did not drain every emitted record"};
        }
    }

    const std::uint64_t dropped = logger.dropped().total();
    static_cast<void>(logger.quiesce());
    if (dropped != 0U) {
        return {false, "the logging pipeline dropped " + std::to_string(dropped) + " record(s)"};
    }

    stats.p50.reserve(config.repeats);
    stats.p99.reserve(config.repeats);
    stats.p99_9.reserve(config.repeats);
    stats.max.reserve(config.repeats);
    for (std::size_t repeat_index = 0; repeat_index < config.repeats; ++repeat_index) {
        const std::size_t offset = repeat_index * per_repeat + warmup;
        const std::span<const std::uint64_t> samples(recorded.data() + offset, config.samples);
        stats.p50.push_back(percentile(samples, 0.5));
        stats.p99.push_back(percentile(samples, 0.99));
        stats.p99_9.push_back(percentile(samples, 0.999));
        stats.max.push_back(*std::max_element(samples.begin(), samples.end()));
    }
    return {true, {}};
}

} // namespace nexigen::latency
