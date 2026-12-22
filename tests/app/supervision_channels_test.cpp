// Tests for app::resolve_supervision_channels (change
// add-supervised-application-runtime; capability app/supervision).

#include "app_test_support.hpp"

#include <nexigen/app/supervision_channels.hpp>

namespace {

void test_supervision_channels_disabled() {
    app::SupervisionSettings settings{};
    settings.checkpoint_service = "Nexigen/PHM/Override";
    settings.health_service = "Nexigen/PHM/Override/health";
    settings.trigger_service = "Nexigen/SM/CustomTrigger";
    settings.claim.channel = "Nexigen/PHM/Claim";
    settings.claim.event = "Nexigen/PHM/ClaimEvent";

    const app::SupervisionChannels channels =
        app::resolve_supervision_channels(settings, "SIM_RECV", "sim_receiver", "");
    NX_CHECK(!channels.enabled);
    NX_CHECK(channels.checkpoint_service.empty());
    NX_CHECK(channels.health_service.empty());
    NX_CHECK(channels.readiness_service.empty());
    NX_CHECK(channels.function_group.empty());
    NX_CHECK(channels.group_state_service.empty());
    NX_CHECK(channels.trigger_service.empty());
    NX_CHECK(!channels.claim_enabled);
}

void test_supervision_channels_snapshot_group_enables() {
    app::SupervisionSettings settings{};
    settings.function_group = "SnapshotGroup";
    const app::SupervisionChannels channels =
        app::resolve_supervision_channels(settings, "SIM_RECV", "sim_receiver", "");
    NX_CHECK(channels.enabled);
    NX_CHECK(channels.function_group == "SnapshotGroup");
    NX_CHECK(channels.group_state_service == "Nexigen/SM/State/SnapshotGroup");
}

void test_supervision_channels_convention() {
    const app::SupervisionSettings settings{};
    const app::SupervisionChannels channels =
        app::resolve_supervision_channels(settings, "SIM_RECV", "sim_receiver", "Simulation");
    NX_CHECK(channels.enabled);
    NX_CHECK(channels.checkpoint_service == "Nexigen/PHM/SIM_RECV");
    NX_CHECK(channels.health_service == "Nexigen/PHM/SIM_RECV/health");
    NX_CHECK(channels.readiness_service == "Nexigen/EM/State/sim_receiver");
    NX_CHECK(channels.function_group == "Simulation");
    NX_CHECK(channels.group_state_service == "Nexigen/SM/State/Simulation");
    NX_CHECK(channels.trigger_service == "Nexigen/SM/TriggerIn");
    NX_CHECK(!channels.claim_enabled);

    const std::string text = channels.to_string();
    NX_CHECK(text.find("Nexigen/PHM/SIM_RECV") != std::string::npos);
    NX_CHECK(text.find("Nexigen/SM/State/Simulation") != std::string::npos);
    NX_CHECK(std::format("{}", channels) == text);
}

void test_supervision_channels_override() {
    app::SupervisionSettings settings{};
    settings.checkpoint_service = "Nexigen/PHM/Simulation/vector_receiver";
    settings.health_service = "Nexigen/PHM/Simulation/vector_receiver/health";
    settings.function_group = "Motion";
    settings.trigger_service = "Nexigen/SM/MotionTrigger";
    settings.claim.channel = "Nexigen/PHM/Claim";
    settings.claim.event = "Nexigen/PHM/ClaimEvent";
    settings.claim.interval = std::chrono::milliseconds{500};

    const app::SupervisionChannels channels =
        app::resolve_supervision_channels(settings, "SIM_RECV", "sim_receiver", "Simulation");
    NX_CHECK(channels.enabled);
    NX_CHECK(channels.checkpoint_service == "Nexigen/PHM/Simulation/vector_receiver");
    NX_CHECK(channels.health_service == "Nexigen/PHM/Simulation/vector_receiver/health");
    NX_CHECK(channels.function_group == "Motion");
    NX_CHECK(channels.group_state_service == "Nexigen/SM/State/Motion");
    NX_CHECK(channels.trigger_service == "Nexigen/SM/MotionTrigger");
    NX_CHECK(channels.claim_enabled);
    NX_CHECK(channels.claim_interval == std::chrono::milliseconds{500});
}

void test_supervision_channels_empty_override_falls_back() {
    app::SupervisionSettings settings{};
    // Only the health name is overridden; every other field falls back.
    settings.health_service = "Nexigen/PHM/Custom/health";
    settings.claim.channel = "Nexigen/PHM/Claim";
    settings.claim.event.clear(); // one half of the claim pair keeps it off.

    const app::SupervisionChannels channels =
        app::resolve_supervision_channels(settings, "SIM_RECV", "sim_receiver", "Simulation");
    NX_CHECK(channels.checkpoint_service == "Nexigen/PHM/SIM_RECV");
    NX_CHECK(channels.health_service == "Nexigen/PHM/Custom/health");
    NX_CHECK(channels.group_state_service == "Nexigen/SM/State/Simulation");
    NX_CHECK(!channels.claim_enabled);
}

} // namespace

void run_app_supervision_channels_suites() {
    run_suite("supervision_channels_off", test_supervision_channels_disabled);
    run_suite("supervision_channels_snapshot", test_supervision_channels_snapshot_group_enables);
    run_suite("supervision_channels_conv", test_supervision_channels_convention);
    run_suite("supervision_channels_over", test_supervision_channels_override);
    run_suite("supervision_channels_fall", test_supervision_channels_empty_override_falls_back);
}
