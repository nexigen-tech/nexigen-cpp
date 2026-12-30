/// @file
/// @brief Explicit application runtime facade for one TelemetryCore policy.
///
/// `Application<Policy>` owns the cold-path application boilerplate: command-line and
/// default settings, the optional embedded time base, the transport node,
/// `TelemetryCore`, one meter with metric handles, up to sixteen event
/// subscriptions, and optional event outputs. The explicit `create` -> instruments/ports -> `run`
/// -> `shutdown` sequence keeps a minimal `main` readable without hiding
/// lifecycle decisions.
///
/// This header is a declaration surface. The runtime state lives in
/// `nexigen/app/detail/application_impl_state.hpp` and the member definitions in
/// `nexigen/app/detail/application_impl_definitions.hpp` (compiled through
/// `src/app/application.cpp` for the built-in policies); the library compiles
/// one explicit instantiation per built-in policy. A user-defined policy
/// includes the definitions header in the translation unit that instantiates
/// it (documented escape hatch). Types named only through pointers or
/// references are forward declared; include their headers when calling their
/// members.
///
/// @note Spec `app/runtime`, purpose "Application owns the application runtime
///       lifecycle"; spec `app/compile-surface`.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <nexigen/app/application_create_error.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/app/time_base_mode.hpp>
#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/policy_enums.hpp>
#include <nexigen/metrics/reset_policy.hpp>
#include <nexigen/phm/health_state.hpp>

namespace nexigen::com {

struct ChannelConfig;
struct EventHeader;
struct LossInfo;
class IEventConsumer;
class Node;
template <concepts::EventPayload T, core::concepts::MeterLike M> class EventProducer;

} // namespace nexigen::com

namespace nexigen::app::policies {

struct ConsolePolicy;
struct FilePolicy;
struct NullPolicy;
struct SharedNodeProvider;
template <char A, char B, char C, char D, class NodeProvider> struct Iceoryx2Policy;

/// @brief Canonical tag of the library-instantiated Iceoryx2 policy.
using BuiltInIceoryx2Policy = Iceoryx2Policy<'I', 'C', 'E', 'X', SharedNodeProvider>;

} // namespace nexigen::app::policies

namespace nexigen::app {

namespace detail {

template <class Policy> class ApplicationImpl;

/// @brief Opaque base for one type-erased input subscription.
///
/// Concrete `InputSubscription<T, ...>` lives in `application_events.hpp`;
/// the runtime stores the attachment polymorphically without including the
/// event transport templates. Defined here, beside the facade that owns the
/// attachment pointers, so both the events and definitions-support headers
/// share one definition and `application_events.hpp` does not need the extra
/// `application_ports.hpp` closure hop.
class InputAttachment {
public:
    /// @brief Virtual destructor for the type-erased owner.
    virtual ~InputAttachment() = default;

    /// @brief Consumer attachment used by the WaitSet.
    /// @return The stored consumer as the non-template interface.
    [[nodiscard]] virtual com::IEventConsumer& consumer() noexcept = 0;
};

/// @brief Opaque base for one optional output port.
class OutputAttachment {
public:
    /// @brief Virtual destructor for the type-erased owner.
    virtual ~OutputAttachment() = default;
};

} // namespace detail

/// @brief Explicit application runtime around one TelemetryCore policy.
///
/// `create` performs all cold-path setup: it parses the standard application
/// options, loads settings files or builds defaults, selects the time base,
/// installs the `SIGPIPE` guard, creates the transport node, initializes
/// `TelemetryCore` and prepares the event consumer set. Instruments and ports
/// are then declared through `counter`, `gauge`, `histogram`, `subscribe` and
/// `publish`; any failure is retained as a diagnostic and blocks `run`.
///
/// `run` drives up to sixteen subscriptions of one payload type through a
/// bounded `EventConsumerSet` wait so an idle application still observes a stop
/// request, and `shutdown` drains the telemetry components and restores the
/// previous `SIGPIPE` disposition. The
/// object is heap-owned and intentionally non-copyable and non-movable because
/// its address backs the WaitSet attachments and the borrowed producer handles
/// returned by `publish`.
///
/// @tparam Policy Stateless `TelemetryCore` policy that supplies the logger,
///         metric sink and trace sink types plus their emplacement hooks.
///
/// @note Spec `app/runtime`, requirements "Application owns the application runtime
///       lifecycle", "Declared instruments and ports must be valid before run",
///       and "One event input and an optional event output".
/// @note Create the `Application` on the thread that will call `run()` and `shutdown()`:
///       `TelemetryCore` blocks termination signals on the calling thread and
///       only one live `Application` may own the process-global signal state.
/// @note The destructor calls `shutdown()` as a safety net; callers should still
///       shut down explicitly so failures can be reported.
/// @note A user-defined policy must include
///       `nexigen/app/detail/application_impl_definitions.hpp` in the
///       translation unit that instantiates `Application<Policy>`; the
///       built-in policies are instantiated by the library.
template <class Policy> class Application {
public:
    /// @brief Maximum subscriptions one `Application` can attach.
    static constexpr std::size_t max_subscriptions = 16U;

    /// @brief Heap-only application factory.
    ///
    /// When `argv` names a settings directory, the strict application parser and
    /// file loader run unchanged. Otherwise a small identity-only parser accepts
    /// `--app-name`, `--app-id`, `--log-level` and `--help`, and the remaining
    /// settings come from built-in defaults plus the documented narrow
    /// environment overrides. A non-empty canonical `app_id` is mandatory; the
    /// factory never falls back to the application name or a compiled tag.
    ///
    /// `Embedded` publishes a local time base before `TelemetryCore::initialize`
    /// and rewrites the chrono segment for the rest of the setup. `External`
    /// leaves the configured segment untouched and fails when no usable base is
    /// published. `SIGPIPE` is set to `SIG_IGN` before the node, logger or ports
    /// are created, and the previous disposition is restored even on failure.
    ///
    /// @param argc Argument count from `main`.
    /// @param argv Argument vector from `main`; may be null-terminated entries.
    /// @param app_name Fallback application name when no `--app-name` is given.
    /// @param mode External (default) or explicit Embedded time base.
    /// @return The application, or an `ApplicationCreateError` carrying the
    ///         application-level code, the operator-facing cause text and, for
    ///         supervision failures, the original `com::Error`. `InvalidArgument`
    ///         covers bad options or a missing identifier, `SystemError` covers
    ///         allocation/setup failures, `External` returns the time-base attach
    ///         failure, and a successful null pointer means `--help` was printed.
    ///
    /// @note Spec `app/runtime`, requirements "Application bootstrap loads files or uses
    ///       defaults", "Application identity is required", "Time base is
    ///       external by default and embeddable explicitly", and "Graceful
    ///       signals and exit codes".
    /// @note A second live `Application` returns `Conflict` when `TelemetryCore`
    ///       claims the process-global signal ownership.
    /// @note The caller owns the returned `unique_ptr`; a null success value is
    ///       the documented `--help` outcome and maps to exit code 0.
    [[nodiscard]] static core::Result<std::unique_ptr<Application>, ApplicationCreateError>
    create(int argc, const char* const argv[], std::string_view app_name,
           TimeBaseMode mode = TimeBaseMode::External) noexcept;

    /// @brief Deleted: the WaitSet and borrowed handles depend on a stable address.
    Application(const Application&) = delete;
    /// @brief Deleted: copies would duplicate process-global ownership.
    Application& operator=(const Application&) = delete;
    /// @brief Deleted: moving would invalidate WaitSet attachments and handles.
    Application(Application&&) = delete;
    /// @brief Deleted: moving would invalidate WaitSet attachments and handles.
    Application& operator=(Application&&) = delete;

    /// @brief Destructor fallback: drain telemetry if the caller did not.
    ///
    /// Equivalent to calling `shutdown()` and ignoring its status; the explicit
    /// call remains the way to observe shutdown failures.
    ~Application();

    /// @brief Run the input loop until a stop is requested.
    ///
    /// Returns immediately with `InvalidArgument` when any instrument or port
    /// declaration recorded a diagnostic, so a partially constructed
    /// application never enters the loop. Otherwise it delegates to
    /// `TelemetryCore::run` and waits on all subscriptions through
    /// `EventConsumerSet<max_subscriptions>` with a 100 ms timeout; every
    /// wake-up dispatches the registered callbacks on this thread, and every
    /// timeout re-checks the stop request and time-base state.
    ///
    /// @return The `TelemetryCore` stop reason (`Requested`, `Sigint`,
    ///         `Sigterm`, `Sighup`, `TimeBaseLost`, or `None`), `InvalidArgument`
    ///         when the diagnostics gate rejected the application,
    ///         `NotInitialized` before `create` or after `shutdown`, or
    ///         `SystemError` when the bounded wait itself failed.
    ///
    /// @note Spec `app/runtime`, requirements "Declared instruments and ports
    ///       must be valid before run" and "One event input and an optional
    ///       event output".
    /// @note Spec `app/application`, requirement "Run loop observes the stop
    ///       request".
    /// @note Must be called on the same thread that created the `Application`.
    [[nodiscard]] core::Result<StopReason> run() noexcept;

    /// @brief Run a cyclic loop until a stop is requested.
    ///
    /// Each iteration drains every attached subscription on this thread and then
    /// invokes @p tick, so a cyclic application still receives events. The tick
    /// owns pacing: this entry performs no wait, while `TelemetryCore::run`
    /// observes the stop request and the time-base state on every iteration. A
    /// bool-returning tick requests a host stop when it yields false.
    ///
    /// @tparam Tick Callable invoked as `tick()`; a `bool` return value makes it
    ///         a host-stop source.
    /// @param tick Callback executed once per iteration on the caller's thread.
    /// @return The `TelemetryCore` stop reason (`Requested`, `Sigint`,
    ///         `Sigterm`, `Sighup`, `TimeBaseLost`, or `None`), `InvalidArgument`
    ///         when the diagnostics gate rejected the application, or
    ///         `NotInitialized` before `create` or after `shutdown`.
    ///
    /// @note Spec `app/runtime`, requirement "Application provides a cyclic run
    ///       entry".
    /// @note Must be called on the same thread that created the `Application`.
    /// @note Defined in `nexigen/app/application_templates.hpp`.
    template <class Tick> [[nodiscard]] core::Result<StopReason> run(Tick&& tick) noexcept;

    /// @brief Whether optional supervision was constructed.
    ///
    /// @return `true` when `NEXIGEN_FUNCTION_GROUP` signalled supervision and
    ///         every PHM/SM/EM handle opened during `create`.
    /// @note Spec `app/supervision`, requirement "Supervision is enabled by the
    ///       environment".
    [[nodiscard]] bool supervised() const noexcept;

    /// @brief Report one checkpoints-progress id on the PHM channel.
    ///
    /// @param checkpoint_id Checkpoint identifier from the PHM manifest.
    /// @return The PHM channel status, or `com::Error::InvalidState` when
    ///         supervision is disabled.
    /// @note Spec `app/supervision`, requirement "Application exposes
    ///       supervision reporting".
    /// @note Non-blocking transport write; safe in a tick.
    [[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept;

    /// @brief Report one health state on the PHM channel.
    ///
    /// @param state New health state for this application.
    /// @return The PHM channel status, or `com::Error::InvalidState` when
    ///         supervision is disabled.
    /// @note Spec `app/supervision`, requirement "Application exposes
    ///       supervision reporting".
    /// @note Non-blocking transport write; safe in a tick.
    [[nodiscard]] com::Status report_health(phm::HealthState state) noexcept;

    /// @brief Report explicit lifecycle phase `Initialized`.
    ///
    /// @return The lifecycle channel status, or `com::Error::InvalidState`
    ///         when the reporter could not be created.
    /// @note Spec `app/application-phase`, requirement "Explicit lifecycle
    ///       phase transitions".
    [[nodiscard]] com::Status report_initialized() noexcept;

    /// @brief Report EM readiness (`Running`) on the derived channel.
    ///
    /// Also publishes the explicit lifecycle phase `Running` when the phase
    /// reporter is available; the supervision readiness result keeps its
    /// original `InvalidState` behavior when supervision is disabled.
    ///
    /// @return The EM notifier status, or `com::Error::InvalidState` when
    ///         supervision is disabled.
    /// @note Spec `app/supervision`, requirement "Application exposes
    ///       supervision reporting"; readiness is reported after the
    ///       application's own initialization and pinning.
    [[nodiscard]] com::Status report_ready() noexcept;

    /// @brief Report explicit lifecycle phase `Failed` with a bounded reason.
    ///
    /// @param detail Failure cause; truncated to the bounded detail buffer.
    /// @return The lifecycle channel status, or `com::Error::InvalidState`
    ///         when the reporter could not be created.
    /// @note Spec `app/application-phase`, requirement "Explicit lifecycle
    ///       phase transitions".
    [[nodiscard]] com::Status report_failed(std::string_view detail = {}) noexcept;

    /// @brief Read the current SM Function Group state without blocking.
    ///
    /// @return The last value published on `Nexigen/<run_id>/SM/Status` in
    ///         suite mode (standalone `Nexigen/SM/State/<group>`), or
    ///         `com::Error::InvalidState` when supervision is disabled.
    /// @note Spec `app/supervision`, requirement "Application exposes
    ///       supervision reporting"; the reader never polls the state machine.
    [[nodiscard]] com::Result<nexigen::contracts::GroupStatePayload> group_state() const noexcept;

    /// @brief Send one SM trigger request and return the arbitration response.
    ///
    /// @param target_state Requested Function Group state.
    /// @param requester_id Requester identity used by SM arbitration.
    /// @param timeout Maximum wait for the response.
    /// @return The SM response, `com::Error::InvalidState` when supervision is
    ///         disabled, or `com::Error::InvalidArgument` when a name does not
    ///         fit the fixed request buffers.
    /// @note Spec `app/supervision`, requirement "Application exposes
    ///       supervision reporting".
    /// @warning Blocks up to @p timeout; do not call it from a real-time tick
    ///          when the SM may be slow.
    [[nodiscard]] com::Result<nexigen::contracts::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{100}) noexcept;

    /// @brief Drain telemetry and restore process-global state.
    ///
    /// Stops and joins the signal watcher, logs the stop reason, quiesces the
    /// tracer and metric providers, flushes and quiesces the logger, and only
    /// then restores the previous `SIGPIPE` disposition. Component storage is
    /// released by the destructor, not here. The first call performs the work;
    /// every later call is a no-op that returns success, so the destructor can
    /// safely repeat it.
    ///
    /// @return The first failure from `TelemetryCore::shutdown()`, or success
    ///         on the first successful call and on every repeated call.
    ///
    /// @note Spec `app/runtime`, requirement "Application owns the application runtime
    ///       lifecycle".
    /// @note Spec `app/application`, requirement "Shutdown is idempotent and
    ///       flushes in order".
    /// @note Must be called on the same thread that called `run()` and before
    ///       the `Application` is destroyed when shutdown status matters.
    [[nodiscard]] core::Status shutdown() noexcept;

    /// @brief Provider-owned counter handle returned by `counter()`.
    ///
    /// Multi-threaded, readable and reset-on-read: safe to increment from the
    /// `run()` callback and from worker threads, and harvested by the provider.
    using Counter =
        metrics::Counter<metrics::ConcurrencyPolicy::MultiThreaded, metrics::AccessPolicy::Readable,
                         metrics::ResetPolicy::ResetOnRead>;

    /// @brief Create a counter under the app meter.
    ///
    /// The meter is created lazily on the first instrument request. A failed
    /// meter or counter creation appends a `core::SettingsDiagnostic` naming
    /// @p name and returns `nullptr`; `run()` will then refuse to start.
    ///
    /// @param name Unique metric name within the app meter.
    /// @param unit Optional unit string, empty when unitless.
    /// @return The provider-owned counter, or `nullptr` after recording a
    ///         diagnostic.
    /// @note Include `nexigen/metrics/counter.hpp` before calling the handle.
    [[nodiscard]] Counter* counter(std::string_view name, std::string_view unit = {}) noexcept;

    /// @brief Provider-owned integer gauge handle returned by `gauge()`.
    ///
    /// Multi-threaded, readable and reset-on-read, matching the counter policy
    /// so callbacks and workers can update it without external locking.
    using Gauge =
        metrics::Gauge<std::int64_t, metrics::ConcurrencyPolicy::MultiThreaded,
                       metrics::AccessPolicy::Readable, metrics::ResetPolicy::ResetOnRead>;

    /// @brief Create an integer gauge under the app meter.
    ///
    /// @param name Unique metric name within the app meter.
    /// @param unit Optional unit string, empty when unitless.
    /// @return The provider-owned gauge, or `nullptr` after recording a
    ///         diagnostic.
    /// @note Include `nexigen/metrics/gauge.hpp` before calling the handle.
    [[nodiscard]] Gauge* gauge(std::string_view name, std::string_view unit = {}) noexcept;

    /// @brief Provider-owned histogram handle returned by `histogram()`.
    ///
    /// Explicit-bucket, multi-threaded, readable and reset-on-read; suitable for
    /// recording callback latencies without allocating in the hot path.
    using Histogram = metrics::ExplicitBucketHistogram<metrics::ConcurrencyPolicy::MultiThreaded,
                                                       metrics::AccessPolicy::Readable,
                                                       metrics::ResetPolicy::ResetOnRead>;

    /// @brief Create an explicit-bucket histogram under the app meter.
    ///
    /// @param name Unique metric name within the app meter.
    /// @param bounds Bucket upper bounds in ascending order; the span must stay
    ///        valid for the duration of the call.
    /// @param unit Optional unit string, empty when unitless.
    /// @return The provider-owned histogram, or `nullptr` after recording a
    ///         diagnostic.
    /// @note Include `nexigen/metrics/explicit_histogram.hpp` before calling
    ///       the handle.
    [[nodiscard]] Histogram* histogram(std::string_view name, std::span<const double> bounds,
                                       std::string_view unit = {}) noexcept;

    /// @brief Subscribe to one input event service.
    ///
    /// Creates one `com::EventChannel<T>` and one `com::EventConsumer<T>` and
    /// stores them behind the type-erased attachment owned by this
    /// `Application`. The callback is invoked on the `run()` thread and may take
    /// either `(const com::EventHeader&, const T&)` or `(const T&)`. Event loss
    /// is reported through the infrastructure logger when one is available.
    ///
    /// Up to sixteen subscriptions are accepted; each subscription may use its
    /// own trivially copyable payload type. A seventeenth subscription is
    /// rejected as a diagnostic error. Any service/channel/consumer/attach
    /// failure is retained the same way, so `run()` refuses to start instead of
    /// silently dropping events.
    ///
    /// @tparam T Trivially copyable event payload satisfying
    ///         `com::concepts::EventPayload`.
    /// @tparam Callback Callable invocable with `(const T&)` or
    ///         `(const com::EventHeader&, const T&)`.
    /// @param service Event service name forwarded to `com::ServiceName`.
    /// @param callback Callback to invoke on the `run()` thread; stored by value.
    /// @return `true` when the subscription is registered and attached,
    ///         otherwise `false` after recording a diagnostic.
    ///
    /// @note Spec `app/runtime`, requirements "One or more event inputs and an
    ///       optional event output" and "Declared instruments and ports must be
    ///       valid before run".
    template <class T, class Callback>
        requires com::concepts::EventPayload<T>
    bool subscribe(std::string_view service, Callback&& callback) noexcept;

    /// @brief Subscribe to one input event service with explicit channel limits.
    ///
    /// @tparam T Trivially copyable event payload.
    /// @tparam Callback Callable invocable with `(const T&)` or
    ///         `(const com::EventHeader&, const T&)`.
    /// @param service Event service name.
    /// @param callback Callback invoked on the `run()` thread.
    /// @param config Channel limits for the created service.
    /// @return `true` when the subscription is registered and attached.
    template <class T, class Callback>
        requires com::concepts::EventPayload<T>
    bool subscribe_with_config(std::string_view service, Callback&& callback,
                               const com::ChannelConfig& config) noexcept;

    /// @brief Subscribe with explicit channel limits and a loss callback.
    ///
    /// @tparam T Trivially copyable event payload.
    /// @tparam Callback Callable with `(const T&)` or
    ///         `(const com::EventHeader&, const T&)`.
    /// @tparam OnLoss Callable with `(const com::LossInfo&)`.
    /// @param service Event service name.
    /// @param callback Event callback.
    /// @param on_loss Transport-loss callback.
    /// @param config Channel limits for the created service.
    /// @return `true` when the subscription is registered and attached.
    template <class T, class Callback, class OnLoss>
        requires com::concepts::EventPayload<T>
    bool subscribe_with_config(std::string_view service, Callback&& callback, OnLoss&& on_loss,
                               const com::ChannelConfig& config) noexcept;

    /// @brief Subscribe with an explicit transport-loss callback.
    ///
    /// Same as the two-argument overload, but replaces the default logger
    /// warning with @p on_loss. The callback runs on the `run()` thread.
    ///
    /// @tparam T Trivially copyable event payload.
    /// @tparam Callback Callable with `(const T&)` or
    ///         `(const com::EventHeader&, const T&)`.
    /// @tparam OnLoss Callable with `(const com::LossInfo&)`.
    /// @param service Event service name.
    /// @param callback Event callback.
    /// @param on_loss Transport-loss callback.
    /// @return `true` when the subscription is registered and attached.
    template <class T, class Callback, class OnLoss>
        requires com::concepts::EventPayload<T>
    bool subscribe(std::string_view service, Callback&& callback, OnLoss&& on_loss) noexcept;

    /// @brief Create the optional output event producer.
    ///
    /// Creates an `com::EventChannel<T>` and an `com::EventProducer<T>` carrying
    /// this application's `app_id`, stores both in a type-erased output slot, and
    /// returns a borrowed producer pointer. All output headers therefore carry
    /// the same identity as the telemetry frames. A failure to create the
    /// service, channel or producer is retained as a diagnostic and blocks
    /// `run()`.
    ///
    /// @tparam T Trivially copyable event payload satisfying
    ///         `com::concepts::EventPayload`.
    /// @param service Event service name forwarded to `com::ServiceName`.
    /// @return Borrowed producer owned by this `Application`, or `nullptr` after
    ///         recording a diagnostic.
    /// @note Spec `app/runtime`, requirements "One event input and an optional
    ///       event output", "Application identity is required", and "Declared
    ///       instruments and ports must be valid before run".
    /// @note The pointer is valid until the `Application` is destroyed; do not delete it.
    template <class T>
        requires com::concepts::EventPayload<T>
    [[nodiscard]] com::EventProducer<T, core::NullMeter>*
    publish(std::string_view service) noexcept;

    /// @brief Create an optional output producer with explicit channel limits.
    /// @tparam T Event payload type.
    /// @param service Event service name.
    /// @param config Channel configuration.
    /// @return Borrowed producer, or `nullptr` after a diagnostic.
    template <class T>
        requires com::concepts::EventPayload<T>
    [[nodiscard]] com::EventProducer<T, core::NullMeter>*
    publish(std::string_view service, const com::ChannelConfig& config) noexcept;

    /// @brief The application's transport node.
    ///
    /// Ports and producers created on behalf of this application (for example a
    /// schema channel opened by an event producer) borrow this node to create
    /// their service. The node lives for the Application's lifetime.
    ///
    /// @return A reference to the owned `com::Node`.
    [[nodiscard]] com::Node& node() noexcept;

    /// @brief Application logger handle.
    ///
    /// @return The policy-created logger, or the failure returned by
    ///         `TelemetryCore::logger()`.
    /// @note The pointer is borrowed and valid while the `Application` is alive.
    /// @note Defined in `nexigen/app/application_templates.hpp`.
    [[nodiscard]] auto logger() noexcept;

    /// @brief Application tracer handle for one scope.
    ///
    /// @param scope Logical scope name attached to the returned tracer.
    /// @return The policy-created tracer, or the failure returned by
    ///         `TelemetryCore::tracer_for()`.
    /// @note The pointer is borrowed and valid while the `Application` is alive.
    [[nodiscard]] core::Result<nexigen::tracing::Tracer<256U, 8U>*>
    tracer_for(std::string_view scope) noexcept;

    /// @brief Collected cold-path failures from instrument/port declarations.
    ///
    /// @return A non-owning view over the diagnostics retained since `create`.
    ///         The span is empty when every declaration succeeded and stays
    ///         valid until the next declaration or `Application` destruction.
    /// @note `run()` rejects a non-empty set with `InvalidArgument`; callers can
    ///       print the entries before shutdown for a precise failure report.
    [[nodiscard]] std::span<const core::SettingsDiagnostic> diagnostics() const noexcept;

    /// @brief Render the application runtime for diagnostics.
    ///
    /// @return Text naming the application, time-base mode, initialized state and
    ///         diagnostic count. Cold path only.
    /// @note The `std::formatter` specialization delegates to this member, so
    ///       `std::format("{}", app)` and `to_string()` agree.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Construct an empty shell; callers must use `create()`.
    Application() noexcept = default;

    /// @brief Shared input-registration path for the three `subscribe` shapes.
    ///
    /// Kept in the header so the payload and callback types instantiate in the
    /// consumer; the owned state is stored by compiled members.
    template <class T, class OnEvent, class OnLoss>
    bool add_input(std::string_view service, OnEvent&& on_event, OnLoss&& on_loss,
                   const com::ChannelConfig& config) noexcept;

    [[nodiscard]] std::size_t subscription_count() const noexcept;
    [[nodiscard]] const com::ChannelConfig& channel_config() const noexcept;
    [[nodiscard]] std::string_view identity_text() const noexcept;
    [[nodiscard]] core::Result<void*> logger_erased() noexcept;
    void record_failure(std::string_view field, std::string_view message) noexcept;
    [[nodiscard]] bool attach_input(com::IEventConsumer& consumer,
                                    std::string_view service) noexcept;
    void log_input_loss(const com::LossInfo& loss) noexcept;
    void store_input(std::unique_ptr<detail::InputAttachment> input) noexcept;
    void store_output(std::unique_ptr<detail::OutputAttachment> output) noexcept;
    [[nodiscard]] bool initialized() const noexcept;
    [[nodiscard]] bool shutdown_done() const noexcept;
    [[nodiscard]] bool has_diagnostics() const noexcept;
    [[nodiscard]] bool drain_inputs() noexcept;
    [[nodiscard]] core::Result<StopReason> run_cycle(std::function<bool()> step) noexcept;

    std::unique_ptr<detail::ApplicationImpl<Policy>> impl_{}; ///< Compiled runtime body.
};

/// @brief Built-in policy instantiations compiled by `nexigen::app`.
///
/// These declarations suppress implicit instantiation in a consumer; the
/// library provides the definitions from `src/app/application_<policy>.cpp`.
extern template class Application<policies::ConsolePolicy>;
extern template class Application<policies::FilePolicy>;
extern template class Application<policies::BuiltInIceoryx2Policy>;
extern template class Application<policies::NullPolicy>;

} // namespace nexigen::app

/// @brief `std::formatter` for the application runtime.
///
/// @tparam Policy Stateless `TelemetryCore` policy of the formatted `Application`.
template <class Policy>
struct std::formatter<nexigen::app::Application<Policy>> : std::formatter<std::string_view> {
    /// @brief Format the runtime via its `to_string` diagnostic.
    ///
    /// @tparam Ctx Format context type.
    /// @param app Runtime to render.
    /// @param ctx Format context receiving the text.
    /// @return Iterator past the last emitted character.
    template <class Ctx> auto format(const nexigen::app::Application<Policy>& app, Ctx& ctx) const {
        const std::string text = app.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
