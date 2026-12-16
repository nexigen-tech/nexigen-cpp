/// @file
/// @brief Heap-only telemetry infrastructure declaration surface.
///
/// `TelemetryCore<Policy, TracerCapacity, TracerThreads>` is the heap-only
/// infrastructure service composing logging, metrics, tracing, chrono and
/// signal ownership for a stateless policy. This header is a declaration
/// surface: the runtime state and member definitions live in the installed
/// definitions-support header `nexigen/app/detail/telemetry_core_impl.hpp`
/// and the library compiles the built-in policy instantiations.
///
/// A custom policy includes `nexigen/app/detail/telemetry_core_impl.hpp` in the
/// one translation unit that instantiates the infrastructure. Built-in
/// policies link the library instantiations; the factory declarations carry
/// matching `extern template` declarations. The stop atomic and the run loop
/// stay direct, allocation-free and lock-free.
///
/// @note Spec `app/application`, requirement "Heap-only infrastructure
///       factory".
/// @note Spec `app/compile-surface`, requirement "The TelemetryCore header is
///       a budgeted declaration surface".
#pragma once

#include <atomic>
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nexigen/app/stop_reason.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::chrono {
class TimeBaseClient;
} // namespace nexigen::chrono

namespace nexigen::logging {
struct Settings;
} // namespace nexigen::logging

namespace nexigen::metrics {
class Meter;
class MetricProvider;
struct Settings;
} // namespace nexigen::metrics

namespace nexigen::tracing {
struct Settings;
template <std::size_t ShardCapacity, std::size_t MaxThreads> class Tracer;
template <std::size_t ShardCapacity, std::size_t MaxThreads> class TracerProvider;
} // namespace nexigen::tracing

namespace nexigen::app {

struct CommandLineOptions;
struct Settings;

namespace policies {

struct ConsolePolicy;
struct FilePolicy;
struct NullPolicy;
struct SharedNodeProvider;
template <char A, char B, char C, char D, class NodeProvider> struct Iceoryx2Policy;

/// @brief Canonical tag of the library-instantiated Iceoryx2 policy.
using BuiltInIceoryx2Policy = Iceoryx2Policy<'I', 'C', 'E', 'X', SharedNodeProvider>;

} // namespace policies

namespace detail {
template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
class TelemetryCoreImpl;
} // namespace detail

/// @brief Stateless policy contract: component types plus static emplacement hooks.
///
/// A policy names the three telemetry component types and provides the static
/// hooks that construct them into the infrastructure's optionals. Every hook is
/// `noexcept` and returns `core::Status`; the logger, metrics-sink and trace-sink
/// hooks also receive the application name. The time base is not a policy
/// component: it is the mandatory daemon every application attaches to. A policy
/// holds no runtime state.
///
/// @tparam Policy Candidate policy type checked for the nested aliases and the
///         three static hooks.
/// @note Spec `app/application`, requirement "Stateless infrastructure policy".
/// @note Cold path only: the hooks run once during `TelemetryCore::initialize`.
template <class Policy>
concept TelemetryCorePolicy =
    requires(std::optional<typename Policy::Logger>& logger,
             std::optional<typename Policy::MetricsSink>& metrics_sink,
             std::optional<typename Policy::TraceSink>& trace_sink,
             const logging::Settings& logging_settings, const metrics::Settings& metrics_settings,
             const tracing::Settings& tracing_settings, const TelemetryIdentity& identity) {
        typename Policy::Logger;
        typename Policy::MetricsSink;
        typename Policy::TraceSink;
        {
            Policy::emplace_logger(logger, logging_settings, identity)
        } noexcept -> std::same_as<core::Status>;
        {
            Policy::emplace_metrics_sink(metrics_sink, metrics_settings, identity)
        } noexcept -> std::same_as<core::Status>;
        {
            Policy::emplace_trace_sink(trace_sink, tracing_settings, identity)
        } noexcept -> std::same_as<core::Status>;
        {
            logger->bind_meter(static_cast<metrics::Meter*>(nullptr))
        } noexcept -> std::same_as<core::Status>;
    };

/// @brief Forward declaration of the heap-only infrastructure service.
///
/// @tparam Policy Stateless policy type satisfying `TelemetryCorePolicy`.
/// @tparam TracerCapacity Ring capacity forwarded to `tracing::TracerProvider`.
/// @tparam TracerThreads Per-thread lane count forwarded to the tracer provider.
template <class Policy, std::size_t TracerCapacity = 256, std::size_t TracerThreads = 8>
class TelemetryCore;

/// @brief Heap-only infrastructure service composing logging, metrics, tracing and time.
///
/// An application owns exactly one `TelemetryCore` through
/// `make_telemetry_core<Policy>()` and uses it as the provider of logging,
/// metrics, tracing and chrono. The constructor is private, so automatic and
/// static objects are impossible; the factory allocates once on the cold path.
/// Only one infrastructure (of any policy) may hold process-global signal
/// ownership at a time. The type is non-copyable and non-movable because it owns
/// threads and borrowed component relationships; the runtime state lives behind
/// an opaque `detail::TelemetryCoreImpl` pointer so this header stays a
/// declaration surface.
///
/// @tparam Policy Stateless policy type constrained by `TelemetryCorePolicy`.
/// @tparam TracerCapacity Ring capacity of the `tracing::TracerProvider`.
/// @tparam TracerThreads Per-thread lane count of the tracer provider.
/// @note Spec `app/application`, requirement "Heap-only infrastructure factory".
/// @note Spec `app/application`, requirement "Stateless infrastructure policy".
/// @note Spec `app/application`, requirement "Initialization follows a fixed
///       order".
/// @note Spec `app/compile-surface`, requirement "The TelemetryCore header is
///       a budgeted declaration surface".
template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads> class TelemetryCore {
public:
    /// @brief Logger component type produced by `Policy::emplace_logger`.
    using Logger = typename Policy::Logger;
    /// @brief Metrics sink type produced by `Policy::emplace_metrics_sink`.
    using MetricsSink = typename Policy::MetricsSink;
    /// @brief Trace sink type produced by `Policy::emplace_trace_sink`.
    using TraceSink = typename Policy::TraceSink;
    /// @brief Tracer provider owned by this infrastructure.
    using TracerProvider = tracing::TracerProvider<TracerCapacity, TracerThreads>;
    /// @brief Tracer handle type returned by `tracer_for`.
    using TracerType = tracing::Tracer<TracerCapacity, TracerThreads>;

    /// @brief Copying is impossible: the infrastructure owns threads and signals.
    TelemetryCore(const TelemetryCore&) = delete;
    /// @brief Copy assignment is impossible: the infrastructure owns threads and signals.
    TelemetryCore& operator=(const TelemetryCore&) = delete;
    /// @brief Moving is impossible: the infrastructure owns threads and signals.
    TelemetryCore(TelemetryCore&&) = delete;
    /// @brief Move assignment is impossible: the infrastructure owns threads and signals.
    TelemetryCore& operator=(TelemetryCore&&) = delete;

    /// @brief Shut down when initialization succeeded; otherwise do nothing.
    ///
    /// Faults are swallowed because a destructor cannot report them; call
    /// `shutdown()` explicitly to observe the flush status.
    ~TelemetryCore();

    /// @brief Claim signals, build components, and start the watcher.
    ///
    /// Claims process-global signal ownership, blocks `SIGINT`, `SIGTERM` and
    /// `SIGHUP`, builds the chrono provider, logger, chrono worker, metrics
    /// provider and tracer provider in that order, then starts the signal
    /// watcher. A failure at any step rolls back partial state, restores the
    /// previous mask, releases ownership and returns the failure status.
    /// Repeated calls on this instance are idempotent.
    ///
    /// @param settings Merged settings applied to every component.
    /// @return OK when initialized (or already initialized); `Conflict` when
    ///         another infrastructure owns the signals; `NotInitialized` after
    ///         `shutdown()` began; `SystemError` on a mask or required
    ///         thread-attribute failure; otherwise the failing component status.
    /// @note Spec `app/application`, requirement "Initialization follows a fixed
    ///       order".
    /// @note Spec `app/application`, requirement "Process-global signal
    ///       ownership guard".
    /// @note Cold path only; never called from a tick.
    [[nodiscard]] core::Status initialize(const Settings& settings) noexcept;

    /// @brief Load command-line settings and initialize through the existing path.
    ///
    /// Loading is fail-fast: on a loader diagnostic this returns the failure
    /// without claiming signals or creating components, while `loaded` keeps the
    /// best-effort settings and diagnostics. Help is a caller action and is
    /// rejected as an initialization input.
    ///
    /// @param options Parsed command line; a set help flag is rejected.
    /// @param loaded Destination carrying the loaded settings even on failure.
    /// @return `InvalidArgument` when help was requested or no settings directory
    ///         was supplied; otherwise the loader status; otherwise the result of
    ///         `initialize(loaded)`.
    /// @note Spec `app/application`, requirement "Initialization follows a fixed
    ///       order".
    /// @note Spec `app/command-line`, requirement "At least one settings
    ///       directory is required".
    /// @note Cold path only.
    [[nodiscard]] core::Status initialize(const CommandLineOptions& options,
                                          Settings& loaded) noexcept;

    /// @brief Run the caller's tick until a stop is requested.
    ///
    /// A bool-returning tick requests a host stop when it yields false and the
    /// loop stops before calling it again; a void tick runs until a signal or an
    /// explicit `request_stop` call. The loop performs no allocation and no
    /// locking; the time-base gate is delegated to the compiled `begin_tick`
    /// member.
    ///
    /// @tparam Tick Callable invoked as `tick()`; a `bool` return value makes it
    ///         a host-stop source.
    /// @param tick Callback executed once per iteration on the caller's thread.
    /// @return The first recorded stop reason, or `None` if the loop never saw a
    ///         request.
    /// @note Spec `app/application`, requirement "Run loop observes the stop
    ///       request".
    /// @note Signal delivery is observed through the watcher thread's atomic
    ///       stop reason, not through the caller's signal mask.
    template <class Tick> [[nodiscard]] StopReason run(Tick&& tick) noexcept {
        while (!stop_requested()) {
            if (!begin_tick()) {
                request_stop(StopReason::TimeBaseLost);
                break;
            }
            if constexpr (std::is_invocable_r_v<bool, Tick&>) {
                if (!tick()) {
                    request_stop(StopReason::Requested);
                    break;
                }
            } else {
                tick();
            }
        }
        return stop_reason();
    }

    /// @brief Record the first stop cause; later requests leave it unchanged.
    ///
    /// `None` is ignored so it can never overwrite a real cause. Safe to call
    /// from the signal watcher and the host thread concurrently.
    ///
    /// @param reason Cause to record; ignored when `None`.
    /// @note Spec `app/application`, scenario "First stop reason wins".
    void request_stop(StopReason reason) noexcept {
        if (reason == StopReason::None) {
            return;
        }
        StopReason expected = StopReason::None;
        static_cast<void>(stop_reason_.compare_exchange_strong(
            expected, reason, std::memory_order_acq_rel, std::memory_order_relaxed));
    }

    /// @brief Whether any stop cause has been recorded.
    ///
    /// @return `true` once a non-`None` reason is visible.
    /// @note Spec `app/application`, requirement "Run loop observes the stop
    ///       request". Acquire load; allocation-free and lock-free.
    [[nodiscard]] bool stop_requested() const noexcept {
        return stop_reason_.load(std::memory_order_acquire) != StopReason::None;
    }

    /// @brief The recorded stop cause.
    ///
    /// @return The first reason recorded, or `None` when no stop was requested.
    /// @note Spec `app/application`, scenario "First stop reason wins".
    [[nodiscard]] StopReason stop_reason() const noexcept {
        return stop_reason_.load(std::memory_order_acquire);
    }

    /// @brief Stop and flush every component, keeping their storage alive.
    ///
    /// Stops the signal watcher, drains the logger, logs exactly one final
    /// record carrying the stop reason, then quiesces tracing, quiesces metrics,
    /// flushes the logger once more, and quiesces the logger. Storage and sinks
    /// are **not** destroyed here: handles stay valid until the `TelemetryCore`
    /// object is destroyed. Repeated calls after the first perform no work.
    ///
    /// @return OK, or the first failure encountered; the remaining steps still
    ///         run.
    /// @note Spec `app/application`, requirement "Shutdown is idempotent and
    ///       flushes in order".
    /// @note Cold path only.
    [[nodiscard]] core::Status shutdown() noexcept;

    /// @brief Access the application logger.
    ///
    /// @return The logger built at initialization; `NotInitialized` before a
    ///         successful `initialize` and after `shutdown()` began.
    /// @note Spec `app/application`, requirement "TelemetryCore exposes logger,
    ///       metric and tracer factories".
    [[nodiscard]] core::Result<Logger*> logger() noexcept;

    /// @brief Access the metrics provider.
    ///
    /// @return The provider built at initialization; `NotInitialized` before a
    ///         successful `initialize` and after `shutdown()` began.
    /// @note Spec `app/application`, requirement "TelemetryCore exposes logger,
    ///       metric and tracer factories".
    [[nodiscard]] core::Result<metrics::MetricProvider*> metrics() noexcept;

    /// @brief Access the tracer provider.
    ///
    /// @return The provider built at initialization; `NotInitialized` before a
    ///         successful `initialize` and after `shutdown()` began.
    /// @note Spec `app/application`, requirement "TelemetryCore exposes logger,
    ///       metric and tracer factories".
    [[nodiscard]] core::Result<TracerProvider*> tracer() noexcept;

    /// @brief Access the attached time base.
    ///
    /// @return Reference to the client handle attached at initialization.
    /// @warning Only valid after a successful `initialize`.
    /// @note Spec `app/application`, requirement "TelemetryCore exposes logger,
    ///       metric and tracer factories".
    [[nodiscard]] chrono::TimeBaseClient& chrono() noexcept;

    /// @brief Create or fetch a meter through the metrics provider.
    ///
    /// @param name Meter name.
    /// @param version Meter version string.
    /// @return The meter handle on success; `NotInitialized` before a successful
    ///         `initialize` and after `shutdown()` began.
    /// @note Spec `app/application`, requirement "TelemetryCore exposes logger,
    ///       metric and tracer factories".
    [[nodiscard]] core::Result<metrics::Meter*> meter(std::string_view name,
                                                      std::string_view version) noexcept;

    /// @brief Create or fetch a tracer through the tracer provider.
    ///
    /// @param scope Tracer scope name.
    /// @return The tracer handle on success; `NotInitialized` before a
    ///         successful `initialize` and after `shutdown()` began.
    /// @note Spec `app/application`, requirement "TelemetryCore exposes logger,
    ///       metric and tracer factories".
    [[nodiscard]] core::Result<TracerType*> tracer_for(std::string_view scope) noexcept;

private:
    /// @brief Private constructor: only `make_telemetry_core` may allocate one.
    TelemetryCore() noexcept;

    /// @brief Check the attached time base for one run-loop iteration.
    ///
    /// @return `true` when the timestamp is available and the time base has not
    ///         reported `Lost`; `false` asks the run loop to record
    ///         `TimeBaseLost`.
    /// @note Cold-path compiled member; no allocation and no lock.
    [[nodiscard]] bool begin_tick() noexcept;

    /// @brief Factory access to the private constructor.
    ///
    /// @tparam P Policy of the infrastructure being allocated.
    /// @tparam C Tracer ring capacity.
    /// @tparam T Traced thread-lane count.
    /// @return The allocated infrastructure, or `SystemError` on allocation
    ///         failure.
    template <class P, std::size_t C, std::size_t T>
    friend core::Result<std::unique_ptr<TelemetryCore<P, C, T>>> make_telemetry_core() noexcept;

    std::unique_ptr<detail::TelemetryCoreImpl<Policy, TracerCapacity, TracerThreads>> impl_{};
    /// @brief First recorded stop cause; cache-line isolated from the latch.
    alignas(64) std::atomic<StopReason> stop_reason_{StopReason::None};
};

/// @brief Heap-only factory for a `TelemetryCore`.
///
/// The private constructor makes automatic and static `TelemetryCore` objects
/// impossible: this factory is the only construction path and it allocates the
/// thin facade and its opaque implementation on the cold path, reporting either
/// allocation failure as `SystemError` without leaking.
///
/// @tparam Policy Stateless policy type satisfying `TelemetryCorePolicy`.
/// @tparam TracerCapacity Ring capacity of the tracer provider.
/// @tparam TracerThreads Per-thread lane count of the tracer provider.
/// @return A fully constructed infrastructure on the heap, or `SystemError` when
///         the allocation fails (never `std::terminate`).
/// @note Spec `app/application`, requirement "Heap-only infrastructure factory".
/// @note The returned pointer must be initialized before use and destroyed
///       before the process exits so `shutdown()` can flush.
template <class Policy, std::size_t TracerCapacity = 256, std::size_t TracerThreads = 8>
[[nodiscard]] core::Result<std::unique_ptr<TelemetryCore<Policy, TracerCapacity, TracerThreads>>>
make_telemetry_core() noexcept;

/// @brief Built-in policy factory instantiations compiled by the library.
///
/// These declarations suppress implicit instantiation in a consumer; the
/// library provides the definitions from `src/app/telemetry_core.cpp` and the
/// COM-gated `src/app/telemetry_core_iceoryx2.cpp`.
extern template core::Result<std::unique_ptr<TelemetryCore<policies::ConsolePolicy, 256, 8>>>
make_telemetry_core<policies::ConsolePolicy, 256, 8>() noexcept;
extern template core::Result<std::unique_ptr<TelemetryCore<policies::FilePolicy, 256, 8>>>
make_telemetry_core<policies::FilePolicy, 256, 8>() noexcept;
extern template core::Result<std::unique_ptr<TelemetryCore<policies::NullPolicy, 256, 8>>>
make_telemetry_core<policies::NullPolicy, 256, 8>() noexcept;
extern template core::Result<
    std::unique_ptr<TelemetryCore<policies::BuiltInIceoryx2Policy, 256, 8>>>
make_telemetry_core<policies::BuiltInIceoryx2Policy, 256, 8>() noexcept;

} // namespace nexigen::app
