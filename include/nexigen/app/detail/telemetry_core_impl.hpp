/// @file
/// @brief Definitions-support header for `TelemetryCore<Policy, ...>`.
///
/// A policy that is not built in includes this installed header in the one
/// translation unit that instantiates `TelemetryCore<CustomPolicy, ...>` and
/// `make_telemetry_core<CustomPolicy, ...>`. It holds the signal watcher and
/// process-global signal owner, the opaque `detail::TelemetryCoreImpl` runtime
/// state and the out-of-line `TelemetryCore` member definitions; the public
/// `nexigen/app/telemetry_core.hpp` stays a declaration surface. The built-in
/// policies are instantiated by the library. This header is COM-free and is
/// installed as definitions support, not public API.
///
/// @note Spec `app/compile-surface`, requirement "A user-defined policy is
///       supported through a documented definitions unit".
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <pthread.h>
#include <signal.h>

#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/diagnostic_forwarder.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/core/diagnostic_event.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/concepts/quiescable_logger_concept.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/concepts/metric_sink_concept.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/tracing/concepts/tracer_concept.hpp>
#include <nexigen/tracing/tracer.hpp>
#include <nexigen/tracing/tracer_provider.hpp>
#include <nexigen/tracing/detail/tracer_provider_impl.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::app {

struct CommandLineOptions;

namespace detail {

/// @brief Non-template process-global signal ownership token.
///
/// Holds the address of the one initialized `TelemetryCore` (of any policy),
/// or null. `alignas(64)` keeps the contended CAS off neighbouring state; this
/// is control-plane state only, never touched by a tick or sink.
///
/// @note Spec `app/application`, requirement "Process-global signal ownership
///       guard". Acquisition and release are cold path only.
alignas(64) inline std::atomic<const void*> signal_owner{nullptr};

/// @brief Dedicated `signalfd` watcher translating signals into stop requests.
///
/// The owning `TelemetryCore` blocks `SIGINT`, `SIGTERM` and `SIGHUP` before
/// any worker starts; this watcher is then the only consumer of those signals
/// and calls `Target::request_stop` with `Sigint`, `Sigterm` or `Sighup`.
/// Application code never runs here. The type is non-copyable and non-movable
/// because it directly owns a signalfd descriptor and one background worker;
/// the compiled implementation owns the descriptor and joins the worker before
/// closing the descriptor. The opaque state is allocated lazily on the cold
/// `start` path, so default construction stays allocation-free.
///
/// @note Spec `app/application`, requirement "SIGINT and SIGTERM request a
///       graceful stop".
/// @note Cold path only: one watcher thread that polls every 100 ms and runs no
///       application callbacks.
class SignalWatcher {
public:
    /// @brief Construct an inactive watcher (no descriptor, no thread).
    SignalWatcher() noexcept;

    /// @brief Copying is impossible: the watcher owns a descriptor and a thread.
    SignalWatcher(const SignalWatcher&) = delete;

    /// @brief Copy assignment is impossible: the watcher owns a descriptor and a thread.
    SignalWatcher& operator=(const SignalWatcher&) = delete;

    /// @brief Moving is impossible: the watcher owns a descriptor and a thread.
    SignalWatcher(SignalWatcher&&) = delete;

    /// @brief Move assignment is impossible: the watcher owns a descriptor and a thread.
    SignalWatcher& operator=(SignalWatcher&&) = delete;

    /// @brief Stop and join the watcher, then close the descriptor.
    ~SignalWatcher();

    /// @brief Create the signalfd and start the watcher thread.
    ///
    /// A second start while a watcher is active or joinable is rejected before
    /// a descriptor or thread is created. On a worker-start failure the
    /// descriptor and dispatch state are rolled back.
    ///
    /// @tparam Target Type providing `request_stop(StopReason)`.
    /// @param target Receiver of the translated stop request; must outlive the
    ///        watcher.
    /// @param mask Signal mask to consume; the caller must already have blocked
    ///        `SIGINT`/`SIGTERM` (the watcher blocks nothing itself).
    /// @param spec Thread specification applied by the watcher on its own
    ///        thread before polling; an empty spec preserves inheritance.
    /// @return OK when the thread started; `Conflict` when a watcher is already
    ///         active or joinable; `SystemError` when `signalfd` fails; the
    ///         worker's status when the thread cannot start.
    /// @note Spec `app/application`, requirement "SIGINT and SIGTERM request a
    ///       graceful stop".
    /// @note Spec `app/settings`, requirement "Application settings carry the
    ///       background core pool".
    /// @warning `Target` and `mask` must outlive the watcher; the mask must be
    ///          blocked by the caller before any worker thread exists.
    template <class Target>
    [[nodiscard]] core::Status start(Target* target, const sigset_t& mask,
                                     const nexigen::runtime::ThreadSpec& spec) noexcept {
        return start_erased(target, mask, spec, [](void* receiver, StopReason reason) noexcept {
            static_cast<Target*>(receiver)->request_stop(reason);
        });
    }

    /// @brief Request a stop, join the watcher thread, close the descriptor.
    ///
    /// Safe to call when the watcher is inactive; the watcher does not release
    /// process-global signal ownership, which remains the infrastructure's job.
    ///
    /// @note Spec `app/application`, requirement "Shutdown is idempotent and
    ///       flushes in order".
    void stop() noexcept;

    /// @brief Whether a signalfd is currently installed.
    ///
    /// @return `true` while a descriptor is open (started and not yet stopped).
    [[nodiscard]] bool active() const noexcept;

    /// @brief Whether the watcher thread published its readiness snapshot.
    ///
    /// @return The worker's `ready()` flag.
    /// @note Spec `core/worker-thread`, requirement "Start publishes a readable
    ///       readiness snapshot".
    [[nodiscard]] bool thread_ready() const noexcept;

    /// @brief Diagnostic affinity snapshot of the watcher thread.
    ///
    /// @return The legacy 64-bit mask view of the applied affinity; CPUs above
    ///         63 are dropped by that diagnostic form.
    /// @note Spec `core/worker-thread`, requirement "WorkerThread keeps its
    ///       lifetime contract observable".
    [[nodiscard]] std::uint64_t thread_mask() const noexcept;

    /// @brief Startup attribute report of the watcher thread.
    ///
    /// @return The published `ThreadApplyReport`; safe to read after `start`.
    /// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
    ///       serializable startup snapshot".
    [[nodiscard]] const nexigen::runtime::ThreadApplyReport& thread_report() const noexcept;

private:
    /// @brief Type-erased signal-to-stop receiver.
    using StopDispatch = void (*)(void*, StopReason) noexcept;

    /// @brief Create the descriptor and start the watcher for one receiver.
    ///
    /// @param target Type-erased receiver pointer.
    /// @param mask Signal mask to consume.
    /// @param spec Thread specification applied on the watcher thread.
    /// @param dispatch Receiver callback translating each signal to a reason.
    /// @return OK when started, or the conflict/signalfd/worker failure.
    [[nodiscard]] core::Status start_erased(void* target, const sigset_t& mask,
                                            const nexigen::runtime::ThreadSpec& spec,
                                            StopDispatch dispatch) noexcept;

    /// @brief Compiled watcher state (signalfd, worker thread, dispatch).
    class Impl;
    std::unique_ptr<Impl> impl_{}; ///< Allocated lazily on the cold `start` path.
};

/// @brief Compiled runtime state behind one `TelemetryCoreImpl`.
///
/// Owns the non-template fixed infrastructure: the attached time-base client,
/// the pre-logger bootstrap diagnostics target and the clock detach. The state
/// is allocated lazily on the cold `initialize` path so default construction
/// and the heap-only factory keep their allocation count.
class TelemetryCoreRuntime {
public:
    /// @brief Construct an unattached runtime without allocating state.
    TelemetryCoreRuntime() noexcept;

    /// @brief Release the attached time-base client and compiled state.
    ~TelemetryCoreRuntime();

    /// @brief Copying is impossible: the runtime owns the attached segment.
    TelemetryCoreRuntime(const TelemetryCoreRuntime&) = delete;
    /// @brief Copy assignment is impossible: the runtime owns the attached segment.
    TelemetryCoreRuntime& operator=(const TelemetryCoreRuntime&) = delete;
    /// @brief Moving is impossible: the runtime owns stable-address state.
    TelemetryCoreRuntime(TelemetryCoreRuntime&&) = delete;
    /// @brief Move assignment is impossible: the runtime owns stable-address state.
    TelemetryCoreRuntime& operator=(TelemetryCoreRuntime&&) = delete;

    /// @brief Attach the time-base client and clock for the supplied settings.
    /// @param settings Merged settings carrying the chrono configuration.
    /// @return OK, or the mapped attach/clock failure.
    [[nodiscard]] core::Status attach_time_base(const Settings& settings) noexcept;

    /// @brief Rebind the time-base diagnostics consumer after the logger exists.
    /// @param binding Borrowed logger diagnostics consumer.
    void bind_time_base_diagnostics(core::DiagnosticBinding binding) noexcept;

    /// @brief Check the time base for one run-loop iteration.
    /// @return `true` when a timestamp exists and the base is not `Lost`.
    [[nodiscard]] bool begin_tick() noexcept;

    /// @brief Detach the clock and release the attached time-base client.
    void detach_time_base() noexcept;

    /// @brief Access the attached time-base client.
    /// @return Mutable client reference; valid after successful attach.
    [[nodiscard]] chrono::TimeBaseClient& chrono() noexcept;

private:
    /// @brief Compiled runtime state (time base, bootstrap diagnostics).
    class Impl;
    Impl* impl_{nullptr}; ///< Allocated lazily on the cold initialize path.
};

/// @brief Load command-line settings without pulling the parser into the support header.
///
/// Compiled in `src/app/telemetry_core.cpp`; shared by every policy
/// instantiation and kept non-template so the definitions support does not
/// include `app/command_line.hpp`.
///
/// @param options Parsed command line; a set help flag is rejected.
/// @param loaded Destination carrying the loaded settings even on failure.
/// @return Loader status, or `InvalidArgument` when help was requested.
[[nodiscard]] core::Status load_telemetry_core_settings(const CommandLineOptions& options,
                                                        Settings& loaded) noexcept;

/// @brief Opaque runtime state behind one `TelemetryCore` facade.
///
/// Owns the attached time base, logger, diagnostics adapter, metric and trace
/// sinks/providers, signal watcher and bootstrap diagnostics in the historical
/// declaration order so reverse-declaration teardown preserves the service
/// order. Initialization, rollback, shutdown, and accessor bodies live here so
/// the public header stays declarative.
///
/// @tparam Policy Stateless policy type satisfying `TelemetryCorePolicy`.
/// @tparam TracerCapacity Ring capacity of the tracer provider.
/// @tparam TracerThreads Per-thread lane count of the tracer provider.
template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
class TelemetryCoreImpl {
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
    /// @brief Owning facade type.
    using Owner = TelemetryCore<Policy, TracerCapacity, TracerThreads>;

    static_assert(TelemetryCorePolicy<Policy>,
                  "Policy must declare Logger/MetricsSink/TraceSink and static emplace hooks");
    static_assert(logging::concepts::Logger<Logger>,
                  "Policy::Logger must satisfy nexigen::logging::concepts::Logger");
    static_assert(logging::concepts::QuiescableLogger<Logger>,
                  "Policy::Logger must satisfy nexigen::logging::concepts::QuiescableLogger");
    static_assert(metrics::concepts::MetricSink<MetricsSink>,
                  "Policy::MetricsSink must satisfy metrics::concepts::MetricSink");
    static_assert(tracing::concepts::TraceSink<TraceSink>,
                  "Policy::TraceSink must satisfy tracing::concepts::TraceSink");

    /// @brief Initialize all components behind the owning facade.
    ///
    /// Preserves the historical fixed order, rollback, signal mask restoration
    /// and process-global owner release.
    ///
    /// @param owner Facade receiving signal stop requests.
    /// @param settings Merged settings applied to every component.
    /// @return OK or the failing status.
    [[nodiscard]] core::Status initialize(Owner& owner, const Settings& settings) noexcept {
        owner_ = &owner;
        if (initialized_) {
            return {};
        }
        if (shutdown_started_) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }

        const void* no_owner = nullptr;
        if (!detail::signal_owner.compare_exchange_strong(
                no_owner, static_cast<const void*>(owner_), std::memory_order_acq_rel,
                std::memory_order_relaxed)) {
            return std::unexpected(core::ErrorCode::Conflict);
        }

        sigset_t mask;
        sigemptyset(&mask);
        sigaddset(&mask, SIGINT);
        sigaddset(&mask, SIGTERM);
        sigaddset(&mask, SIGHUP);
        if (::pthread_sigmask(SIG_BLOCK, &mask, &previous_mask_) != 0) {
            detail::signal_owner.store(nullptr, std::memory_order_release);
            return std::unexpected(core::ErrorCode::SystemError);
        }

        // Build order: chrono is the time foundation (construct it deferred,
        // then the logger, then bind the logger and start the chrono worker),
        // then metrics, then tracing, then the signal watcher.
        if (const core::Status step = build_time_and_logging(settings); !step) {
            return step;
        }
        if (const core::Status step = build_metrics(settings); !step) {
            return step;
        }
        if (const core::Status step = bind_logging_meter(); !step) {
            return step;
        }
        if (const core::Status step = build_tracing(settings); !step) {
            return step;
        }

        nexigen::runtime::ThreadSpec signal_spec{};
        signal_spec.set_cpus(settings.background_cpus());
        if (const core::Status status = signals_.start(owner_, mask, signal_spec); !status) {
            return fail(status);
        }

        initialized_ = true;
        return {};
    }

    /// @brief Load command-line settings and initialize through the existing path.
    ///
    /// @param owner Facade receiving signal stop requests.
    /// @param options Parsed command line; a set help flag is rejected.
    /// @param loaded Destination carrying the loaded settings even on failure.
    /// @return Loader or initialization status.
    [[nodiscard]] core::Status initialize(Owner& owner, const CommandLineOptions& options,
                                          Settings& loaded) noexcept {
        const core::Status status = detail::load_telemetry_core_settings(options, loaded);
        if (!status) {
            return status;
        }
        if (const core::Status valid = validate_app_settings(loaded); !valid) {
            return valid;
        }
        return initialize(owner, loaded);
    }

    /// @brief Check the time base for one run-loop iteration.
    ///
    /// @return `true` when a timestamp exists and the base is not `Lost`.
    [[nodiscard]] bool begin_tick() noexcept { return runtime_.begin_tick(); }

    /// @brief Stop and flush every component, keeping their storage alive.
    ///
    /// @param reason Recorded stop cause for the final log record.
    /// @return OK, or the first failure encountered; remaining steps still run.
    [[nodiscard]] core::Status shutdown(StopReason reason) noexcept {
        if (!initialized_) {
            return {};
        }
        bool expected = false;
        if (!shutdown_started_.compare_exchange_strong(expected, true)) {
            return {};
        }

        signals_.stop();

        core::Status first{};

        // Drain first so the final record fits in the ring, log the reason, and
        // drain again before the providers are quiesced.
        if (logger_) {
            capture_first(first, logger_->flush());
            log_shutdown_reason(reason);
            capture_first(first, logger_->flush());
        }

        // Quiesce providers while the logger is still active, so their failures
        // are loggable. Tracing first: its final drain updates its own counters,
        // which the metrics final harvest then captures.
        quiesce_telemetry(first);

        // The time base is a read-only mapping: releasing it needs no flush.
        // Detach only after every sink has delivered its final batch.
        runtime_.detach_time_base();

        static_cast<void>(::pthread_sigmask(SIG_SETMASK, &previous_mask_, nullptr));

        // Components stay engaged: the destructor releases them, and handles
        // issued before this call remain memory-safe until then.
        logger_ready_ = false;
        initialized_ = false;
        detail::signal_owner.store(nullptr, std::memory_order_release);
        return first;
    }

    /// @brief Whether initialization succeeded and shutdown has not completed.
    [[nodiscard]] bool initialized() const noexcept { return initialized_; }

    /// @brief Access the application logger.
    [[nodiscard]] core::Result<Logger*> logger() noexcept {
        if (!initialized_ || !logger_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        return &*logger_;
    }

    /// @brief Access the metrics provider.
    [[nodiscard]] core::Result<metrics::MetricProvider*> metrics() noexcept {
        if (!initialized_ || !metrics_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        return &*metrics_;
    }

    /// @brief Access the tracer provider.
    [[nodiscard]] core::Result<TracerProvider*> tracer() noexcept {
        if (!initialized_ || !tracer_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        return &*tracer_;
    }

    /// @brief Access the attached time base.
    [[nodiscard]] chrono::TimeBaseClient& chrono() noexcept { return runtime_.chrono(); }

    /// @brief Create or fetch a meter through the metrics provider.
    [[nodiscard]] core::Result<metrics::Meter*> meter(std::string_view name,
                                                      std::string_view version) noexcept {
        if (!initialized_ || !metrics_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        return metrics_->get_meter(name, version);
    }

    /// @brief Create or fetch a tracer through the tracer provider.
    [[nodiscard]] core::Result<TracerType*> tracer_for(std::string_view scope) noexcept {
        if (!initialized_ || !tracer_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        return tracer_->get_tracer(scope);
    }

    /// @brief Tear down every partially built component and release ownership.
    ///
    /// @note Spec `app/application`, scenario "Failure rolls back partial
    ///       initialization".
    /// @note Safe on a partially built instance: every component is an optional
    ///       and every release is idempotent.
    void rollback() noexcept {
        signals_.stop();
        tracer_.reset();
        trace_sink_.reset();
        diagnostics_.reset();
        logger_ready_ = false;
        // The logger drains through its sink, and its sink resolves UTC through
        // the published time base: release it before detaching the clock and
        // before the provider whose counters it borrows.
        logger_.reset();
        metrics_.reset();
        metrics_sink_.reset();
        runtime_.detach_time_base();
        static_cast<void>(::pthread_sigmask(SIG_SETMASK, &previous_mask_, nullptr));
        initialized_ = false;
        detail::signal_owner.store(nullptr, std::memory_order_release);
    }

private:
    /// @brief Roll back a partially built infrastructure and surface the status.
    [[nodiscard]] core::Status fail(core::Status status) noexcept {
        rollback();
        return status;
    }

    /// @brief Shared guard for one policy emplacement step.
    [[nodiscard]] core::Status emplace_checked(core::Status status, bool constructed) noexcept {
        if (!status) {
            return fail(status);
        }
        if (!constructed) {
            return fail(std::unexpected(core::ErrorCode::InvalidArgument));
        }
        return {};
    }

    /// @brief Attach the time base and build the logger.
    [[nodiscard]] core::Status build_time_and_logging(const Settings& settings) noexcept {
        if (const core::Status attached = runtime_.attach_time_base(settings); !attached) {
            return fail(attached);
        }

        const TelemetryIdentity identity{settings.app_name(), settings.app_id()};
        core::Status logger_status;
        if constexpr (requires {
                          Policy::emplace_logger(logger_, settings.logging(), identity,
                                                 settings.background_cpus());
                      }) {
            logger_status = Policy::emplace_logger(logger_, settings.logging(), identity,
                                                   settings.background_cpus());
        } else {
            logger_status = Policy::emplace_logger(logger_, settings.logging(), identity);
        }
        if (const core::Status step = emplace_checked(logger_status, logger_.has_value()); !step) {
            return step;
        }

        // The logger now exists: bind the time-base client to it so runtime
        // transitions are logged. The bootstrap channel stays unused afterwards.
        if (!logger_.has_value()) {
            return fail(std::unexpected(core::ErrorCode::InvalidArgument));
        }
        logger_ready_ = true;
        diagnostics_.emplace(*logger_);
        runtime_.bind_time_base_diagnostics(diagnostics_binding());
        return {};
    }

    /// @brief Build the metrics sink and provider.
    [[nodiscard]] core::Status build_metrics(const Settings& settings) noexcept {
        const TelemetryIdentity identity{settings.app_name(), settings.app_id()};
        const core::Status sink_status =
            Policy::emplace_metrics_sink(metrics_sink_, settings.metrics(), identity);
        if (!sink_status) {
            return fail_logged(sink_status, "metrics sink");
        }
        if (!metrics_sink_.has_value()) {
            return fail_logged(std::unexpected(core::ErrorCode::InvalidArgument), "metrics sink");
        }
        metrics::ValidatedMetricProviderConfig::Builder builder;
        builder.set_collect_interval(settings.metrics().options().collect_interval());
        builder.set_background_cpus(settings.background_cpus());
        builder.set_capacity(settings.metrics().options().capacity());
        builder.set_publish_unchanged(settings.metrics().options().publish_unchanged());
        const auto provider_config = builder.build();
        if (!provider_config) {
            return fail_logged(std::unexpected(core::ErrorCode::InvalidArgument),
                               "metrics provider");
        }
        metrics_.emplace(*provider_config, *metrics_sink_, diagnostics_binding());
        return {};
    }

    /// @brief Bind the `logging`/`1` meter to the already-created logger.
    [[nodiscard]] core::Status bind_logging_meter() noexcept {
        if (!metrics_ || !logger_) {
            return fail_logged(std::unexpected(core::ErrorCode::NotInitialized), "logging meter");
        }
        auto meter = metrics_->get_meter("logging", "1");
        if (!meter.has_value()) {
            return fail_logged(std::unexpected(meter.error()), "logging meter");
        }
        const core::Status bound = logger_->bind_meter(*meter);
        if (!bound) {
            return fail_logged(bound, "logging counters");
        }
        return {};
    }

    /// @brief Build the trace sink and initialize the tracer provider.
    [[nodiscard]] core::Status build_tracing(const Settings& settings) noexcept {
        const TelemetryIdentity identity{settings.app_name(), settings.app_id()};
        const core::Status sink_status =
            Policy::emplace_trace_sink(trace_sink_, settings.tracing(), identity);
        if (!sink_status) {
            return fail_logged(sink_status, "tracing sink");
        }
        if (!trace_sink_.has_value()) {
            return fail_logged(std::unexpected(core::ErrorCode::InvalidArgument), "tracing sink");
        }
        tracing::ValidatedTracerProviderConfig::Builder builder;
        builder.set_background_cpus(settings.background_cpus());
        builder.set_max_tracers(settings.tracing().options().max_tracers());
        builder.set_max_spans_per_window(settings.tracing().options().max_spans_per_window());
        builder.set_window_ns(settings.tracing().options().window_ns());
        builder.set_worker_poll_interval_us(settings.tracing().options().worker_poll_interval_us());
        const auto trace_config = builder.build();
        if (!trace_config) {
            return fail_logged(std::unexpected(core::ErrorCode::InvalidArgument), "tracing");
        }
        tracer_.emplace(*trace_config, *trace_sink_, diagnostics_binding());
        const core::Status started = tracer_->initialize();
        if (!started) {
            return fail_logged(started, "tracing");
        }
        return {};
    }

    /// @brief Type-erased binding to the policy-logger diagnostics adapter.
    [[nodiscard]] core::DiagnosticBinding diagnostics_binding() noexcept {
        if (!diagnostics_) {
            return {};
        }
        return {&*diagnostics_, [](void* self, const core::DiagnosticEvent& event) noexcept {
                    static_cast<detail::DiagnosticForwarder<Logger>*>(self)->diagnostic(event);
                }};
    }

    /// @brief Log a stage failure once when the logger is ready, then roll back.
    core::Status fail_logged(core::Status status, std::string_view stage) noexcept {
        if (!status && logger_ready_ && logger_) {
            logger_->error("{} {}", stage, status.error());
        }
        return fail(status);
    }

    /// @brief Record the first non-OK status without overwriting it.
    static void capture_first(core::Status& first, core::Status status) noexcept {
        if (first && !status) {
            first = status;
        }
    }

    /// @brief Log exactly one final record naming the stop reason.
    void log_shutdown_reason(StopReason reason) noexcept {
        if (!logger_) {
            return;
        }
        switch (reason) {
            case StopReason::Sigint:    logger_->warning("shutdown reason: sigint (2)"); break;
            case StopReason::Sigterm:   logger_->warning("shutdown reason: sigterm (15)"); break;
            case StopReason::Sighup:    logger_->warning("shutdown reason: sighup (1)"); break;
            case StopReason::Requested: logger_->info("shutdown reason: requested"); break;
            case StopReason::TimeBaseLost:
                logger_->warning("shutdown reason: time_base_lost");
                break;
            case StopReason::None:
            default:               logger_->info("shutdown reason: none"); break;
        }
    }

    /// @brief Quiesce tracing, metrics, then the logger, logging failures.
    void quiesce_telemetry(core::Status& first) noexcept {
        if (tracer_) {
            const core::Status status = tracer_->quiesce();
            if (!status && logger_) {
                logger_->warning("tracing quiesce failed: {}", core::to_string(status.error()));
            }
            capture_first(first, status);
        }
        if (metrics_) {
            const core::Status status = metrics_->quiesce();
            if (!status && logger_) {
                logger_->warning("metrics quiesce failed: {}", core::to_string(status.error()));
            }
            capture_first(first, status);
        }
        if (logger_) {
            capture_first(first, logger_->flush());
            capture_first(first, logger_->quiesce());
        }
    }

    // Declaration order is the lifetime contract: the time base has no
    // dependencies, the logger is next, and the providers reference their
    // sinks. Reverse-declaration teardown releases providers before sinks.
    TelemetryCoreRuntime runtime_{}; ///< Attached time base and bootstrap state.
    std::optional<Logger> logger_{}; ///< Logger component, built first.
    /// @brief Diagnostics adapter over the policy logger; declared after it so
    ///        the adapter dies before the logger, and before providers so it
    ///        outlives them.
    std::optional<detail::DiagnosticForwarder<Logger>> diagnostics_{};
    std::optional<MetricsSink> metrics_sink_{};        ///< Metrics sink component.
    std::optional<metrics::MetricProvider> metrics_{}; ///< Metrics provider over the sink.
    std::optional<TraceSink> trace_sink_{};            ///< Trace sink component.
    std::optional<TracerProvider> tracer_{};           ///< Tracer provider over the sink.
    detail::SignalWatcher signals_{}; ///< Signal watcher, stopped first on teardown.

    Owner* owner_{nullptr};                     ///< Facade receiving stop requests.
    sigset_t previous_mask_{};                  ///< Mask restored by shutdown/rollback.
    bool initialized_{false};                   ///< Set once every component and watcher exist.
    bool logger_ready_{false};                  ///< Policy logger successfully initialized.
    std::atomic<bool> shutdown_started_{false}; ///< One-shot shutdown latch.
};

} // namespace detail

// --- TelemetryCore facade definitions --------------------------------------

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
TelemetryCore<Policy, TracerCapacity, TracerThreads>::TelemetryCore() noexcept = default;

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
TelemetryCore<Policy, TracerCapacity, TracerThreads>::~TelemetryCore() {
    if (impl_) {
        if (impl_->initialized()) {
            static_cast<void>(shutdown());
        }
        // Release the logger before the provider that owns its counters, so a
        // quiesced logger never holds pointers into a destroyed registry.
        impl_->rollback();
    }
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Status TelemetryCore<Policy, TracerCapacity, TracerThreads>::initialize(
    const Settings& settings) noexcept {
    return impl_->initialize(*this, settings);
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Status
TelemetryCore<Policy, TracerCapacity, TracerThreads>::initialize(const CommandLineOptions& options,
                                                                 Settings& loaded) noexcept {
    return impl_->initialize(*this, options, loaded);
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
bool TelemetryCore<Policy, TracerCapacity, TracerThreads>::begin_tick() noexcept {
    return impl_->begin_tick();
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Status TelemetryCore<Policy, TracerCapacity, TracerThreads>::shutdown() noexcept {
    return impl_->shutdown(stop_reason());
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Result<typename TelemetryCore<Policy, TracerCapacity, TracerThreads>::Logger*>
TelemetryCore<Policy, TracerCapacity, TracerThreads>::logger() noexcept {
    return impl_->logger();
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Result<metrics::MetricProvider*>
TelemetryCore<Policy, TracerCapacity, TracerThreads>::metrics() noexcept {
    return impl_->metrics();
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Result<typename TelemetryCore<Policy, TracerCapacity, TracerThreads>::TracerProvider*>
TelemetryCore<Policy, TracerCapacity, TracerThreads>::tracer() noexcept {
    return impl_->tracer();
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
chrono::TimeBaseClient& TelemetryCore<Policy, TracerCapacity, TracerThreads>::chrono() noexcept {
    return impl_->chrono();
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Result<metrics::Meter*>
TelemetryCore<Policy, TracerCapacity, TracerThreads>::meter(std::string_view name,
                                                            std::string_view version) noexcept {
    return impl_->meter(name, version);
}

template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
core::Result<typename TelemetryCore<Policy, TracerCapacity, TracerThreads>::TracerType*>
TelemetryCore<Policy, TracerCapacity, TracerThreads>::tracer_for(std::string_view scope) noexcept {
    return impl_->tracer_for(scope);
}

/// @brief Heap-only factory for a `TelemetryCore`.
///
/// Allocates the thin facade and its opaque implementation with `std::nothrow`;
/// a failure of either allocation returns `SystemError` and frees the facade.
///
/// @tparam Policy Stateless policy type satisfying `TelemetryCorePolicy`.
/// @tparam TracerCapacity Ring capacity of the tracer provider.
/// @tparam TracerThreads Per-thread lane count of the tracer provider.
/// @return The infrastructure, or `SystemError` on allocation failure.
template <class Policy, std::size_t TracerCapacity, std::size_t TracerThreads>
[[nodiscard]] core::Result<std::unique_ptr<TelemetryCore<Policy, TracerCapacity, TracerThreads>>>
make_telemetry_core() noexcept {
    using Type = TelemetryCore<Policy, TracerCapacity, TracerThreads>;
    Type* const raw = new (std::nothrow) Type{};
    if (raw == nullptr) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    auto impl = std::unique_ptr<detail::TelemetryCoreImpl<Policy, TracerCapacity, TracerThreads>>{
        new (std::nothrow) detail::TelemetryCoreImpl<Policy, TracerCapacity, TracerThreads>{}};
    if (!impl) {
        delete raw;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    raw->impl_ = std::move(impl);
    return std::unique_ptr<Type>{raw};
}

} // namespace nexigen::app
