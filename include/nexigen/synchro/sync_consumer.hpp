// nexigen::synchro — synchronization consumer declaration surface
// (change add-synchro-event-sync; spec synchro/consumer; design D7/D8/D10/D13;
// change synchro-header-compile-surface, ADR 0053).
//
// SyncConsumer wraps one com::EventConsumer<SyncPayload> (EventConsumer is
// final, so this is a separate IEventConsumer) and adds three layers on top of
// the transport:
//   1. logical phase continuity (SyncTracker),
//   2. latency measurement and late-event policy,
//   3. phase-handler dispatch and a watchdog.
//
// This header is a declaration surface: endpoint, handlers, tracker, metrics
// and template definitions live in the installed COM-only definitions-support
// header `nexigen/synchro/detail/sync_consumer_impl.hpp`. A translation unit
// that creates or calls the consumer includes that support header;
// declaration-only consumers keep this lightweight surface.
//
// It owns no thread. An EventConsumerSet or an application loop calls drain(),
// and every callback runs on that calling thread.
#pragma once

#include <chrono>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <nexigen/com/event/i_event_consumer.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/synchro/sync_consumer_config.hpp>
#include <nexigen/synchro/sync_consumer_state.hpp>
#include <nexigen/synchro/sync_consumer_stats.hpp>
#include <nexigen/synchro/sync_context.hpp>
#include <nexigen/synchro/sync_error.hpp>

namespace nexigen::com {
class Node;
} // namespace nexigen::com

namespace nexigen::metrics {
class Meter;
} // namespace nexigen::metrics

namespace nexigen::synchro {

namespace detail {

/// @brief Opaque consumer state and definitions owned by the support header.
///
/// Defined in `nexigen/synchro/detail/sync_consumer_impl.hpp` (installed
/// COM-only definitions support, not public API).
/// @note Spec `synchro/consumer`, requirement "Consumer and runner headers are
///       declaration surfaces with installed definitions support".
template <logging::concepts::Logger Logger> class SyncConsumerImpl;

} // namespace detail

/// @brief Consumer of one synchronization channel with phase handlers.
///
/// The consumer validates every delivered payload against its configured grid,
/// reconciles transport loss with generator skips, measures IPC and end-to-end
/// latency, applies the late-event policy, and dispatches registered handlers.
/// It also maintains the `Unsynced`/`Locked` watchdog state.
///
/// @tparam Logger Logger type satisfying `logging::concepts::Logger`; defaults
///         to `logging::NullLogger`.
/// @note Spec `synchro/consumer`, requirement "Consumer endpoint and set
///       attachment".
/// @note The method bodies require the installed definitions-support header
///       `nexigen/synchro/detail/sync_consumer_impl.hpp`.
/// @warning The logger and meter must outlive the consumer. The meter must be
///          dedicated to this channel.
/// @warning Statistics and handler registration are single-threaded: use the
///          runner thread (or the `drain()` caller) only.
template <logging::concepts::Logger Logger = logging::NullLogger>
class SyncConsumer final : public com::IEventConsumer {
public:
    /// @brief Handler invoked for one accepted synchronization event.
    using Handler = std::function<void(const SyncContext&)>;

    /// @brief Create the consumer, its handler table, metrics, and transport.
    ///
    /// @param node Node that must outlive the consumer.
    /// @param config Service, expected grid, latency budget, and watchdog windows.
    /// @param logger Logger receiving lifecycle and anomaly records; must
    ///        outlive the consumer.
    /// @param meter Meter receiving the seven consumer instruments; must
    ///        outlive the consumer and be dedicated to this channel.
    /// @return Heap consumer in `Unsynced`, or a structured `SyncError`.
    /// @note Spec `synchro/consumer`, requirements "Consumer endpoint and set
    ///       attachment" and "Consumer observability".
    [[nodiscard]] static SyncResult<std::unique_ptr<SyncConsumer>>
    create(com::Node& node, const SyncConsumerConfig& config, Logger& logger,
           metrics::Meter& meter) noexcept;

    /// @brief Destroy the transport endpoint and the handler table.
    ~SyncConsumer() override;

    /// @brief Copy construction is deleted: callbacks capture the object address.
    SyncConsumer(const SyncConsumer&) = delete;
    /// @brief Copy assignment is deleted: callbacks capture the object address.
    SyncConsumer& operator=(const SyncConsumer&) = delete;
    /// @brief Move construction is deleted: callbacks capture the object address.
    SyncConsumer(SyncConsumer&&) = delete;
    /// @brief Move assignment is deleted: callbacks capture the object address.
    SyncConsumer& operator=(SyncConsumer&&) = delete;

    /// @brief Drain every queued event through the handlers.
    /// @return Empty status, or the first transport receive failure.
    /// @note Spec `synchro/consumer`, requirement "Consumer endpoint and set
    ///       attachment".
    [[nodiscard]] com::Status drain() noexcept override;

    /// @brief Consume pending listener activations without blocking.
    /// @return Empty status, or the mapped listener error.
    [[nodiscard]] com::Status consume_activation() noexcept override;

#if defined(NEXIGEN_SYNCHRO_TESTING)
    /// @brief Feed one transport loss observation to the normal loss path.
    ///
    /// Compiled only into the test target so the duplicate, reset, restart, and
    /// gap counters can be exercised without synthesizing transport faults.
    ///
    /// @param info Loss record forwarded to `handle_loss`.
    /// @note Test-only surface; absent from production builds.
    void inject_loss(const com::LossInfo& info) noexcept;
#endif

    /// @brief Listener used by an `EventConsumerSet`.
    /// @return Borrowed listener; it must outlive the attachment.
    /// @note Spec `synchro/consumer`, requirement "Consumer endpoint and set
    ///       attachment".
    [[nodiscard]] const com::EventListener& listener() const noexcept override;

    /// @brief Whether this consumer is attached to a set.
    /// @return `true` while set-attached.
    /// @note Spec `synchro/consumer`, requirement "Consumer endpoint and set
    ///       attachment".
    [[nodiscard]] bool attached_to_set() const noexcept override;

    /// @brief Mark or clear the set-attached state.
    /// @param attached New attachment state.
    /// @note Spec `synchro/consumer`, requirement "Consumer endpoint and set
    ///       attachment".
    void set_attached_to_set(bool attached) noexcept override;

    /// @brief Number of delivered events.
    /// @return Cumulative delivered count.
    /// @note Spec `synchro/consumer`, requirement "Consumer endpoint and set
    ///       attachment".
    [[nodiscard]] std::uint64_t received() const noexcept override;

    /// @brief Register a handler invoked for every accepted phase.
    /// @param handler Callable taking a `const SyncContext&`; registration may
    ///        allocate, dispatch never does.
    /// @return Empty status, or `Lifecycle`/`InvalidConfig` when the table is
    ///         unavailable.
    /// @note Spec `synchro/consumer`, requirement "Phase handler dispatch".
    [[nodiscard]] SyncStatus on_any_phase(Handler handler) noexcept;

    /// @brief Register a handler for one phase index.
    /// @param phase_index Zero-based phase index inside the cycle.
    /// @param handler Callable taking a `const SyncContext&`.
    /// @return Empty status, or `InvalidConfig` for an out-of-range index.
    /// @note Spec `synchro/consumer`, requirement "Phase handler dispatch".
    [[nodiscard]] SyncStatus on_phase(std::uint32_t phase_index, Handler handler) noexcept;

    /// @brief Register a handler for phase zero of every cycle.
    /// @param handler Callable taking a `const SyncContext&`.
    /// @return Empty status, or `InvalidConfig` when the table is unavailable.
    /// @note Spec `synchro/consumer`, requirement "Phase handler dispatch";
    ///       `on_cycle_start` is an alias for `on_phase(0, ...)`.
    [[nodiscard]] SyncStatus on_cycle_start(Handler handler) noexcept;

    /// @brief Check the watchdog against an explicit raw instant.
    ///
    /// Transitions to `Unsynced`, increments the loss counter, and logs an
    /// error when the first lock or the last accepted event is overdue. Repeated
    /// checks after the transition report nothing until synchronization is
    /// reacquired.
    ///
    /// @param now_ns Current raw-monotonic instant.
    /// @return `true` when this call reported a new synchronization loss.
    /// @note Spec `synchro/consumer`, requirement "Synchronization watchdog".
    bool check_sync_loss(std::uint64_t now_ns) noexcept;

    /// @brief Read the raw clock and check the watchdog.
    /// @return `true` when a new synchronization loss was reported; `false` on
    ///         a healthy lock, an already-reported loss, or a clock fault.
    /// @note Spec `synchro/consumer`, requirement "Synchronization watchdog".
    bool check_timeout() noexcept;

    /// @brief Absolute raw instant at which the watchdog expires.
    /// @return Deadline derived from the last accepted event or from creation.
    /// @note Spec `synchro/consumer`, requirement "Synchronization watchdog".
    [[nodiscard]] std::uint64_t watchdog_deadline_ns() const noexcept;

    /// @brief Milliseconds until the watchdog expires, clamped for `wait_for`.
    ///
    /// Rounds up so the wait never wakes early, and clamps to `[1, 1000]` ms to
    /// avoid a zero-timeout busy loop and an unbounded sleep.
    ///
    /// @return Wait budget for `EventConsumerSet::wait_for`.
    /// @note Spec `synchro/consumer`, requirement "SyncRunner loop"; task 6.3.
    [[nodiscard]] std::chrono::milliseconds next_wait_timeout() const noexcept;

    /// @brief Current synchronization lock state (acquire load).
    /// @return `Locked` or `Unsynced`.
    /// @note Spec `synchro/consumer`, requirement "Synchronization watchdog".
    [[nodiscard]] SyncConsumerState state() const noexcept;

    /// @brief Dispatch-thread statistics snapshot.
    /// @return Copy of the counters as last written by the dispatch thread.
    /// @warning Reading while another thread drains is a data race by design.
    /// @note Spec `synchro/consumer`, requirement "Consumer observability".
    [[nodiscard]] SyncConsumerStats stats() const noexcept;

    /// @brief Render the cold-path diagnostic string.
    /// @return Deterministic consumer summary.
    /// @note Spec `synchro/consumer`, requirement "Consumer observability".
    [[nodiscard]] std::string to_string() const override;

private:
    friend class detail::SyncConsumerImpl<Logger>;

    /// @brief Wrap an already constructed opaque implementation.
    /// @param impl Owned implementation state.
    explicit SyncConsumer(std::unique_ptr<detail::SyncConsumerImpl<Logger>> impl) noexcept;

    std::unique_ptr<detail::SyncConsumerImpl<Logger>> impl_; ///< Opaque consumer state.
};

} // namespace nexigen::synchro

/// @brief Formats a consumer as its diagnostic string.
/// @tparam Logger Logger type of the formatted consumer.
template <nexigen::logging::concepts::Logger Logger>
struct std::formatter<nexigen::synchro::SyncConsumer<Logger>> : std::formatter<std::string_view> {
    /// @brief Write the consumer diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param consumer Consumer to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::synchro::SyncConsumer<Logger>& consumer, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(consumer.to_string(), ctx);
    }
};
