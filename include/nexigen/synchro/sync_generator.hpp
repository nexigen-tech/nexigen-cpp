// nexigen::synchro — real-time phase generator declaration surface
// (change add-synchro-event-sync; spec synchro/generator; design D2/D4/D5/D6/D10/D13;
// change synchro-header-compile-surface, ADR 0053).
//
// SyncGenerator publishes one event per phase on an absolute CLOCK_MONOTONIC_RAW
// grid. Every deadline is derived from the resolved start instant and the
// absolute phase index, so a missed wake-up never moves the grid. The worker
// sleeps in ppoll on a private eventfd until the final spin_threshold_ns, then
// spins on the raw clock; stop() writes the eventfd through a stop callback.
//
// This header is a declaration surface: the former state, helpers, publication
// loop and template definitions live in the installed COM-only
// definitions-support header
// `nexigen/synchro/detail/sync_generator_impl.hpp`. A translation unit that
// creates, starts or otherwise calls the generator includes that support
// header; declaration-only consumers keep this lightweight surface.
//
// LIFETIME: the type is non-copyable and non-movable (the producer, the worker,
// and the eventfd are address-bound). create() is the only construction path and
// returns a heap object. The caller-supplied Logger and metrics::Meter must
// outlive the generator; the generator keeps no ownership of either.
#pragma once

#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>

#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/synchro/sync_config.hpp>
#include <nexigen/synchro/sync_error.hpp>
#include <nexigen/synchro/sync_generator_stats.hpp>
#include <nexigen/synchro/sync_state.hpp>

namespace nexigen::com {
class Node;
} // namespace nexigen::com

namespace nexigen::metrics {
class Meter;
} // namespace nexigen::metrics

namespace nexigen::synchro {

namespace detail {

/// @brief Opaque generator state and definitions owned by the support header.
///
/// Defined in `nexigen/synchro/detail/sync_generator_impl.hpp` (installed
/// COM-only definitions support, not public API).
/// @note Spec `synchro/generator`, requirement "The generator header is a
///       declaration surface with installed definitions support".
template <logging::concepts::Logger Logger> class SyncGeneratorImpl;

} // namespace detail

/// @brief Publishes phase-aligned synchronization events on one `com` channel.
///
/// The generator owns one `EventProducer<SyncPayload>` and one real-time worker.
/// Creation validates the configuration and registers every metric before any
/// transport port is opened. `start()` resolves the configured start policy,
/// `start_at()` applies a one-shot target, and `stop()` interrupts the wait and
/// joins the worker.
///
/// @tparam Logger Logger type satisfying `logging::concepts::Logger`; defaults
///         to `logging::NullLogger`.
/// @note Spec `synchro/generator`, requirement "Generator lifecycle and
///       ownership".
/// @note The method bodies require the installed definitions-support header
///       `nexigen/synchro/detail/sync_generator_impl.hpp`.
/// @warning The logger and meter must outlive the generator. The meter must be
///          dedicated to this channel: the metric names are fixed and duplicate
///          registration fails.
/// @warning `proc_stats()` renders the transport endpoint and is a cold-path
///          diagnostic; `stats()` is a lock-free atomic snapshot safe to read
///          while the worker runs.
template <logging::concepts::Logger Logger = logging::NullLogger> class SyncGenerator {
public:
    /// @brief Create a generator after validating configuration and metrics.
    ///
    /// Registration order is configuration -> metrics -> transport, so a metric
    /// failure leaves no transport endpoint open.
    ///
    /// @param node Node that must outlive the generator.
    /// @param config Channel, start policy, spin window, and thread attributes.
    /// @param logger Logger receiving lifecycle and anomaly records; must
    ///        outlive the generator.
    /// @param meter Meter receiving the five generator instruments; must
    ///        outlive the generator and be dedicated to this channel.
    /// @return Heap generator in `Stopped`, or a structured `SyncError`.
    /// @note Spec `synchro/generator`, requirements "Generator lifecycle and
    ///       ownership" and "Generator observability".
    /// @note Spec `synchro/protocol`, requirement "Synchronization error model".
    [[nodiscard]] static SyncResult<std::unique_ptr<SyncGenerator>>
    create(com::Node& node, const SyncConfig& config, Logger& logger,
           metrics::Meter& meter) noexcept;

    /// @brief Stop the worker, join it, and close the wake eventfd.
    ~SyncGenerator();

    /// @brief Copy construction is deleted: the generator owns address-bound state.
    SyncGenerator(const SyncGenerator&) = delete;
    /// @brief Copy assignment is deleted: the generator owns address-bound state.
    SyncGenerator& operator=(const SyncGenerator&) = delete;
    /// @brief Move construction is deleted: the worker, producer, and eventfd are address-bound.
    SyncGenerator(SyncGenerator&&) = delete;
    /// @brief Move assignment is deleted: the worker, producer, and eventfd are address-bound.
    SyncGenerator& operator=(SyncGenerator&&) = delete;

    /// @brief Start a lifecycle from the configured start policy.
    ///
    /// Rejected while `Running` or `WaitingForStart`; a `Stopped` or `Faulted`
    /// generator starts a new lifecycle whose producer epoch and sequence are
    /// reset by the worker before the first publication.
    ///
    /// @return Empty status, or a `Lifecycle`, `Clock`, `Thread`, or
    ///         `InvalidConfig` error.
    /// @note Spec `synchro/generator`, requirement "Start and stop transitions".
    [[nodiscard]] SyncStatus start() noexcept;

    /// @brief Start a lifecycle at a one-shot target instant.
    ///
    /// The stored `SyncConfig` is not modified: only this start uses the target,
    /// subject to the configured alignment and past-target policy.
    ///
    /// @param target_time_ns Raw-monotonic target instant.
    /// @return Empty status, or a structured `SyncError`.
    /// @note Spec `synchro/generator`, requirement "Start and stop transitions".
    [[nodiscard]] SyncStatus start_at(std::uint64_t target_time_ns) noexcept;

    /// @brief Interrupt the wait, join the worker, and enter `Stopped`.
    ///
    /// Safe when the generator is already stopped. Must not be called from the
    /// worker itself.
    ///
    /// @note Spec `synchro/generator`, requirement "Start and stop transitions".
    void stop() noexcept;

    /// @brief Current lifecycle state (acquire load).
    /// @return Published state.
    /// @note Spec `synchro/generator`, requirement "Generator observability".
    [[nodiscard]] SyncState state() const noexcept;

    /// @brief Worker-written statistics snapshot.
    /// @return Lock-free copy of the counters as last written by the worker.
    /// @note Each field has exactly one writer (the worker), so the snapshot
    ///       may straddle one publication step but never races with it.
    /// @note Spec `synchro/generator`, requirement "Generator observability".
    [[nodiscard]] SyncGeneratorStats stats() const noexcept;

    /// @brief Diagnostics of the owned producer (cold path).
    /// @return Producer diagnostic string.
    /// @note Spec `synchro/generator`, requirement "Generator observability";
    ///       the transport endpoint renders its own cold-path state.
    [[nodiscard]] std::string proc_stats() const;

    /// @brief Render the cold-path diagnostic string.
    /// @return Deterministic generator summary.
    /// @note Spec `synchro/generator`, requirement "Generator observability".
    [[nodiscard]] std::string to_string() const;

private:
    friend class detail::SyncGeneratorImpl<Logger>;

    /// @brief Wrap an already constructed opaque implementation.
    /// @param impl Owned implementation state.
    explicit SyncGenerator(std::unique_ptr<detail::SyncGeneratorImpl<Logger>> impl) noexcept;

    std::unique_ptr<detail::SyncGeneratorImpl<Logger>> impl_; ///< Opaque generator state.
};

} // namespace nexigen::synchro

/// @brief Formats a generator as its diagnostic string.
/// @tparam Logger Logger type of the formatted generator.
template <nexigen::logging::concepts::Logger Logger>
struct std::formatter<nexigen::synchro::SyncGenerator<Logger>> : std::formatter<std::string_view> {
    /// @brief Write the generator diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param generator Generator to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::synchro::SyncGenerator<Logger>& generator, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(generator.to_string(), ctx);
    }
};
