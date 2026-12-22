// nexigen::app — supervision channel-name resolution (change
// add-supervised-application-runtime; capability app/supervision).
//
// Supervision is enabled when the loaded snapshot `function_group` or the
// `NEXIGEN_FUNCTION_GROUP` fallback is non-empty; the snapshot group wins.
// Cold path only: resolves the names once inside `Application::create`.

#include <nexigen/app/supervision_channels.hpp>

#include <string>

namespace nexigen::app {

std::string SupervisionChannels::to_string() const {
    return "SupervisionChannels(enabled=" + std::string(enabled ? "true" : "false") +
           ", checkpoint_service=\"" + checkpoint_service + "\", health_service=\"" +
           health_service + "\", readiness_service=\"" + readiness_service +
           "\", function_group=\"" + function_group + "\", group_state_service=\"" +
           group_state_service + "\", trigger_service=\"" + trigger_service +
           "\", claim_channel=\"" + claim_channel + "\", claim_event=\"" + claim_event +
           "\", claim_interval_ms=" + std::to_string(claim_interval.count()) +
           ", claim_enabled=" + std::string(claim_enabled ? "true" : "false") + ")";
}

SupervisionChannels resolve_supervision_channels(const SupervisionSettings& settings,
                                                 std::string_view app_id, std::string_view app_name,
                                                 std::string_view environment_function_group) {
    SupervisionChannels channels{};
    if (settings.function_group.empty() && environment_function_group.empty()) {
        return channels;
    }

    channels.enabled = true;
    channels.checkpoint_service = settings.checkpoint_service.empty()
                                      ? "Nexigen/PHM/" + std::string(app_id)
                                      : settings.checkpoint_service;
    channels.health_service = settings.health_service.empty()
                                  ? "Nexigen/PHM/" + std::string(app_id) + "/health"
                                  : settings.health_service;
    channels.readiness_service = "Nexigen/EM/State/" + std::string(app_name);
    channels.function_group = settings.function_group.empty()
                                  ? std::string(environment_function_group)
                                  : settings.function_group;
    channels.group_state_service = "Nexigen/SM/State/" + channels.function_group;
    channels.trigger_service = settings.trigger_service.empty()
                                   ? std::string("Nexigen/SM/TriggerIn")
                                   : settings.trigger_service;
    channels.claim_channel = settings.claim.channel;
    channels.claim_event = settings.claim.event;
    channels.claim_interval = settings.claim.interval;
    channels.claim_enabled = !channels.claim_channel.empty() && !channels.claim_event.empty();
    return channels;
}

} // namespace nexigen::app
