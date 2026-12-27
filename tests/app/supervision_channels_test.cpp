// Tests for app::resolve_supervision_channels (change
// add-supervised-application-runtime; capability app/supervision; run-scoped
// by run-scoped-platform-channels).

#include "app_test_support.hpp"

#include <nexigen/app/supervision_channels.hpp>

namespace {
inline core::Result<app::SupervisionChannels>
resolve_channels(const app::SupervisionSettings& settings, std::string_view run_id,
                 std::string_view app_id, std::string_view app_name,
                 std::string_view environment_group) {
    const auto validated = app::make_validated_supervision_settings(settings);
    if (!validated) {
        return std::unexpected(validated.error());
    }
    return app::resolve_supervision_channels(*validated, run_id, app_id, app_name,
                                             environment_group);
}
inline core::Result<app::SupervisionChannels>
resolve_channels(const app::ValidatedSupervisionSettings& settings, std::string_view run_id,
                 std::string_view app_id, std::string_view app_name,
                 std::string_view environment_group) {
    return app::resolve_supervision_channels(settings, run_id, app_id, app_name, environment_group);
}

app::SupervisionChannels resolve_required(const app::SupervisionSettings& settings,
                                          std::string_view run_id, std::string_view app_id,
                                          std::string_view app_name, std::string_view group) {
    auto channels = resolve_channels(settings, run_id, app_id, app_name, group);
    NX_CHECK(channels.has_value());
    return channels.has_value() ? *channels : app::SupervisionChannels{};
}

void test_supervision_channels_disabled() {
    app::SupervisionSettings settings{};
    settings = settings.with_checkpoint_service("Nexigen/PHM/Override");
    settings = settings.with_health_service("Nexigen/PHM/Override/health");
    settings = settings.with_trigger_service("Nexigen/SM/CustomTrigger");
    settings = settings.with_claim(settings.claim().with_channel("Nexigen/PHM/Claim"));
    settings = settings.with_claim(settings.claim().with_event("Nexigen/PHM/ClaimEvent"));

    const app::SupervisionChannels channels =
        resolve_required(settings, "run-42", "SIM_RECV", "sim_receiver", "");
    NX_CHECK(!channels.enabled);
    NX_CHECK(channels.run_scope.empty());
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
    settings = settings.with_function_group("SnapshotGroup");
    // @scenario app/supervision#Group state uses the run-scoped status channel
    const app::SupervisionChannels channels =
        resolve_required(settings, "run-42", "SIM_RECV", "sim_receiver", "");
    NX_CHECK(channels.enabled);
    NX_CHECK(channels.run_scope == "Nexigen/run-42");
    NX_CHECK(channels.function_group == "SnapshotGroup");
    NX_CHECK(channels.group_state_service == "Nexigen/run-42/SM/Status");
    NX_CHECK(channels.group_state_service != "Nexigen/SM/State/SnapshotGroup");
}

void test_supervision_channels_convention() {
    app::SupervisionSettings settings{};
    settings = settings.with_function_group("Simulation");
    // @scenario app/supervision#Convention names are derived
    const app::SupervisionChannels channels =
        resolve_required(settings, "run-42", "SIM_RECV", "sim_receiver", "");
    NX_CHECK(channels.enabled);
    NX_CHECK(channels.run_scope == "Nexigen/run-42");
    NX_CHECK(channels.checkpoint_service == "Nexigen/run-42/PHM/SIM_RECV");
    NX_CHECK(channels.health_service == "Nexigen/run-42/PHM/SIM_RECV/health");
    NX_CHECK(channels.readiness_service == "Nexigen/run-42/EM/State/sim_receiver");
    NX_CHECK(channels.function_group == "Simulation");
    NX_CHECK(channels.group_state_service == "Nexigen/run-42/SM/Status");
    NX_CHECK(channels.trigger_service == "Nexigen/run-42/SM/TriggerIn");
    NX_CHECK(!channels.claim_enabled);

    // @scenario app/supervision#Diagnostics and formatter agree
    const std::string text = channels.to_string();
    NX_CHECK(text.find("Nexigen/run-42") != std::string::npos);
    NX_CHECK(text.find("Nexigen/run-42/PHM/SIM_RECV") != std::string::npos);
    NX_CHECK(app::to_string(channels) == text);
    NX_CHECK(std::format("{}", channels) == text);
}

void test_supervision_channels_override() {
    app::SupervisionSettings settings{};
    settings = settings.with_checkpoint_service("Nexigen/run-42/PHM/Simulation/vector_receiver");
    settings = settings.with_health_service("Nexigen/run-42/PHM/Simulation/vector_receiver/health");
    settings = settings.with_function_group("Motion");
    settings = settings.with_trigger_service("Nexigen/run-42/SM/MotionTrigger");
    settings = settings.with_claim(settings.claim().with_channel("Nexigen/run-42/PHM/Claim"));
    settings = settings.with_claim(settings.claim().with_event("Nexigen/run-42/PHM/ClaimEvent"));
    settings = settings.with_claim(settings.claim().with_interval(std::chrono::milliseconds{500}));

    // @scenario app/supervision#Override wins over the convention
    const app::SupervisionChannels channels =
        resolve_required(settings, "run-42", "SIM_RECV", "sim_receiver", "");
    NX_CHECK(channels.enabled);
    NX_CHECK(channels.checkpoint_service == "Nexigen/run-42/PHM/Simulation/vector_receiver");
    NX_CHECK(channels.health_service == "Nexigen/run-42/PHM/Simulation/vector_receiver/health");
    NX_CHECK(channels.function_group == "Motion");
    NX_CHECK(channels.group_state_service == "Nexigen/run-42/SM/Status");
    NX_CHECK(channels.trigger_service == "Nexigen/run-42/SM/MotionTrigger");
    NX_CHECK(channels.claim_enabled);
    NX_CHECK(channels.claim_interval == std::chrono::milliseconds{500});
}

void test_supervision_channels_empty_override_falls_back() {
    app::SupervisionSettings settings{};
    settings = settings.with_health_service("Nexigen/run-42/PHM/Custom/health");
    settings = settings.with_claim(settings.claim().with_channel("Nexigen/run-42/PHM/Claim"));
    settings = settings.with_claim(settings.claim().with_event("")); // half pair keeps it off.

    // @scenario app/supervision#Empty field uses the convention
    const app::SupervisionChannels channels =
        resolve_required(settings, "run-42", "SIM_RECV", "sim_receiver", "Simulation");
    NX_CHECK(channels.checkpoint_service == "Nexigen/run-42/PHM/SIM_RECV");
    NX_CHECK(channels.health_service == "Nexigen/run-42/PHM/Custom/health");
    NX_CHECK(channels.group_state_service == "Nexigen/run-42/SM/Status");
    NX_CHECK(!channels.claim_enabled);
}

void test_supervision_channels_rejects_out_of_scope() {
    app::SupervisionSettings settings{};
    settings = settings.with_function_group("Simulation");
    // @scenario app/supervision#Out-of-scope override is rejected in suite mode
    for (const char* field :
         {"Nexigen/PHM/SIM_RECV", "Nexigen/run-7/PHM/SIM_RECV", "Nexigen/SM/TriggerIn"}) {
        auto checkpoint = settings;
        checkpoint = checkpoint.with_checkpoint_service(field);
        const auto resolved =
            resolve_channels(checkpoint, "run-42", "SIM_RECV", "sim_receiver", "");
        NX_CHECK(!resolved.has_value());
        auto claim = settings;
        claim = claim.with_claim(claim.claim().with_channel(field));
        claim = claim.with_claim(claim.claim().with_event("Nexigen/run-42/PHM/ClaimEvent"));
        const auto claim_resolved =
            resolve_channels(claim, "run-42", "SIM_RECV", "sim_receiver", "");
        NX_CHECK(!claim_resolved.has_value());
    }
    app::SupervisionSettings invalid_scope{};
    invalid_scope = invalid_scope.with_function_group("Simulation");
    NX_CHECK(
        !resolve_channels(invalid_scope, "bad run", "SIM_RECV", "sim_receiver", "").has_value());
}

void test_supervision_channels_standalone() {
    app::SupervisionSettings settings{};
    settings = settings.with_checkpoint_service("Nexigen/PHM/Override");
    settings = settings.with_trigger_service("Nexigen/SM/CustomTrigger");
    settings = settings.with_claim(settings.claim().with_channel("Nexigen/PHM/Claim"));
    settings = settings.with_claim(settings.claim().with_event("Nexigen/PHM/ClaimEvent"));

    // @scenario app/supervision#Standalone supervision without run id keeps explicit names
    // @scenario app/supervision#Standalone explicit override remains accepted
    const app::SupervisionChannels channels =
        resolve_required(settings, "", "SIM_RECV", "sim_receiver", "Simulation");
    NX_CHECK(channels.enabled);
    NX_CHECK(channels.run_scope.empty());
    NX_CHECK(channels.checkpoint_service == "Nexigen/PHM/Override");
    NX_CHECK(channels.health_service == "Nexigen/PHM/SIM_RECV/health");
    NX_CHECK(channels.readiness_service == "Nexigen/EM/State/sim_receiver");
    NX_CHECK(channels.group_state_service == "Nexigen/SM/Status");
    NX_CHECK(channels.trigger_service == "Nexigen/SM/CustomTrigger");
    NX_CHECK(channels.claim_enabled);
}

void test_supervision_channels_json() {
    app::SupervisionSettings settings{};
    settings = settings.with_function_group("Simulation");
    settings = settings.with_claim(settings.claim().with_channel("Nexigen/run-42/PHM/Claim"));
    settings = settings.with_claim(settings.claim().with_event("Nexigen/run-42/PHM/ClaimEvent"));
    settings = settings.with_claim(settings.claim().with_interval(std::chrono::milliseconds{250}));
    const app::SupervisionChannels channels =
        resolve_required(settings, "run-42", "SIM_RECV", "sim_receiver", "");

    // @scenario app/supervision#Supervision channels round-trip through JSON
    nlohmann::json document;
    app::to_json(document, channels);
    app::SupervisionChannels decoded{};
    app::from_json(document, decoded);
    NX_CHECK(decoded.enabled == channels.enabled);
    NX_CHECK(decoded.run_scope == channels.run_scope);
    NX_CHECK(decoded.checkpoint_service == channels.checkpoint_service);
    NX_CHECK(decoded.health_service == channels.health_service);
    NX_CHECK(decoded.readiness_service == channels.readiness_service);
    NX_CHECK(decoded.function_group == channels.function_group);
    NX_CHECK(decoded.group_state_service == channels.group_state_service);
    NX_CHECK(decoded.trigger_service == channels.trigger_service);
    NX_CHECK(decoded.claim_channel == channels.claim_channel);
    NX_CHECK(decoded.claim_event == channels.claim_event);
    NX_CHECK(decoded.claim_interval == channels.claim_interval);
    NX_CHECK(decoded.claim_enabled == channels.claim_enabled);

    // @scenario app/supervision#Hostile supervision JSON is ignored
    for (const nlohmann::json& hostile : {nlohmann::json::array(), nlohmann::json{{"enabled", "x"}},
                                          nlohmann::json{{"enabled", true}, {"run_scope", 7}},
                                          nlohmann::json{{"enabled", true},
                                                         {"run_scope", "Nexigen/run-42"},
                                                         {"checkpoint_service", "x"},
                                                         {"health_service", "x"},
                                                         {"readiness_service", "x"},
                                                         {"function_group", "x"},
                                                         {"group_state_service", "x"},
                                                         {"trigger_service", "x"},
                                                         {"claim_channel", "x"},
                                                         {"claim_event", "x"},
                                                         {"claim_interval_ms", -1},
                                                         {"claim_enabled", false}}}) {
        app::from_json(hostile, decoded);
        NX_CHECK(decoded.run_scope == channels.run_scope);
        NX_CHECK(decoded.checkpoint_service == channels.checkpoint_service);
        NX_CHECK(decoded.claim_interval == channels.claim_interval);
    }
}

void test_supervision_channels_edge_paths() {
    app::SupervisionSettings settings{};
    settings = settings.with_function_group("Simulation");
    NX_CHECK(!resolve_channels(settings, "..", "APP", "app", "").has_value());
    NX_CHECK(!resolve_channels(settings, "a..b", "APP", "app", "").has_value());
    NX_CHECK(!resolve_channels(settings, std::string(220, 'r'), "APP", "app", "").has_value());

    // Invalid overrides for every resolved service.
    for (const std::string& bad :
         {std::string("relative"), std::string("Nexigen/run-42/"),
          std::string("Nexigen/run-42/a//b"), std::string("Nexigen/run-42/Nexigen/x"),
          std::string("Nexigen/") + std::string(260, 'x')}) {
        auto checkpoint = settings;
        checkpoint = checkpoint.with_checkpoint_service(bad);
        NX_CHECK(!resolve_channels(checkpoint, "run-42", "APP", "app", "").has_value());
        auto health = settings;
        health = health.with_health_service(bad);
        NX_CHECK(!resolve_channels(health, "run-42", "APP", "app", "").has_value());
        auto trigger = settings;
        trigger = trigger.with_trigger_service(bad);
        NX_CHECK(!resolve_channels(trigger, "run-42", "APP", "app", "").has_value());
    }
    NX_CHECK(!resolve_channels(settings, "run-42", "APP", "..", "").has_value());

    // Path with a leading slash in the override segment and an overlong derived name.
    auto leading_slash = settings;
    leading_slash = leading_slash.with_checkpoint_service("Nexigen/run-42//x");
    NX_CHECK(!resolve_channels(leading_slash, "run-42", "APP", "app", "").has_value());
    auto derived_overflow = settings;
    derived_overflow = derived_overflow.with_checkpoint_service("");
    derived_overflow = derived_overflow.with_health_service("");
    derived_overflow = derived_overflow.with_trigger_service("");
    NX_CHECK(
        !resolve_channels(derived_overflow, std::string(128, 'r'), std::string(110, 'A'), "app", "")
             .has_value());

    // Malformed channels JSON (missing or wrong typed claim interval and flags).
    app::SupervisionChannels decoded{};
    decoded.function_group = "keep";
    app::from_json(nlohmann::json{{"enabled", true},
                                  {"claim_enabled", false},
                                  {"run_scope", "x"},
                                  {"checkpoint_service", "x"},
                                  {"health_service", "x"},
                                  {"readiness_service", "x"},
                                  {"function_group", "changed"},
                                  {"group_state_service", "x"},
                                  {"trigger_service", "x"},
                                  {"claim_channel", "x"},
                                  {"claim_event", "x"}},
                   decoded);
    NX_CHECK(decoded.function_group == "keep");
    app::from_json(
        nlohmann::json{{"enabled", true}, {"claim_enabled", false}, {"claim_interval_ms", "bad"}},
        decoded);
    NX_CHECK(decoded.function_group == "keep");
    app::from_json(
        nlohmann::json{{"enabled", "bad"}, {"claim_enabled", false}, {"claim_interval_ms", 1}},
        decoded);
    NX_CHECK(decoded.function_group == "keep");
}

} // namespace

void test_supervision_channels_validated_parity() {
    app::SupervisionSettings raw{};
    raw = raw.with_function_group("Simulation");
    raw = raw.with_checkpoint_service("Nexigen/run-42/PHM/Simulation/vector_receiver");
    raw = raw.with_health_service("Nexigen/run-42/PHM/Simulation/vector_receiver/health");
    raw = raw.with_trigger_service("Nexigen/run-42/SM/MotionTrigger");
    raw = raw.with_claim(raw.claim().with_channel("Nexigen/run-42/PHM/Claim"));
    raw = raw.with_claim(raw.claim().with_event("Nexigen/run-42/PHM/ClaimEvent"));
    raw = raw.with_claim(raw.claim().with_interval(std::chrono::milliseconds{250}));
    raw = raw.with_loaded(true);
    const auto validated = app::make_validated_supervision_settings(raw);
    NX_CHECK(validated.has_value());
    if (!validated.has_value()) {
        return;
    }

    // @scenario app/validated-settings#Validated channel resolution preserves rules
    const auto raw_suite = resolve_channels(raw, "run-42", "SIM_RECV", "sim_receiver", "");
    const auto validated_suite =
        resolve_channels(*validated, "run-42", "SIM_RECV", "sim_receiver", "");
    NX_CHECK(raw_suite.has_value() == validated_suite.has_value());
    if (raw_suite.has_value() && validated_suite.has_value()) {
        NX_CHECK(raw_suite->to_string() == validated_suite->to_string());
        NX_CHECK(raw_suite->checkpoint_service == validated_suite->checkpoint_service);
        NX_CHECK(raw_suite->health_service == validated_suite->health_service);
        NX_CHECK(raw_suite->trigger_service == validated_suite->trigger_service);
        NX_CHECK(raw_suite->claim_channel == validated_suite->claim_channel);
        NX_CHECK(raw_suite->claim_event == validated_suite->claim_event);
        NX_CHECK(raw_suite->claim_interval == validated_suite->claim_interval);
        NX_CHECK(raw_suite->claim_enabled == validated_suite->claim_enabled);
    }

    // Standalone explicit names and environment fallback stay identical.
    app::SupervisionSettings standalone{};
    standalone = standalone.with_checkpoint_service("Nexigen/PHM/Override");
    standalone = standalone.with_trigger_service("Nexigen/SM/CustomTrigger");
    standalone = standalone.with_claim(standalone.claim().with_channel("Nexigen/PHM/Claim"));
    standalone = standalone.with_claim(standalone.claim().with_event("Nexigen/PHM/ClaimEvent"));
    const auto standalone_validated = app::make_validated_supervision_settings(standalone);
    NX_CHECK(standalone_validated.has_value());
    if (standalone_validated.has_value()) {
        const auto raw_result =
            resolve_channels(standalone, "", "SIM_RECV", "sim_receiver", "EnvGroup");
        const auto validated_result =
            resolve_channels(*standalone_validated, "", "SIM_RECV", "sim_receiver", "EnvGroup");
        NX_CHECK(raw_result.has_value() == validated_result.has_value());
        if (raw_result.has_value() && validated_result.has_value()) {
            NX_CHECK(raw_result->to_string() == validated_result->to_string());
        }
    }

    // Invalid run-scope override and invalid run id fail with InvalidArgument.
    app::SupervisionSettings out_of_scope = raw;
    out_of_scope = out_of_scope.with_checkpoint_service("Nexigen/PHM/SIM_RECV");
    const auto out_of_scope_validated = app::make_validated_supervision_settings(out_of_scope);
    NX_CHECK(out_of_scope_validated.has_value());
    if (out_of_scope_validated.has_value()) {
        const auto raw_bad =
            resolve_channels(out_of_scope, "run-42", "SIM_RECV", "sim_receiver", "");
        const auto validated_bad =
            resolve_channels(*out_of_scope_validated, "run-42", "SIM_RECV", "sim_receiver", "");
        NX_CHECK(!raw_bad.has_value());
        NX_CHECK(!validated_bad.has_value());
        if (!validated_bad.has_value()) {
            NX_CHECK(validated_bad.error() == core::ErrorCode::InvalidArgument);
        }
    }
    const auto validated_run_id =
        resolve_channels(*validated, "bad run", "SIM_RECV", "sim_receiver", "");
    NX_CHECK(!validated_run_id.has_value());
    if (!validated_run_id.has_value()) {
        NX_CHECK(validated_run_id.error() == core::ErrorCode::InvalidArgument);
    }

    // @scenario app/validated-settings#Validated resolution preserves historical behavior
    const auto raw_compat =
        resolve_channels(standalone, "", "SIM_RECV", "sim_receiver", "EnvGroup");
    NX_CHECK(raw_compat.has_value());
    if (raw_compat.has_value()) {
        NX_CHECK(raw_compat->enabled);
        NX_CHECK(raw_compat->function_group == "EnvGroup");
        NX_CHECK(raw_compat->checkpoint_service == "Nexigen/PHM/Override");
        NX_CHECK(raw_compat->trigger_service == "Nexigen/SM/CustomTrigger");
        NX_CHECK(raw_compat->claim_enabled);
    }
}

void run_app_supervision_channels_suites() {
    run_suite("supervision_channels_off", test_supervision_channels_disabled);
    run_suite("supervision_channels_snapshot", test_supervision_channels_snapshot_group_enables);
    run_suite("supervision_channels_conv", test_supervision_channels_convention);
    run_suite("supervision_channels_over", test_supervision_channels_override);
    run_suite("supervision_channels_fall", test_supervision_channels_empty_override_falls_back);
    run_suite("supervision_channels_reject", test_supervision_channels_rejects_out_of_scope);
    run_suite("supervision_channels_standalone", test_supervision_channels_standalone);
    run_suite("supervision_channels_json", test_supervision_channels_json);
    run_suite("supervision_channels_edges", test_supervision_channels_edge_paths);
    run_suite("supervision_channels_validated", test_supervision_channels_validated_parity);
}
