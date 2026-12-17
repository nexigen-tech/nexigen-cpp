/// @file
/// @brief Declaration surface for the `Application<Policy>` runtime body.
///
/// This header declares `detail::ApplicationImpl<Policy>` over an opaque
/// `std::unique_ptr<detail::ApplicationImplState<Policy>>`. The runtime state
/// and method bodies live in the installed definitions-support headers
/// (`application_impl_state.hpp`, `application_impl_definitions.hpp`,
/// `application_instruments_definitions.hpp` and the public
/// `application_events.hpp`). A user-defined policy includes
/// `nexigen/app/detail/application_impl_definitions.hpp` plus the optional
/// feature headers it uses in the translation unit that instantiates
/// `Application<Policy>`.
///
/// @note Spec `app/compile-surface`, requirement "The application runtime body
///       separates declaration and optional definitions".
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <nexigen/app/application.hpp>

namespace nexigen::app::detail {

/// @brief Opaque runtime state owned by one `ApplicationImpl<Policy>`.
///
/// Defined in `nexigen/app/detail/application_impl_state.hpp`; only the
/// definitions-support headers complete the type.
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

    /// @brief Report EM readiness on the derived channel.
    [[nodiscard]] com::Status report_ready() noexcept;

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

} // namespace nexigen::app::detail
