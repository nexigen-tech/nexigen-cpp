/// @file
/// @brief Optional supervision ownership helper for the application runtime.
///
/// Extracted from `detail/application_impl.hpp` so the lifecycle body owns one
/// `ApplicationSupervision` helper instead of the PHM/EM/SM handles directly.
/// The helper owns channel resolution, fail-fast handle construction, reporting
/// and query delegation, and the ordered shutdown release. It is COM-gated
/// definitions support installed with the application support headers, not
/// public API.
///
/// @note Spec `app/compile-surface`, requirement "The application runtime body
///       separates supervision from lifecycle".
/// @note Spec `app/supervision`.
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <utility>

#include <nexigen/app/application_create_error.hpp>
#include <nexigen/app/supervision_channels.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/supervised_entity.hpp>
#include <nexigen/sm/application_state_reporter.hpp>

namespace nexigen::app::detail {

/// @brief Owns the optional PHM/EM/SM supervision handles of an application.
///
/// The handles are constructed once during `ApplicationImpl::initialize` in
/// the historical order (PHM entity, SM readiness reporter, SM group-state
/// listener, SM trigger client), with every transport failure mapped through
/// `ApplicationCreateError::from_transport`. Reporting and query methods
/// preserve the original `InvalidState` / argument validation contracts and
/// `shutdown()` releases the handles in the historical reverse order.
///
/// @note Spec `app/supervision`, requirement "Supervision handles are
///       constructed once and fail-fast".
class ApplicationSupervision {
public:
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
               std::string_view app_name) noexcept {
        const char* const environment_group = std::getenv("NEXIGEN_FUNCTION_GROUP");
        channels_ = resolve_supervision_channels(settings, app_id, app_name,
                                                 environment_group == nullptr
                                                     ? std::string_view{}
                                                     : std::string_view{environment_group});
        if (!channels_.enabled) {
            return {};
        }

        auto checkpoint = com::ServiceName::create(channels_.checkpoint_service.c_str());
        if (!checkpoint) {
            return std::unexpected(transport_error(checkpoint.error()));
        }
        auto health = com::ServiceName::create(channels_.health_service.c_str());
        if (!health) {
            return std::unexpected(transport_error(health.error()));
        }

        std::optional<phm::ClaimConfig> claim{};
        if (channels_.claim_enabled) {
            auto claim_channel = com::ServiceName::create(channels_.claim_channel.c_str());
            if (!claim_channel) {
                return std::unexpected(transport_error(claim_channel.error()));
            }
            auto claim_event = com::ServiceName::create(channels_.claim_event.c_str());
            if (!claim_event) {
                return std::unexpected(transport_error(claim_event.error()));
            }
            claim.emplace(phm::ClaimConfig{*claim_channel, *claim_event, channels_.claim_interval});
        }

        auto entity = phm::SupervisedEntity::create(node, app_name, *checkpoint, *health, claim);
        if (!entity) {
            return std::unexpected(transport_error(entity.error()));
        }
        supervised_entity_.emplace(std::move(*entity));

        auto reporter = nexigen::sm::ApplicationStateReporter::create(node, app_name);
        if (!reporter) {
            return std::unexpected(transport_error(reporter.error()));
        }
        readiness_reporter_.emplace(std::move(*reporter));

        auto group_name = com::ServiceName::create(channels_.group_state_service.c_str());
        if (!group_name) {
            return std::unexpected(transport_error(group_name.error()));
        }
        auto reader =
            com::FieldListener<nexigen::contracts::GroupStatePayload>::open(node, *group_name);
        if (!reader) {
            return std::unexpected(transport_error(reader.error()));
        }
        group_state_reader_.emplace(std::move(*reader));

        auto trigger_name = com::ServiceName::create(channels_.trigger_service.c_str());
        if (!trigger_name) {
            return std::unexpected(transport_error(trigger_name.error()));
        }
        auto client = com::Client<nexigen::contracts::TriggerRequest,
                                  nexigen::contracts::TriggerResponse>::create(node, *trigger_name);
        if (!client) {
            return std::unexpected(transport_error(client.error()));
        }
        trigger_client_.emplace(std::move(*client));
        return {};
    }

    /// @brief Whether optional supervision was constructed.
    [[nodiscard]] bool supervised() const noexcept { return supervised_entity_.has_value(); }

    /// @brief Report one checkpoint id on the PHM channel.
    ///
    /// @param checkpoint_id Checkpoint identifier.
    /// @return The PHM status, or `InvalidState` when supervision is absent.
    [[nodiscard]] com::Status report_checkpoint(std::uint32_t checkpoint_id) noexcept {
        if (!supervised_entity_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return supervised_entity_->report_checkpoint(checkpoint_id);
    }

    /// @brief Report one health state on the PHM channel.
    ///
    /// @param state Health state to publish.
    /// @return The PHM status, or `InvalidState` when supervision is absent.
    [[nodiscard]] com::Status report_health(phm::HealthState state) noexcept {
        if (!supervised_entity_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return supervised_entity_->report_health(state);
    }

    /// @brief Report EM readiness on the derived channel.
    ///
    /// @return The notifier status, or `InvalidState` when supervision is absent.
    [[nodiscard]] com::Status report_ready() noexcept {
        if (!readiness_reporter_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return readiness_reporter_->report(nexigen::contracts::AppState::Running);
    }

    /// @brief Read the current SM Function Group state without blocking.
    ///
    /// @return The current group-state payload, or `InvalidState` when
    ///         supervision is absent.
    [[nodiscard]] com::Result<nexigen::contracts::GroupStatePayload> group_state() const noexcept {
        if (!group_state_reader_) {
            return std::unexpected(com::Error::InvalidState);
        }
        return group_state_reader_->get();
    }

    /// @brief Send one SM trigger request and return the arbitration response.
    ///
    /// @param target_state Requested target state name.
    /// @param requester_id Requester identifier.
    /// @param timeout Arbitration timeout.
    /// @return The trigger response, `InvalidState` when supervision is absent
    ///         or `InvalidArgument` when a name does not fit its request field.
    [[nodiscard]] com::Result<nexigen::contracts::TriggerResponse>
    trigger(std::string_view target_state, std::string_view requester_id,
            std::chrono::milliseconds timeout = std::chrono::milliseconds{100}) noexcept {
        if (!trigger_client_) {
            return std::unexpected(com::Error::InvalidState);
        }
        nexigen::contracts::TriggerRequest request{};
        if (!fill_name(request.function_group, channels_.function_group) ||
            !fill_name(request.target_state, target_state) ||
            !fill_name(request.requester_id, requester_id)) {
            return std::unexpected(com::Error::InvalidArgument);
        }
        return trigger_client_->call(request, timeout);
    }

    /// @brief Release supervision handles in the historical shutdown order.
    ///
    /// Resets trigger client, group-state listener, readiness reporter and PHM
    /// entity, leaving the resolved channel names intact for diagnostics.
    void shutdown() noexcept {
        trigger_client_.reset();
        group_state_reader_.reset();
        readiness_reporter_.reset();
        supervised_entity_.reset();
    }

private:
    /// @brief Copy a bounded name into a fixed SM request buffer.
    template <std::size_t N>
    [[nodiscard]] static bool fill_name(char (&destination)[N], std::string_view text) noexcept {
        if (text.size() >= N) {
            return false;
        }
        for (std::size_t index = 0; index < text.size(); ++index) {
            destination[index] = text[index];
        }
        destination[text.size()] = '\0';
        return true;
    }

    /// @brief Map a transport failure onto the application's error vocabulary.
    [[nodiscard]] static ApplicationCreateError transport_error(com::Error error) noexcept {
        return ApplicationCreateError::from_transport(error);
    }

    SupervisionChannels channels_{}; ///< Resolved supervision service names.
    std::optional<phm::SupervisedEntity> supervised_entity_{}; ///< PHM checkpoint/health handle.
    std::optional<nexigen::sm::ApplicationStateReporter> readiness_reporter_{}; ///< EM readiness.
    std::optional<com::FieldListener<nexigen::contracts::GroupStatePayload>>
        group_state_reader_{}; ///< SM state.
    std::optional<
        com::Client<nexigen::contracts::TriggerRequest, nexigen::contracts::TriggerResponse>>
        trigger_client_{}; ///< SM trigger.
};

/// @brief Free diagnostic helper mirroring `ApplicationSupervision::to_string()`.
///
/// @param supervision Helper to render.
/// @return Text naming whether supervision is constructed.
[[nodiscard]] inline std::string to_string(const ApplicationSupervision& supervision) {
    return supervision.supervised() ? "ApplicationSupervision(enabled)"
                                    : "ApplicationSupervision(disabled)";
}

} // namespace nexigen::app::detail
