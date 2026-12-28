/// @file
/// @brief State and core forwarding bodies for `detail::ApplicationImpl<Policy>`.
///
/// Declares `detail::ApplicationImpl<Policy>` and `detail::ApplicationSupervision`
/// and defines `detail::ApplicationImplState<Policy>` with the runtime state fields
/// and the small accessors shared by the core, instrument and event definition
/// units. Heavy lifecycle, supervision-teardown and event-bookkeeping bodies
/// live in `application_impl_definitions.hpp`; instrument bodies live in
/// `application_instruments_definitions.hpp`; event templates stay in
/// `nexigen/app/application_events.hpp`. The header deliberately does not
/// include `application_events.hpp`, concrete metric instrument headers or
/// `telemetry_core_impl.hpp`.
///
/// @note COM-only installed definitions support; not public API.
/// @note Spec `app/compile-surface`, requirement "The application runtime body
///       separates declaration and optional definitions".
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_create_error.hpp>
#include <nexigen/app/application_lifecycle_reporter.hpp>
#include <nexigen/app/application_ports.hpp>
#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/phm/health_state.hpp>

namespace nexigen::app {

struct SupervisionSettings;
class ValidatedSupervisionSettings;

namespace detail {

/// @brief Emit one best-effort lifecycle bootstrap failure to stderr.
/// @param message Operator-facing failure text.
/// @note Cold bootstrap path only; defined in the compiled application unit.
void report_lifecycle_bootstrap_failure(std::string_view message) noexcept;

/// @brief Result of validating `NEXIGEN_RUN_ID` for one application start.
struct ApplicationRunScopeCheck {
    bool valid{true};   ///< `false` when the variable is present but invalid.
    std::string run_id; ///< Validated non-empty suite run id, or empty standalone.
};

/// @brief Validate the inherited suite scope for application startup.
///
/// @return The validated run id (empty when the variable is absent), or
///         `valid == false` for a present-but-empty/malformed variable.
/// @note Cold path; compiled in `src/app/settings_bootstrap.cpp`.
[[nodiscard]] ApplicationRunScopeCheck application_run_scope_from_env() noexcept;

/// @brief Opaque runtime state owned by one `ApplicationImpl<Policy>`.
///
/// Defined below in this header; only the definitions-support headers complete
/// the type.
template <class Policy> class ApplicationImplState;

/// @brief Runtime body behind one `Application<Policy>`.
///
/// The declaration surface keeps the runtime state behind one opaque pointer.
/// The core lifecycle definitions live in `application_impl_definitions.hpp`
/// (pulled in by the documented definitions header), the optional instrument
/// definitions in `application_instruments_definitions.hpp` and the event
/// definitions in `nexigen/app/application_events.hpp`.
///
/// @tparam Policy Stateless TelemetryCore policy.
template <class Policy> class ApplicationImpl {
public:
    /// @brief Store the creation inputs; `initialize` performs the setup.
    ///
    /// @param app_name Fallback application name.
    /// @param mode Requested time-base ownership.
    ApplicationImpl(std::string app_name, TimeBaseMode mode) noexcept;

    /// @brief Destroy the runtime state.
    ~ApplicationImpl();

    /// @brief Copying is impossible: the runtime owns process-global resources.
    ApplicationImpl(const ApplicationImpl&) = delete;
    /// @brief Copy assignment is impossible: the runtime owns process-global resources.
    ApplicationImpl& operator=(const ApplicationImpl&) = delete;
    /// @brief Moving is impossible: the runtime owns stable-address resources.
    ApplicationImpl(ApplicationImpl&&) = delete;
    /// @brief Move assignment is impossible: the runtime owns stable-address resources.
    ApplicationImpl& operator=(ApplicationImpl&&) = delete;

    /// @brief Perform the whole cold-path bootstrap.
    ///
    /// @param argc Argument count from `main`.
    /// @param argv Argument vector from `main`.
    /// @return Success, or the failure that stops `create`.
    [[nodiscard]] core::Result<void, ApplicationCreateError>
    initialize(int argc, const char* const argv[]) noexcept;

    /// @brief Whether `--help` short-circuited creation.
    [[nodiscard]] bool help_requested() const noexcept;

    /// @brief Run the blocking input loop.
    [[nodiscard]] core::Result<StopReason> run() noexcept;

    /// @brief Run `step` under the TelemetryCore stop-observation loop.
    [[nodiscard]] core::Result<StopReason> run_cycle(std::function<bool()> step) noexcept;

    /// @brief Whether optional supervision was constructed.
    [[nodiscard]] bool supervised() const noexcept;

    /// @brief Report one checkpoint id on the PHM channel.
    [[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept;

    /// @brief Report one health state on the PHM channel.
    [[nodiscard]] com::Status report_health(phm::HealthState state) noexcept;

    /// @brief Report explicit lifecycle `Initialized`.
    [[nodiscard]] com::Status report_initialized() noexcept;

    /// @brief Report EM readiness on the derived channel.
    [[nodiscard]] com::Status report_ready() noexcept;

    /// @brief Report explicit lifecycle `Failed` with a bounded reason.
    [[nodiscard]] com::Status report_failed(std::string_view detail = {}) noexcept;

    /// @brief Read the current SM Function Group state without blocking.
    [[nodiscard]] com::Result<nexigen::contracts::GroupStatePayload> group_state() const noexcept;

    /// @brief Send one SM trigger request and return the arbitration response.
    [[nodiscard]] com::Result<nexigen::contracts::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{100}) noexcept;

    /// @brief Drain telemetry and restore process-global state (idempotent).
    [[nodiscard]] core::Status shutdown() noexcept;

    /// @brief Create a counter under the app meter.
    [[nodiscard]] typename Application<Policy>::Counter* counter(std::string_view name,
                                                                 std::string_view unit) noexcept;

    /// @brief Create an integer gauge under the app meter.
    [[nodiscard]] typename Application<Policy>::Gauge* gauge(std::string_view name,
                                                             std::string_view unit) noexcept;

    /// @brief Create an explicit-bucket histogram under the app meter.
    [[nodiscard]] typename Application<Policy>::Histogram*
    histogram(std::string_view name, std::span<const double> bounds,
              std::string_view unit) noexcept;

    /// @brief The application's transport node.
    [[nodiscard]] com::Node& node() noexcept;

    /// @brief Application logger handle.
    [[nodiscard]] core::Result<typename Policy::Logger*> logger() noexcept;

    /// @brief Application tracer handle for one scope.
    [[nodiscard]] core::Result<nexigen::tracing::Tracer<256U, 8U>*>
    tracer_for(std::string_view scope) noexcept;

    /// @brief Collected cold-path declaration failures.
    [[nodiscard]] std::span<const core::SettingsDiagnostic> diagnostics() const noexcept;

    /// @brief Render the runtime for diagnostics.
    [[nodiscard]] std::string to_string() const;

    /// @brief Number of attached input subscriptions.
    [[nodiscard]] std::size_t subscription_count() const noexcept;

    /// @brief Channel limits shared by inputs and outputs.
    [[nodiscard]] const com::ChannelConfig& channel_config() const noexcept;

    /// @brief Canonical identity text used on producer headers.
    [[nodiscard]] std::string_view identity_text() const noexcept;

    /// @brief Retain one cold-path declaration failure.
    void record_failure(std::string_view field, std::string_view message);

    /// @brief Attach one consumer to the application WaitSet.
    [[nodiscard]] bool attach_input(com::IEventConsumer& consumer,
                                    std::string_view service) noexcept;

    /// @brief Log one transport-loss report through the infrastructure logger.
    void log_input_loss(const com::LossInfo& loss) noexcept;

    /// @brief Store one type-erased input attachment.
    void store_input(std::unique_ptr<detail::InputAttachment> input) noexcept;

    /// @brief Store one type-erased output attachment.
    void store_output(std::unique_ptr<detail::OutputAttachment> output) noexcept;

    /// @brief Whether the runtime infrastructure exists.
    [[nodiscard]] bool initialized() const noexcept;

    /// @brief Whether `shutdown()` already ran.
    [[nodiscard]] bool shutdown_done() const noexcept;

    /// @brief Whether any declaration recorded a diagnostic.
    [[nodiscard]] bool has_diagnostics() const noexcept;

    /// @brief Drain every attached input once.
    [[nodiscard]] bool drain_inputs() noexcept;

private:
    /// @brief Create the app meter lazily on the first instrument request.
    [[nodiscard]] bool ensure_meter() noexcept;

    std::unique_ptr<ApplicationImplState<Policy>> state_{}; ///< Opaque runtime state.
};

/// @brief Owns the optional PHM/EM/SM supervision handles of an application.
///
/// The handles are constructed once during `ApplicationImpl::initialize` in
/// the historical order (PHM entity, SM readiness reporter, SM group-state
/// listener, SM trigger client), with every transport failure mapped through
/// `ApplicationCreateError::from_transport`. Reporting and query methods
/// preserve the original `InvalidState` / argument validation contracts and
/// `shutdown()` releases the handles in the historical reverse order.
///
/// The implementation is opaque and allocated lazily only when supervision is
/// enabled during the cold `initialize` call, so the disabled path and later
/// run/query/shutdown calls stay allocation-free.
///
/// @note Spec `app/supervision`, requirement "Supervision handles are
///       constructed once and fail-fast".
class ApplicationSupervision {
public:
    /// @brief Construct a disabled (not yet initialized) helper.
    ApplicationSupervision() noexcept;

    /// @brief Release the supervision handles and resolved channel names.
    ~ApplicationSupervision();

    /// @brief Copying is impossible: the helper owns transport handles.
    ApplicationSupervision(const ApplicationSupervision&) = delete;
    /// @brief Copy assignment is impossible: the helper owns transport handles.
    ApplicationSupervision& operator=(const ApplicationSupervision&) = delete;
    /// @brief Moving is impossible: the helper owns stable-address resources.
    ApplicationSupervision(ApplicationSupervision&&) = delete;
    /// @brief Move assignment is impossible: the helper owns stable-address resources.
    ApplicationSupervision& operator=(ApplicationSupervision&&) = delete;

    /// @brief Resolve channels and open the optional PHM/EM/SM handles.
    ///
    /// Supervision is enabled only when `NEXIGEN_FUNCTION_GROUP` is non-empty.
    /// Construction is fail-fast for service names, claim configuration, the
    /// PHM entity, readiness reporter and trigger client; an absent SM status
    /// snapshot is left to `group_state()`, which reports unavailable/InvalidState.
    ///
    /// @param node Transport node that owns the supervision endpoints.
    /// @param settings Supervision overrides from the merged application settings.
    /// @param run_id Suite run id (`NEXIGEN_RUN_ID`), or empty standalone.
    /// @param app_id Canonical application identifier.
    /// @param app_name Effective application name.
    /// @return OK when disabled or all handles opened; otherwise the mapped
    ///         creation error.
    /// @note Cold path only.
    [[nodiscard]] core::Result<void, ApplicationCreateError>
    initialize(com::Node& node, const SupervisionSettings& settings, std::string_view run_id,
               std::string_view app_id, std::string_view app_name) noexcept;

    /// @brief Resolve channels from validated supervision settings and open handles.
    ///
    /// Consumes the immutable validated accessors and preserves the exact
    /// historical error mapping. The companion `SupervisionSettings` overload
    /// is a documented internal convenience that validates through
    /// `make_validated_supervision_settings()` before delegating here.
    ///
    /// @param node Transport node that owns the supervision endpoints.
    /// @param settings Validated supervision settings.
    /// @param run_id Suite run id (`NEXIGEN_RUN_ID`), or empty standalone.
    /// @param app_id Canonical application identifier.
    /// @param app_name Effective application name.
    /// @return OK when disabled or all handles opened; otherwise the mapped
    ///         creation error.
    /// @note Spec `app/validated-settings`; cold path only.
    [[nodiscard]] core::Result<void, ApplicationCreateError>
    initialize(com::Node& node, const ValidatedSupervisionSettings& settings,
               std::string_view run_id, std::string_view app_id,
               std::string_view app_name) noexcept;

    /// @brief Whether optional supervision was constructed.
    [[nodiscard]] bool supervised() const noexcept;

    /// @brief Report one checkpoint id on the PHM channel.
    ///
    /// @param checkpoint_id Checkpoint identifier.
    /// @return The PHM status, or `InvalidState` when supervision is absent.
    [[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept;

    /// @brief Report one health state on the PHM channel.
    ///
    /// @param state Health state to publish.
    /// @return The PHM status, or `InvalidState` when supervision is absent.
    [[nodiscard]] com::Status report_health(phm::HealthState state) noexcept;

    /// @brief Report EM readiness on the derived channel.
    ///
    /// @return The notifier status, or `InvalidState` when supervision is absent.
    [[nodiscard]] com::Status report_ready() noexcept;

    /// @brief Read the current SM Function Group state without blocking.
    ///
    /// @return The current group-state payload, or `InvalidState` when
    ///         supervision is absent.
    [[nodiscard]] com::Result<nexigen::contracts::GroupStatePayload> group_state() const noexcept;

    /// @brief Send one SM trigger request and return the arbitration response.
    ///
    /// @param target_state Requested target state name.
    /// @param requester_id Requester identifier.
    /// @param timeout Arbitration timeout.
    /// @return The trigger response, `InvalidState` when supervision is absent
    ///         or `InvalidArgument` when a name does not fit its request field.
    [[nodiscard]] com::Result<nexigen::contracts::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{100}) noexcept;

    /// @brief Release supervision handles in the historical shutdown order.
    ///
    /// Resets trigger client, group-state listener, readiness reporter and PHM
    /// entity, leaving the resolved channel names intact for diagnostics.
    void shutdown() noexcept;

private:
    /// @brief Compiled supervision state (channels, optional handles, metrics).
    class Impl;
    std::unique_ptr<Impl> impl_{}; ///< Allocated only when supervision is enabled.
};

/// @brief Free diagnostic helper mirroring `ApplicationSupervision::to_string()`.
///
/// @param supervision Helper to render.
/// @return Text naming whether supervision is constructed.
[[nodiscard]] inline std::string to_string(const ApplicationSupervision& supervision) {
    return supervision.supervised() ? "ApplicationSupervision(enabled)"
                                    : "ApplicationSupervision(disabled)";
}

/// @brief In-process embedded time-base publisher (defined in detail/embedded_time_base.hpp).
class EmbeddedTimeBase;

/// @brief Deleter for the opaque embedded time-base publisher.
struct EmbeddedTimeBaseDeleter {
    /// @brief Destroy one embedded time-base publisher (compiled unit owns it).
    /// @param base Publisher instance, or null.
    void operator()(EmbeddedTimeBase* base) const noexcept;
};

/// @brief Opaque owner of the optional embedded time-base publisher.
///
/// Hides the publisher's shared-memory layout from the definitions-support
/// header while preserving the single cold allocation on the Embedded path.
class EmbeddedTimeBaseGuard {
public:
    /// @brief Construct an empty guard without opening a segment.
    EmbeddedTimeBaseGuard() noexcept = default;
    /// @brief Release the publisher, if any.
    ~EmbeddedTimeBaseGuard();

    /// @brief Copying is impossible: the guard owns one published segment.
    EmbeddedTimeBaseGuard(const EmbeddedTimeBaseGuard&) = delete;
    /// @brief Copy assignment is impossible: the guard owns one published segment.
    EmbeddedTimeBaseGuard& operator=(const EmbeddedTimeBaseGuard&) = delete;
    /// @brief Moving is impossible: the guard owns a published segment.
    EmbeddedTimeBaseGuard(EmbeddedTimeBaseGuard&&) = delete;
    /// @brief Move assignment is impossible: the guard owns a published segment.
    EmbeddedTimeBaseGuard& operator=(EmbeddedTimeBaseGuard&&) = delete;

    /// @brief Create the embedded publisher for `suffix`.
    /// @param suffix Distinguishes this process's segment.
    /// @return `true` when the segment was created and published.
    [[nodiscard]] bool initialize(std::string_view suffix) noexcept;

    /// @brief Whether the segment was created and published.
    [[nodiscard]] bool is_open() const noexcept;

    /// @brief Published segment name.
    /// @return Borrowed name owned by the guard.
    [[nodiscard]] const std::string& name() const noexcept;

private:
    std::unique_ptr<EmbeddedTimeBase, EmbeddedTimeBaseDeleter> base_{};
};

/// @brief Compiled multiplexed input wait set for one application runtime.
///
/// Owns the fixed `EventConsumerSet<16>` behind an opaque compiled
/// implementation so the definitions support does not pull the transport
/// wait-set chain into every custom-policy translation unit.
class ApplicationConsumerSet {
public:
    /// @brief Construct an uninitialized consumer set without allocating.
    ApplicationConsumerSet() noexcept;
    /// @brief Release the compiled wait set and its attachments.
    ~ApplicationConsumerSet();

    /// @brief Copying is impossible: the set owns transport handles.
    ApplicationConsumerSet(const ApplicationConsumerSet&) = delete;
    /// @brief Copy assignment is impossible: the set owns transport handles.
    ApplicationConsumerSet& operator=(const ApplicationConsumerSet&) = delete;
    /// @brief Moving is impossible: the set owns stable-address handles.
    ApplicationConsumerSet(ApplicationConsumerSet&&) = delete;
    /// @brief Move assignment is impossible: the set owns stable-address handles.
    ApplicationConsumerSet& operator=(ApplicationConsumerSet&&) = delete;

    /// @brief Create the wait set on `node`.
    /// @param node Transport node that must outlive the set.
    /// @return `true` when the wait set was created successfully.
    [[nodiscard]] bool initialize(com::Node& node) noexcept;

    /// @brief Whether the wait set exists and was created successfully.
    [[nodiscard]] bool valid() const noexcept;

    /// @brief Attach one event consumer listener.
    /// @param consumer Consumer that must outlive the attachment.
    /// @return `true` when attached.
    [[nodiscard]] bool attach(com::IEventConsumer& consumer) noexcept;

    /// @brief Drain every attached consumer once.
    /// @return `true` when every consumer drained cleanly.
    [[nodiscard]] bool drain_all() noexcept;

    /// @brief Wait for one notification batch or timeout.
    /// @param timeout Maximum wait duration.
    /// @return `true` when the wait completed successfully (event or timeout).
    [[nodiscard]] bool wait_for(std::chrono::milliseconds timeout) noexcept;

private:
    /// @brief Compiled wait-set state.
    class Impl;
    std::unique_ptr<Impl> impl_{};
};

/// @brief Process-wide SIGPIPE disposition guard (defined in application_impl_definitions.hpp).
class SigpipeGuard;

/// @brief Read the lost-record count from a transport-loss report.
///
/// Compiled in `src/app/settings_bootstrap.cpp`; the core definitions support
/// calls it through a completed `com::LossInfo` without pulling the loss-info
/// header into the core include closure.
///
/// @param loss Transport-loss report.
/// @return Number of lost records carried by the report.
[[nodiscard]] std::size_t loss_count(const com::LossInfo& loss) noexcept;

/// @brief Runtime state behind `ApplicationImpl<Policy>`.
///
/// Owns the application name, identity, time-base mode, optional embedded time
/// base, transport node, TelemetryCore, lazy meter pointer, event
/// subscriptions/outputs, event consumer set, optional supervision,
/// diagnostics, SIGPIPE guard and shutdown flags. The destructor and the
/// constructor-adjacent lifecycle bodies are defined in the core definitions
/// support where every pointed-to type is complete.
///
/// @tparam Policy Stateless TelemetryCore policy.
template <class Policy> class ApplicationImplState {
public:
    /// @brief Store the creation inputs; `initialize` performs the setup.
    ///
    /// @param app_name Fallback application name.
    /// @param mode Requested time-base ownership.
    ApplicationImplState(std::string app_name, TimeBaseMode mode) noexcept
        : app_name_(std::move(app_name)), mode_(mode) {}

    /// @brief Destroy the runtime state.
    ~ApplicationImplState();

    /// @brief Copying is impossible: the state owns process-global resources.
    ApplicationImplState(const ApplicationImplState&) = delete;
    /// @brief Copy assignment is impossible: the state owns process-global resources.
    ApplicationImplState& operator=(const ApplicationImplState&) = delete;
    /// @brief Moving is impossible: the state owns stable-address resources.
    ApplicationImplState(ApplicationImplState&&) = delete;
    /// @brief Move assignment is impossible: the state owns stable-address resources.
    ApplicationImplState& operator=(ApplicationImplState&&) = delete;

    /// @brief Perform the whole cold-path bootstrap.
    [[nodiscard]] core::Result<void, ApplicationCreateError>
    initialize(int argc, const char* const argv[]) noexcept;

    /// @brief Whether `--help` short-circuited creation.
    [[nodiscard]] bool help_requested() const noexcept { return help_requested_; }

    /// @brief Run the blocking input loop.
    [[nodiscard]] core::Result<StopReason> run() noexcept;

    /// @brief Run `step` under the TelemetryCore stop-observation loop.
    [[nodiscard]] core::Result<StopReason> run_cycle(std::function<bool()> step) noexcept;

    /// @brief Whether optional supervision was constructed.
    [[nodiscard]] bool supervised() const noexcept { return supervision_.supervised(); }

    /// @brief Report one checkpoint id on the PHM channel.
    [[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept {
        return supervision_.report_checkpoint(checkpoint_id);
    }

    /// @brief Report one health state on the PHM channel.
    [[nodiscard]] com::Status report_health(phm::HealthState state) noexcept {
        return supervision_.report_health(state);
    }

    /// @brief Report explicit lifecycle `Initialized`.
    [[nodiscard]] com::Status report_initialized() noexcept {
        return lifecycle_reporter_.has_value()
                   ? lifecycle_reporter_->publish(contracts::ApplicationPhase::Initialized)
                   : com::Status{std::unexpected(com::Error::InvalidState)};
    }

    /// @brief Report EM readiness and explicit lifecycle `Running`.
    [[nodiscard]] com::Status report_ready() noexcept {
        if (lifecycle_reporter_.has_value()) {
            static_cast<void>(lifecycle_reporter_->publish(contracts::ApplicationPhase::Running));
        }
        return supervision_.report_ready();
    }

    /// @brief Report explicit lifecycle `Failed` with a bounded reason.
    [[nodiscard]] com::Status report_failed(std::string_view detail = {}) noexcept {
        return lifecycle_reporter_.has_value()
                   ? lifecycle_reporter_->publish(contracts::ApplicationPhase::Failed, detail)
                   : com::Status{std::unexpected(com::Error::InvalidState)};
    }

    /// @brief Read the current SM Function Group state without blocking.
    [[nodiscard]] com::Result<nexigen::contracts::GroupStatePayload> group_state() const noexcept {
        return supervision_.group_state();
    }

    /// @brief Send one SM trigger request and return the arbitration response.
    [[nodiscard]] com::Result<nexigen::contracts::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout) noexcept {
        return supervision_.trigger(target_state, requester_id, timeout);
    }

    /// @brief Drain telemetry and restore process-global state (idempotent).
    [[nodiscard]] core::Status shutdown() noexcept;

    /// @brief Create a counter under the app meter.
    [[nodiscard]] typename Application<Policy>::Counter* counter(std::string_view name,
                                                                 std::string_view unit) noexcept;

    /// @brief Create an integer gauge under the app meter.
    [[nodiscard]] typename Application<Policy>::Gauge* gauge(std::string_view name,
                                                             std::string_view unit) noexcept;

    /// @brief Create an explicit-bucket histogram under the app meter.
    [[nodiscard]] typename Application<Policy>::Histogram*
    histogram(std::string_view name, std::span<const double> bounds,
              std::string_view unit) noexcept;

    /// @brief The application's transport node.
    [[nodiscard]] com::Node& node() noexcept;

    /// @brief Application logger handle.
    [[nodiscard]] core::Result<typename Policy::Logger*> logger() noexcept;

    /// @brief Application tracer handle for one scope.
    [[nodiscard]] core::Result<nexigen::tracing::Tracer<256U, 8U>*>
    tracer_for(std::string_view scope) noexcept;

    /// @brief Collected cold-path declaration failures.
    [[nodiscard]] std::span<const core::SettingsDiagnostic> diagnostics() const noexcept {
        return diagnostics_;
    }

    /// @brief Render the runtime for diagnostics.
    [[nodiscard]] std::string to_string() const {
        return std::format("Application(name={}, mode={}, initialized={}, diagnostics={})",
                           app_name_, app::to_string(mode_), infra_ != nullptr,
                           diagnostics_.size());
    }

    /// @brief Number of attached input subscriptions.
    [[nodiscard]] std::size_t subscription_count() const noexcept { return subscriptions_.size(); }

    /// @brief Channel limits shared by inputs and outputs.
    [[nodiscard]] const com::ChannelConfig& channel_config() const noexcept { return config_; }

    /// @brief Canonical identity text used on producer headers.
    [[nodiscard]] std::string_view identity_text() const noexcept { return app_id_.text(); }

    /// @brief Retain one cold-path declaration failure.
    void record_failure(std::string_view field, std::string_view message) {
        diagnostics_.push_back(core::SettingsDiagnostic{core::SettingsSource::Computed,
                                                        std::string(field), std::string(message)});
    }

    /// @brief Create the early lifecycle reporter and publish its bootstrap phases.
    void create_early_lifecycle_reporter(std::string_view run_id) noexcept {
        auto reporter = ApplicationLifecycleReporter::create(*node_, run_id, app_id_, app_name_);
        if (!reporter) {
            report_lifecycle_bootstrap_failure("lifecycle reporter unavailable (" +
                                               std::string(com::to_string(reporter.error())) + ")");
            return;
        }
        lifecycle_reporter_.emplace(std::move(*reporter));
        const com::Status initializing =
            lifecycle_reporter_->publish(contracts::ApplicationPhase::Initializing);
        if (!initializing) {
            report_lifecycle_bootstrap_failure("lifecycle phase Initializing publish failed (" +
                                               std::string(com::to_string(initializing.error())) +
                                               ")");
        }
    }

    /// @brief Best-effort lifecycle `Failed` publication with bounded detail.
    void publish_failed_phase(std::string_view detail) noexcept {
        if (lifecycle_reporter_.has_value()) {
            static_cast<void>(
                lifecycle_reporter_->publish(contracts::ApplicationPhase::Failed, detail));
        }
    }

    /// @brief Attach one consumer to the application WaitSet.
    [[nodiscard]] bool attach_input(com::IEventConsumer& consumer,
                                    std::string_view service) noexcept;

    /// @brief Log one transport-loss report through the infrastructure logger.
    void log_input_loss(const com::LossInfo& loss) noexcept;

    /// @brief Store one type-erased input attachment.
    void store_input(std::unique_ptr<detail::InputAttachment> input) noexcept;

    /// @brief Store one type-erased output attachment.
    void store_output(std::unique_ptr<detail::OutputAttachment> output) noexcept;

    /// @brief Whether the runtime infrastructure exists.
    [[nodiscard]] bool initialized() const noexcept { return infra_ != nullptr; }

    /// @brief Whether `shutdown()` already ran.
    [[nodiscard]] bool shutdown_done() const noexcept { return shutdown_done_; }

    /// @brief Whether any declaration recorded a diagnostic.
    [[nodiscard]] bool has_diagnostics() const noexcept { return !diagnostics_.empty(); }

    /// @brief Drain every attached input once.
    [[nodiscard]] bool drain_inputs() noexcept {
        if (!consumer_set_.valid()) {
            return true;
        }
        return consumer_set_.drain_all();
    }

private:
    /// @brief Create the app meter lazily on the first instrument request.
    [[nodiscard]] bool ensure_meter() noexcept;

    friend class ApplicationImpl<Policy>;

    std::string app_name_{}; ///< Effective long application name.
    core::AppId app_id_{};   ///< Required canonical identity for headers and telemetry.
    TimeBaseMode mode_{TimeBaseMode::External}; ///< Selected time-base ownership.
    detail::EmbeddedTimeBaseGuard embedded_{};  ///< Local base in Embedded mode.
    std::unique_ptr<com::Node> node_{};         ///< One transport node for input and outputs.
    std::optional<ApplicationLifecycleReporter>
        lifecycle_reporter_{};                               ///< Early best-effort phase reporter.
    std::unique_ptr<TelemetryCore<Policy, 256, 8>> infra_{}; ///< Telemetry/runtime owner.
    metrics::Meter* meter_{nullptr};                         ///< Lazily created app meter.
    std::vector<std::unique_ptr<detail::InputAttachment>> subscriptions_{}; ///< Type-erased inputs.
    detail::ApplicationConsumerSet consumer_set_{};                         ///< Input WaitSet.
    ApplicationSupervision supervision_{}; ///< Optional PHM/EM/SM supervision ownership.
    std::vector<std::unique_ptr<detail::OutputAttachment>>
        outputs_{};                                       ///< Type-erased output ports.
    std::vector<core::SettingsDiagnostic> diagnostics_{}; ///< Retained cold-path failures.
    std::unique_ptr<detail::SigpipeGuard> sigpipe_{};     ///< Process-global SIGPIPE guard.
    bool help_requested_{false};                          ///< `--help` short-circuited `create`.
    bool shutdown_done_{false};                           ///< Idempotence bit for `shutdown()`.
    com::ChannelConfig config_{}; ///< Channel limits shared by input and outputs.
};

// --- ApplicationImpl forwarding definitions --------------------------------

template <class Policy>
ApplicationImpl<Policy>::ApplicationImpl(std::string app_name, TimeBaseMode mode) noexcept
    : state_(std::make_unique<detail::ApplicationImplState<Policy>>(std::move(app_name), mode)) {}

template <class Policy> ApplicationImpl<Policy>::~ApplicationImpl() = default;

template <class Policy>
core::Result<void, ApplicationCreateError>
ApplicationImpl<Policy>::initialize(int argc, const char* const argv[]) noexcept {
    return state_->initialize(argc, argv);
}

template <class Policy> bool ApplicationImpl<Policy>::help_requested() const noexcept {
    return state_->help_requested();
}

template <class Policy> core::Result<StopReason> ApplicationImpl<Policy>::run() noexcept {
    return state_->run();
}

template <class Policy>
core::Result<StopReason> ApplicationImpl<Policy>::run_cycle(std::function<bool()> step) noexcept {
    return state_->run_cycle(std::move(step));
}

template <class Policy> bool ApplicationImpl<Policy>::supervised() const noexcept {
    return state_->supervised();
}

template <class Policy>
com::Status ApplicationImpl<Policy>::report_checkpoint(std::uint32_t checkpoint_id) noexcept {
    return state_->report_checkpoint(checkpoint_id);
}

template <class Policy>
com::Status ApplicationImpl<Policy>::report_health(phm::HealthState state) noexcept {
    return state_->report_health(state);
}

template <class Policy> com::Status ApplicationImpl<Policy>::report_ready() noexcept {
    return state_->report_ready();
}

template <class Policy> com::Status ApplicationImpl<Policy>::report_initialized() noexcept {
    return state_->report_initialized();
}

template <class Policy>
com::Status ApplicationImpl<Policy>::report_failed(std::string_view detail) noexcept {
    return state_->report_failed(detail);
}

template <class Policy>
com::Result<nexigen::contracts::GroupStatePayload>
ApplicationImpl<Policy>::group_state() const noexcept {
    return state_->group_state();
}

template <class Policy>
com::Result<nexigen::contracts::TriggerResponse>
ApplicationImpl<Policy>::trigger(std::string_view target_state, std::string_view requester_id,
                                 std::chrono::milliseconds timeout) noexcept {
    return state_->trigger(target_state, requester_id, timeout);
}

template <class Policy> core::Status ApplicationImpl<Policy>::shutdown() noexcept {
    return state_->shutdown();
}

template <class Policy> com::Node& ApplicationImpl<Policy>::node() noexcept {
    return state_->node();
}

template <class Policy>
core::Result<typename Policy::Logger*> ApplicationImpl<Policy>::logger() noexcept {
    return state_->logger();
}

template <class Policy>
core::Result<nexigen::tracing::Tracer<256U, 8U>*>
ApplicationImpl<Policy>::tracer_for(std::string_view scope) noexcept {
    return state_->tracer_for(scope);
}

template <class Policy>
std::span<const core::SettingsDiagnostic> ApplicationImpl<Policy>::diagnostics() const noexcept {
    return state_->diagnostics();
}

template <class Policy> std::string ApplicationImpl<Policy>::to_string() const {
    return state_->to_string();
}

template <class Policy> std::size_t ApplicationImpl<Policy>::subscription_count() const noexcept {
    return state_->subscription_count();
}

template <class Policy>
const com::ChannelConfig& ApplicationImpl<Policy>::channel_config() const noexcept {
    return state_->channel_config();
}

template <class Policy> std::string_view ApplicationImpl<Policy>::identity_text() const noexcept {
    return state_->identity_text();
}

template <class Policy>
void ApplicationImpl<Policy>::record_failure(std::string_view field, std::string_view message) {
    state_->record_failure(field, message);
}

template <class Policy>
bool ApplicationImpl<Policy>::attach_input(com::IEventConsumer& consumer,
                                           std::string_view service) noexcept {
    return state_->attach_input(consumer, service);
}

template <class Policy>
void ApplicationImpl<Policy>::log_input_loss(const com::LossInfo& loss) noexcept {
    state_->log_input_loss(loss);
}

template <class Policy>
void ApplicationImpl<Policy>::store_input(std::unique_ptr<detail::InputAttachment> input) noexcept {
    state_->store_input(std::move(input));
}

template <class Policy>
void ApplicationImpl<Policy>::store_output(
    std::unique_ptr<detail::OutputAttachment> output) noexcept {
    state_->store_output(std::move(output));
}

template <class Policy> bool ApplicationImpl<Policy>::initialized() const noexcept {
    return state_->initialized();
}

template <class Policy> bool ApplicationImpl<Policy>::shutdown_done() const noexcept {
    return state_->shutdown_done();
}

template <class Policy> bool ApplicationImpl<Policy>::has_diagnostics() const noexcept {
    return state_->has_diagnostics();
}

template <class Policy> bool ApplicationImpl<Policy>::drain_inputs() noexcept {
    return state_->drain_inputs();
}

} // namespace detail

} // namespace nexigen::app
