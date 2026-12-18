// nexigen::synchro — bounded consumer loop declaration surface
// (change add-synchro-event-sync; spec synchro/consumer; design D9;
// change synchro-header-compile-surface, ADR 0053).
//
// SyncRunner owns exactly one SyncConsumer and one EventConsumerSet<16>, so one
// runner manages one synchronization channel. Multiple channels use multiple
// runners; the v1 set capacity is never exceeded.
//
// This header is a declaration surface: the owned consumer, wait set, loop
// definitions and includes live in the installed COM-only
// definitions-support header `nexigen/synchro/detail/sync_runner_impl.hpp`.
// A translation unit that creates or runs the runner includes that support
// header; declaration-only consumers keep this lightweight surface.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <stop_token>
#include <string>
#include <string_view>

#include <nexigen/com/pubsub/wait_outcome.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/synchro/sync_consumer.hpp>
#include <nexigen/synchro/sync_consumer_config.hpp>
#include <nexigen/synchro/sync_consumer_stats.hpp>
#include <nexigen/synchro/sync_error.hpp>

namespace nexigen::com {
class Node;
template <std::size_t MaxConsumers> class EventConsumerSet;
} // namespace nexigen::com

namespace nexigen::metrics {
class Meter;
} // namespace nexigen::metrics

namespace nexigen::synchro {

namespace detail {

/// @brief Opaque runner state and definitions owned by the support header.
///
/// Defined in `nexigen/synchro/detail/sync_runner_impl.hpp` (installed
/// COM-only definitions support, not public API).
/// @note Spec `synchro/consumer`, requirement "Consumer and runner headers are
///       declaration surfaces with installed definitions support".
template <logging::concepts::Logger Logger> class SyncRunnerImpl;

} // namespace detail

/// @brief Owns one `SyncConsumer` and its `EventConsumerSet<16>` wait loop.
///
/// `run_once()` waits for the consumer listener with the watchdog-derived
/// timeout, drains on `Events`, and checks the watchdog on `Timeout`.
/// `run(stop_token)` repeats that step until stop and installs a stop callback
/// that calls `wake_up()`, so shutdown never waits for the watchdog.
///
/// @tparam Logger Logger type satisfying `logging::concepts::Logger`; defaults
///         to `logging::NullLogger`.
/// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
/// @note The method bodies require the installed definitions-support header
///       `nexigen/synchro/detail/sync_runner_impl.hpp`.
/// @warning The logger and meter must outlive the runner. The meter must be
///          dedicated to this channel.
template <logging::concepts::Logger Logger = logging::NullLogger> class SyncRunner {
public:
    /// @brief Consumer capacity of the owned wait set (v1 hard limit).
    static constexpr std::size_t max_consumers = 16U;

    /// @brief Create the consumer, the wait set, and attach the consumer.
    ///
    /// @param node Node that must outlive the runner.
    /// @param config Consumer configuration (service, grid, latency, watchdog).
    /// @param logger Logger receiving lifecycle and anomaly records; must
    ///        outlive the runner.
    /// @param meter Meter receiving the consumer instruments; must outlive the
    ///        runner and be dedicated to this channel.
    /// @return Heap runner with the consumer attached, or a structured
    ///         `SyncError`.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    [[nodiscard]] static SyncResult<std::unique_ptr<SyncRunner>>
    create(com::Node& node, const SyncConsumerConfig& config, Logger& logger,
           metrics::Meter& meter) noexcept;

    /// @brief Detach the consumer and destroy both owned objects.
    ~SyncRunner();

    /// @brief Copy construction is deleted: the wait set is address-bound.
    SyncRunner(const SyncRunner&) = delete;
    /// @brief Copy assignment is deleted: the wait set is address-bound.
    SyncRunner& operator=(const SyncRunner&) = delete;
    /// @brief Move construction is deleted: the wait set is address-bound.
    SyncRunner(SyncRunner&&) = delete;
    /// @brief Move assignment is deleted: the wait set is address-bound.
    SyncRunner& operator=(SyncRunner&&) = delete;

    /// @brief Wait once, drain on events, and check the watchdog on timeout.
    /// @return The wait outcome (`Events`, `Timeout`, or `WokenUp`), or a
    ///         transport/clock error.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    [[nodiscard]] SyncResult<com::WaitOutcome> run_once() noexcept;

    /// @brief Run the bounded loop until stop is requested.
    ///
    /// Installs a stop callback that wakes the wait set, so `request_stop()`
    /// from another thread interrupts an in-flight `ppoll` immediately.
    ///
    /// @param stop Stop token from the application or a `WorkerThread` body.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    void run(std::stop_token stop) noexcept;

    /// @brief Interrupt a pending wait from any thread.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    void wake_up() noexcept;

    /// @brief The owned consumer.
    /// @return Mutable consumer reference.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    [[nodiscard]] SyncConsumer<Logger>& consumer() noexcept;
    /// @brief The owned consumer.
    /// @return Const consumer reference.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    [[nodiscard]] const SyncConsumer<Logger>& consumer() const noexcept;

    /// @brief The owned wait set.
    /// @return Mutable set reference.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    [[nodiscard]] com::EventConsumerSet<max_consumers>& wait_set() noexcept;
    /// @brief The owned wait set.
    /// @return Const set reference.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop".
    [[nodiscard]] const com::EventConsumerSet<max_consumers>& wait_set() const noexcept;

    /// @brief Consumer statistics snapshot.
    /// @return Copy of the consumer counters.
    /// @note Spec `synchro/consumer`, requirement "Consumer observability".
    [[nodiscard]] SyncConsumerStats stats() const noexcept;

    /// @brief Render the cold-path diagnostic string.
    /// @return Deterministic runner summary.
    /// @note Spec `synchro/consumer`, requirement "Consumer observability".
    [[nodiscard]] std::string to_string() const;

private:
    friend class detail::SyncRunnerImpl<Logger>;

    /// @brief Wrap an already constructed opaque implementation.
    /// @param impl Owned implementation state.
    explicit SyncRunner(std::unique_ptr<detail::SyncRunnerImpl<Logger>> impl) noexcept;

    std::unique_ptr<detail::SyncRunnerImpl<Logger>> impl_; ///< Opaque runner state.
};

} // namespace nexigen::synchro

/// @brief Formats a runner as its diagnostic string.
/// @tparam Logger Logger type of the formatted runner.
template <nexigen::logging::concepts::Logger Logger>
struct std::formatter<nexigen::synchro::SyncRunner<Logger>> : std::formatter<std::string_view> {
    /// @brief Write the runner diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param runner Runner to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::synchro::SyncRunner<Logger>& runner, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(runner.to_string(), ctx);
    }
};
