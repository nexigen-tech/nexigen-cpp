/// @file
/// @brief Optional supervision ownership helper for the application runtime.
///
/// Extracted from `detail/application_impl.hpp` so the lifecycle body owns one
/// `ApplicationSupervision` helper instead of the PHM/EM/SM handles directly.
/// The helper owns channel resolution, fail-fast handle construction, reporting
/// and query delegation, and the ordered shutdown release. It is a declaration
/// surface over an opaque compiled implementation; the heavy com/field/client/
/// contracts/phm/sm includes stay in the compiled application unit. It is
/// COM-gated definitions support installed with the application support headers,
/// not public API.
///
/// @note Spec `app/compile-surface`, requirement "The application runtime body
///       separates supervision from lifecycle".
/// @note Spec `app/supervision`.
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <nexigen/app/application_create_error.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/phm/health_state.hpp>

namespace nexigen::app {

struct SupervisionSettings;

namespace detail {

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
    /// Construction is fail-fast: a failing service name, claim configuration,
    /// entity, reporter, listener or client returns the mapped
    /// `ApplicationCreateError` and leaves supervision disabled.
    ///
    /// @param node Transport node that owns the supervision endpoints.
    /// @param settings Supervision overrides from the merged application settings.
    /// @param app_id Canonical application identifier.
    /// @param app_name Effective application name.
    /// @return OK when disabled or all handles opened; otherwise the mapped
    ///         creation error.
    /// @note Cold path only.
    [[nodiscard]] core::Result<void, ApplicationCreateError>
    initialize(com::Node& node, const SupervisionSettings& settings, std::string_view app_id,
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

} // namespace detail
} // namespace nexigen::app
