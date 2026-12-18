/// @file
/// @brief Definitions-support header for `SyncRunner<Logger>`.
///
/// Includes the full consumer implementation, the wait set, node and clock
/// headers, defines the opaque `detail::SyncRunnerImpl<Logger>` state and the
/// out-of-line `SyncRunner` member and template bodies declared in
/// `nexigen/synchro/sync_runner.hpp`. A translation unit that creates or runs a
/// runner includes this installed COM-only support header; declaration-only
/// consumers keep the public `sync_runner.hpp` surface.
///
/// @note COM-only and installed as definitions support; not public API.
/// @note Spec `synchro/consumer`, requirement "Consumer and runner headers are
///       declaration surfaces with installed definitions support" (ADR 0053).
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <new>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/com/event/event_consumer_set.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/wait_outcome.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/synchro/detail/sync_consumer_impl.hpp>
#include <nexigen/synchro/sync_clock.hpp>
#include <nexigen/synchro/sync_consumer.hpp>
#include <nexigen/synchro/sync_consumer_config.hpp>
#include <nexigen/synchro/sync_consumer_stats.hpp>
#include <nexigen/synchro/sync_error.hpp>
#include <nexigen/synchro/sync_runner.hpp>

namespace nexigen::synchro::detail {

/// @brief Opaque runner state with the former inline definitions.
///
/// Holds the owned consumer, its wait set and the borrowed logger, and defines
/// the former `SyncRunner` creation, loop, wait, ownership and diagnostic
/// bodies verbatim.
///
/// @tparam Logger Logger type satisfying `logging::concepts::Logger`.
/// @note Spec `synchro/consumer`, requirement "Consumer and runner headers are
///       declaration surfaces with installed definitions support".
template <logging::concepts::Logger Logger> class SyncRunnerImpl {
public:
    /// @brief Create the consumer, the wait set, and attach the consumer.
    /// @param node Node that must outlive the runner.
    /// @param config Consumer configuration (service, grid, latency, watchdog).
    /// @param logger Logger receiving lifecycle and anomaly records.
    /// @param meter Meter receiving the consumer instruments.
    /// @return Heap runner with the consumer attached, or a structured
    ///         `SyncError`.
    [[nodiscard]] static SyncResult<std::unique_ptr<SyncRunner<Logger>>>
    create(com::Node& node, const SyncConsumerConfig& config, Logger& logger,
           metrics::Meter& meter) noexcept {
        auto consumer = SyncConsumer<Logger>::create(node, config, logger, meter);
        if (!consumer.has_value()) {
            return std::unexpected(consumer.error());
        }

        auto wait_set = std::unique_ptr<com::EventConsumerSet<SyncRunner<Logger>::max_consumers>>(
            new (std::nothrow) com::EventConsumerSet<SyncRunner<Logger>::max_consumers>(node));
        if (wait_set == nullptr) {
            return std::unexpected(make_lifecycle_error(core::ErrorCode::ResourceExhausted));
        }
        if (!wait_set->status().has_value()) {
            return std::unexpected(make_transport_error(wait_set->status().error()));
        }
        const com::Status attached = wait_set->attach(**consumer);
        if (!attached.has_value()) {
            return std::unexpected(make_transport_error(attached.error()));
        }

        auto impl = std::unique_ptr<SyncRunnerImpl>(
            new (std::nothrow) SyncRunnerImpl(std::move(*consumer), std::move(wait_set), logger));
        if (!impl) {
            return std::unexpected(make_lifecycle_error(core::ErrorCode::ResourceExhausted));
        }
        auto* raw = new (std::nothrow) SyncRunner<Logger>(std::move(impl));
        if (raw == nullptr) {
            return std::unexpected(make_lifecycle_error(core::ErrorCode::ResourceExhausted));
        }
        return std::unique_ptr<SyncRunner<Logger>>{raw};
    }

    /// @brief Detach the consumer and destroy both owned objects.
    ~SyncRunnerImpl() {
        if (wait_set_ && consumer_) {
            static_cast<void>(wait_set_->detach(*consumer_));
        }
    }

    /// @brief Wait once, drain on events, and check the watchdog on timeout.
    /// @return The wait outcome (`Events`, `Timeout`, or `WokenUp`), or a
    ///         transport/clock error.
    [[nodiscard]] SyncResult<com::WaitOutcome> run_once() noexcept {
        const std::chrono::milliseconds timeout = consumer_->next_wait_timeout();
        auto outcome = wait_set_->wait_for(timeout);
        if (!outcome.has_value()) {
            return std::unexpected(make_transport_error(outcome.error()));
        }
        if (*outcome == com::WaitOutcome::Timeout) {
            auto now = raw_now_ns();
            if (!now.has_value()) {
                return std::unexpected(now.error());
            }
            static_cast<void>(consumer_->check_sync_loss(*now));
        }
        return *outcome;
    }

    /// @brief Run the bounded loop until stop is requested.
    /// @param stop Stop token from the application or a `WorkerThread` body.
    void run(std::stop_token stop) noexcept {
        std::stop_callback wake{stop, [this] { wake_up(); }};
        logger_->info("sync runner started: attached={}", wait_set_->size());
        while (!stop.stop_requested()) {
            auto outcome = run_once();
            if (!outcome.has_value()) {
                logger_->error("sync runner stopping after error: {}", outcome.error().to_string());
                break;
            }
        }
        logger_->info("sync runner stopped");
    }

    /// @brief Interrupt a pending wait from any thread.
    void wake_up() noexcept {
        if (wait_set_) {
            wait_set_->wake_up();
        }
    }

    /// @brief The owned consumer.
    /// @return Mutable consumer reference.
    [[nodiscard]] SyncConsumer<Logger>& consumer() noexcept { return *consumer_; }
    /// @brief The owned consumer.
    /// @return Const consumer reference.
    [[nodiscard]] const SyncConsumer<Logger>& consumer() const noexcept { return *consumer_; }

    /// @brief The owned wait set.
    /// @return Mutable set reference.
    [[nodiscard]] com::EventConsumerSet<SyncRunner<Logger>::max_consumers>& wait_set() noexcept {
        return *wait_set_;
    }
    /// @brief The owned wait set.
    /// @return Const set reference.
    [[nodiscard]] const com::EventConsumerSet<SyncRunner<Logger>::max_consumers>&
    wait_set() const noexcept {
        return *wait_set_;
    }

    /// @brief Consumer statistics snapshot.
    /// @return Copy of the consumer counters.
    [[nodiscard]] SyncConsumerStats stats() const noexcept { return consumer_->stats(); }

    /// @brief Render the cold-path diagnostic string.
    /// @return Deterministic runner summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("SyncRunner(consumers={}, set={})", wait_set_->size(),
                           wait_set_->to_string());
    }

private:
    /// @brief Private constructor; `create()` is the only entry point.
    SyncRunnerImpl(
        std::unique_ptr<SyncConsumer<Logger>> consumer,
        std::unique_ptr<com::EventConsumerSet<SyncRunner<Logger>::max_consumers>> wait_set,
        Logger& logger) noexcept
        : consumer_(std::move(consumer)), wait_set_(std::move(wait_set)), logger_(&logger) {}

    std::unique_ptr<SyncConsumer<Logger>> consumer_{}; ///< Owned consumer.
    std::unique_ptr<com::EventConsumerSet<SyncRunner<Logger>::max_consumers>>
        wait_set_{};          ///< Owned wait set.
    Logger* logger_{nullptr}; ///< Borrowed logger; never owned.
};

} // namespace nexigen::synchro::detail

namespace nexigen::synchro {

/// @brief Create the consumer, the wait set, and attach the consumer.
/// @param node Node that must outlive the runner.
/// @param config Consumer configuration (service, grid, latency, watchdog).
/// @param logger Logger receiving lifecycle and anomaly records.
/// @param meter Meter receiving the consumer instruments.
/// @return Heap runner with the consumer attached, or a structured `SyncError`.
template <logging::concepts::Logger Logger>
SyncResult<std::unique_ptr<SyncRunner<Logger>>>
SyncRunner<Logger>::create(com::Node& node, const SyncConsumerConfig& config, Logger& logger,
                           metrics::Meter& meter) noexcept {
    return detail::SyncRunnerImpl<Logger>::create(node, config, logger, meter);
}

/// @brief Detach the consumer and destroy both owned objects.
template <logging::concepts::Logger Logger> SyncRunner<Logger>::~SyncRunner() = default;

/// @brief Wrap an already constructed opaque implementation.
/// @param impl Owned implementation state.
template <logging::concepts::Logger Logger>
SyncRunner<Logger>::SyncRunner(std::unique_ptr<detail::SyncRunnerImpl<Logger>> impl) noexcept
    : impl_(std::move(impl)) {}

/// @brief Wait once, drain on events, and check the watchdog on timeout.
/// @return The wait outcome, or a transport/clock error.
template <logging::concepts::Logger Logger>
SyncResult<com::WaitOutcome> SyncRunner<Logger>::run_once() noexcept {
    return impl_->run_once();
}

/// @brief Run the bounded loop until stop is requested.
/// @param stop Stop token from the application or a `WorkerThread` body.
template <logging::concepts::Logger Logger>
void SyncRunner<Logger>::run(std::stop_token stop) noexcept {
    impl_->run(stop);
}

/// @brief Interrupt a pending wait from any thread.
template <logging::concepts::Logger Logger> void SyncRunner<Logger>::wake_up() noexcept {
    impl_->wake_up();
}

/// @brief The owned consumer.
/// @return Mutable consumer reference.
template <logging::concepts::Logger Logger>
SyncConsumer<Logger>& SyncRunner<Logger>::consumer() noexcept {
    return impl_->consumer();
}

/// @brief The owned consumer.
/// @return Const consumer reference.
template <logging::concepts::Logger Logger>
const SyncConsumer<Logger>& SyncRunner<Logger>::consumer() const noexcept {
    return impl_->consumer();
}

/// @brief The owned wait set.
/// @return Mutable set reference.
template <logging::concepts::Logger Logger>
com::EventConsumerSet<SyncRunner<Logger>::max_consumers>& SyncRunner<Logger>::wait_set() noexcept {
    return impl_->wait_set();
}

/// @brief The owned wait set.
/// @return Const set reference.
template <logging::concepts::Logger Logger>
const com::EventConsumerSet<SyncRunner<Logger>::max_consumers>&
SyncRunner<Logger>::wait_set() const noexcept {
    return impl_->wait_set();
}

/// @brief Consumer statistics snapshot.
/// @return Copy of the consumer counters.
template <logging::concepts::Logger Logger>
SyncConsumerStats SyncRunner<Logger>::stats() const noexcept {
    return impl_->stats();
}

/// @brief Render the cold-path diagnostic string.
/// @return Deterministic runner summary.
template <logging::concepts::Logger Logger> std::string SyncRunner<Logger>::to_string() const {
    return impl_->to_string();
}

} // namespace nexigen::synchro
