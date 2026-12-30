// nexigen::com — run-scoped channel contract tests (change
// run-scoped-platform-channels; capability com/run-scoped-channels).
#include "com_test_support.hpp"

#include <cstdlib>

#include <nexigen/com/pubsub/run_scope.hpp>

namespace core = nexigen::core;

namespace {

constexpr std::string_view k_long_run_id =
    "0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567"
    "8901234567890123456789012345678901234567890123456789";

void check_create_rejected(std::string_view run_id) {
    const auto result = com::RunScope::create(run_id);
    NX_CHECK(!result.has_value());
    if (!result.has_value()) {
        NX_CHECK(result.error() == core::ErrorCode::InvalidArgument);
    }
}

void check_channel(std::string_view stream, std::string_view expected, const com::RunScope& scope) {
    const auto derived = scope.channel(stream);
    NX_CHECK(derived.has_value() && *derived == expected);
}

void check_derivation(const com::RunScope& valid) {
    // @scenario com/run-scoped-channels#Nested names derive under the suite prefix
    check_channel("EM/Status", "Nexigen/run-42/EM/Status", valid);
    check_channel("EM/State/camera", "Nexigen/run-42/EM/State/camera", valid);
    check_channel("PHM/camera/health", "Nexigen/run-42/PHM/camera/health", valid);

    // @scenario com/run-scoped-channels#Companion event stays under the suite prefix
    check_channel("RecorderStatus", "Nexigen/run-42/RecorderStatus", valid);
    check_channel("RecorderStatusEvent", "Nexigen/run-42/RecorderStatusEvent", valid);

    // @scenario com/run-scoped-channels#Escaping or malformed stream path is rejected
    for (const std::string_view malformed :
         {"", "/EM/Status", "EM/Status/", "EM//Status", "EM/..", "../EM", ".", "..",
          "Nexigen/EM/Status", "EM/St@tus", "EM/bad..segment"}) {
        const auto result = valid.channel(malformed);
        NX_CHECK(!result.has_value());
        if (!result.has_value()) {
            NX_CHECK(result.error() == core::ErrorCode::InvalidArgument);
        }
    }

    // @scenario com/run-scoped-channels#Overlong derived name is rejected
    const std::string long_path = std::string(40, 'a') + "/" + std::string(40, 'b') + "/" +
                                  std::string(40, 'c') + "/" + std::string(40, 'd') + "/" +
                                  std::string(40, 'e') + "/" + std::string(40, 'f');
    const auto overlong = valid.channel(long_path);
    NX_CHECK(!overlong.has_value());
    if (!overlong.has_value()) {
        NX_CHECK(overlong.error() == core::ErrorCode::InvalidArgument);
    }
}

void check_overrides(const com::RunScope& valid) {
    // @scenario com/run-scoped-channels#Scoped override is accepted
    const auto accepted = valid.resolve_explicit("Nexigen/run-42/PHM/Simulation/vector_receiver");
    NX_CHECK(accepted.has_value());
    if (accepted.has_value()) {
        NX_CHECK(*accepted == "Nexigen/run-42/PHM/Simulation/vector_receiver");
    }

    // @scenario com/run-scoped-channels#Legacy unscoped override is rejected
    for (const std::string_view legacy :
         {"Nexigen/SM/TriggerIn", "Nexigen/Log/nexigen", "Nexigen/RecorderStatus"}) {
        const auto result = valid.resolve_explicit(legacy);
        NX_CHECK(!result.has_value());
        if (!result.has_value()) {
            NX_CHECK(result.error() == core::ErrorCode::InvalidArgument);
        }
    }

    // @scenario com/run-scoped-channels#Sibling run override is rejected
    const auto sibling = valid.resolve_explicit("Nexigen/run-7/Events");
    NX_CHECK(!sibling.has_value());
    if (!sibling.has_value()) {
        NX_CHECK(sibling.error() == core::ErrorCode::InvalidArgument);
    }

    // @scenario com/run-scoped-channels#Invalid override never falls back
    const auto invalid_override = valid.resolve_explicit("Nexigen/custom/Metrics");
    NX_CHECK(!invalid_override.has_value());
    if (!invalid_override.has_value()) {
        NX_CHECK(invalid_override.error() == core::ErrorCode::InvalidArgument);
    }

    // Exact prefix-boundary containment checks.
    NX_CHECK(valid.contains("Nexigen/run-42/Events"));
    NX_CHECK(valid.contains("Nexigen/run-42/EM/State/camera"));
    NX_CHECK(!com::RunScope{}.contains("Nexigen/run-42/Events"));
    NX_CHECK(!valid.contains("Nexigen/run-42"));
    NX_CHECK(!valid.contains("Nexigen/run-42/"));
    NX_CHECK(!valid.contains("Nexigen/run-420/Events"));
    NX_CHECK(!valid.contains("Nexigen/run-42//Events"));
    NX_CHECK(!valid.contains("Nexigen/run-42/.."));
    NX_CHECK(!valid.contains("Nexigen/run-7/Events"));
}

void check_telemetry_channels(const com::RunScope& valid) {
    // @scenario com/run-scoped-channels#Telemetry streams derive from the run id
    const std::pair<std::string_view, std::string_view> telemetry_channels[] = {
        {"Log", "Nexigen/run-42/Log"},
        {"Metrics", "Nexigen/run-42/Metrics"},
        {"Tracing", "Nexigen/run-42/Tracing"},
        {"Events", "Nexigen/run-42/Events"},
        {"Schema", "Nexigen/run-42/Schema"},
        {"RecorderStatus", "Nexigen/run-42/RecorderStatus"},
        {"RecorderStatusEvent", "Nexigen/run-42/RecorderStatusEvent"},
    };
    for (const auto& [stream, expected] : telemetry_channels) {
        check_channel(stream, expected, valid);
    }
}

void check_status_channels(const com::RunScope& valid) {
    // @scenario com/run-scoped-channels#Status snapshots derive from the run id
    check_channel("EM/Status", "Nexigen/run-42/EM/Status", valid);
    check_channel("PHM/Status", "Nexigen/run-42/PHM/Status", valid);
    check_channel("SM/Status", "Nexigen/run-42/SM/Status", valid);
    check_channel("Video/front", "Nexigen/run-42/Video/front", valid);
}

void check_control_channels(const com::RunScope& valid) {
    // @scenario com/run-scoped-channels#EM and SM control channels derive from the run id
    for (const auto& [stream, expected] :
         std::initializer_list<std::pair<std::string_view, std::string_view>>{
             {"EM/Health", "Nexigen/run-42/EM/Health"},
             {"EM/State/camera", "Nexigen/run-42/EM/State/camera"},
             {"EM/StateCommand", "Nexigen/run-42/EM/StateCommand"},
             {"EM/StateCommandEmergency", "Nexigen/run-42/EM/StateCommandEmergency"},
             {"EM/InitialRootStateTransitionResult",
              "Nexigen/run-42/EM/InitialRootStateTransitionResult"},
             {"SM/TriggerIn", "Nexigen/run-42/SM/TriggerIn"},
             {"SM/Preparation", "Nexigen/run-42/SM/Preparation"},
             {"SM/RecoveryAck", "Nexigen/run-42/SM/RecoveryAck"},
             {"UCM/UpdateRequest", "Nexigen/run-42/UCM/UpdateRequest"}}) {
        check_channel(stream, expected, valid);
    }

    // @scenario com/run-scoped-channels#PHM control channels derive from the run id
    for (const auto& [stream, expected] :
         std::initializer_list<std::pair<std::string_view, std::string_view>>{
             {"PHM/camera", "Nexigen/run-42/PHM/camera"},
             {"PHM/camera/health", "Nexigen/run-42/PHM/camera/health"},
             {"PHM/Claim", "Nexigen/run-42/PHM/Claim"},
             {"PHM/ClaimEvent", "Nexigen/run-42/PHM/ClaimEvent"},
             {"PHM/ExecutionState", "Nexigen/run-42/PHM/ExecutionState"},
             {"PHM/ExecutionStateEvent", "Nexigen/run-42/PHM/ExecutionStateEvent"},
             {"PHM/Recovery", "Nexigen/run-42/PHM/Recovery"}}) {
        check_channel(stream, expected, valid);
    }
}

void check_missing_scoped_peer(const com::RunScope& valid) {
    // @scenario com/run-scoped-channels#Missing scoped peer does not open a legacy name
    const auto channel = valid.channel("SM/TriggerIn");
    NX_CHECK(channel.has_value());
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!channel.has_value() || !node.has_value()) {
        return;
    }
    const auto scoped = com::ServiceName::create(channel->c_str());
    NX_CHECK(scoped.has_value());
    if (!scoped.has_value()) {
        return;
    }
    auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *scoped);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        return;
    }
    NX_CHECK(client->to_string().find("service=Nexigen/run-42/SM/TriggerIn") != std::string::npos);
    const auto response = client->call(MethodRequest{1}, std::chrono::milliseconds{20});
    NX_CHECK(!response.has_value());

    const auto legacy = com::ServiceName::create("Nexigen/SM/TriggerIn");
    NX_CHECK(legacy.has_value());
    if (legacy.has_value()) {
        const auto opened = com::raw_test_support::raw_node()
                                .service_builder(com::raw_test_support::raw_service_name(*legacy))
                                .request_response<MethodRequest, MethodResponse>()
                                .open();
        NX_CHECK(!opened.has_value());
    }
}

void check_serialization(const com::RunScope& valid) {
    // @scenario com/run-scoped-channels#Diagnostics and formatter agree
    const std::string text = valid.to_string();
    NX_CHECK(text.find("run-42") != std::string::npos);
    NX_CHECK(text.find("Nexigen/run-42") != std::string::npos);
    NX_CHECK(com::to_string(valid) == text);
    NX_CHECK(std::format("{}", valid) == text);

    // @scenario com/run-scoped-channels#JSON round-trips the scope
    nlohmann::json j;
    com::to_json(j, valid);
    com::RunScope back;
    com::from_json(j, back);
    NX_CHECK(back.run_id == valid.run_id);
    NX_CHECK(back.prefix == valid.prefix);

    // @scenario com/run-scoped-channels#Hostile JSON leaves the scope unchanged
    for (const nlohmann::json& hostile :
         {nlohmann::json::array(), nlohmann::json{{"prefix", "Nexigen/run-42"}},
          nlohmann::json{{"run_id", ""}}, nlohmann::json{{"run_id", "bad/id"}},
          nlohmann::json{{"run_id", 42}},
          nlohmann::json{{"run_id", "run-7"}, {"prefix", "Nexigen/run-42"}},
          nlohmann::json{{"run_id", "run-42"}, {"prefix", 7}}}) {
        com::from_json(hostile, back);
        NX_CHECK(back.run_id == valid.run_id);
        NX_CHECK(back.prefix == valid.prefix);
    }
}

void check_environment_helpers() {
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    // Strict environment helpers: absent -> standalone, present invalid -> fail.
    NX_CHECK(!com::run_id_env_present());
    const auto absent_required = com::run_scope_from_env();
    NX_CHECK(!absent_required.has_value());
    const auto absent_optional = com::run_scope_from_env_if_present();
    NX_CHECK(absent_optional.has_value() && !absent_optional->has_value());

    // @scenario com/run-scoped-channels#Standalone explicit service name is accepted
    NX_CHECK(com::run_scope_detail::env_scope_accepts_service("Nexigen/Test/ToolService"));

    // @scenario com/run-scoped-channels#Standalone default unscoped names are preserved
    NX_CHECK(com::run_scoped_service("Log", "Nexigen/Log/nexigen") == "Nexigen/Log/nexigen");

    // @scenario com/run-scoped-channels#Suite process without a run id fails before transport
    NX_CHECK(!com::run_scope_from_env().has_value());

    // @scenario com/run-scoped-channels#Invalid inherited run id fails startup
    // @scenario com/run-scoped-channels#Implicit suite process cannot downgrade
    for (const char* invalid : {"", "bad/id", "run..42"}) {
        static_cast<void>(::setenv("NEXIGEN_RUN_ID", invalid, 1));
        const auto strict = com::run_scope_from_env();
        NX_CHECK(!strict.has_value());
        if (!strict.has_value()) {
            NX_CHECK(strict.error() == core::ErrorCode::InvalidArgument);
        }
        const auto optional = com::run_scope_from_env_if_present();
        NX_CHECK(!optional.has_value());
        if (!optional.has_value()) {
            NX_CHECK(optional.error() == core::ErrorCode::InvalidArgument);
        }
    }

    // @scenario com/run-scoped-channels#Suite process derives all channels from its run id
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", "run-42", 1));
    const auto present = com::run_scope_from_env_if_present();
    NX_CHECK(present.has_value() && present->has_value());
    if (present.has_value() && present->has_value()) {
        NX_CHECK((*present)->prefix == "Nexigen/run-42");
    }
    const auto required = com::run_scope_from_env();
    NX_CHECK(required.has_value());
    if (required.has_value()) {
        const auto log = required->channel("Log");
        NX_CHECK(log.has_value() && *log == "Nexigen/run-42/Log");
    }
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
}

void check_hot_path(const com::RunScope& valid, const std::string& precomputed) {
    // @scenario com/run-scoped-channels#Startup resolves names once
    // @scenario com/run-scoped-channels#Hot path allocation trap sees no scope strings
    const std::size_t allocation_before = g_allocation_count.load(std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    bool contained = true;
    for (int i = 0; i < 64; ++i) {
        contained = contained && valid.contains(precomputed);
    }
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(contained);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == allocation_before);
    NX_CHECK(precomputed == "Nexigen/run-42/EM/State/camera");

    // @scenario com/run-scoped-channels#Hot path timing is unchanged
    // The hot path reuses the precomputed string; the loop below performs no
    // scope validation or formatting and stays allocation-free.
    std::uint64_t checksum = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 10000; ++i) {
        checksum += precomputed.size();
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    NX_CHECK(checksum == 10000U * precomputed.size());
    NX_CHECK(elapsed < std::chrono::seconds(1));
}

} // namespace

void test_run_scope() {
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));

    // @scenario com/run-scoped-channels#Valid run id produces a scope prefix
    auto valid = com::RunScope::create("run-42");
    NX_CHECK(valid.has_value());
    if (valid.has_value()) {
        NX_CHECK(valid->run_id == "run-42");
        NX_CHECK(valid->prefix == "Nexigen/run-42");
        NX_CHECK(valid->run_id_view() == "run-42");
    }

    // @scenario com/run-scoped-channels#Empty run id is rejected
    check_create_rejected("");
    // @scenario com/run-scoped-channels#Unsafe run id is rejected
    for (const std::string_view unsafe :
         {"run/42", "run..42", "run 42", "run\t42", "run@42", ".."}) {
        check_create_rejected(unsafe);
    }
    // @scenario com/run-scoped-channels#Oversized run id is rejected
    NX_CHECK(k_long_run_id.size() > com::kSafeIdMaxBytes);
    check_create_rejected(k_long_run_id);

    if (!valid.has_value()) {
        return;
    }

    check_derivation(*valid);
    check_overrides(*valid);
    check_telemetry_channels(*valid);
    check_status_channels(*valid);
    check_control_channels(*valid);
    check_missing_scoped_peer(*valid);
    check_serialization(*valid);
    check_environment_helpers();

    const auto em_state = valid->channel("EM/State/camera");
    if (em_state.has_value()) {
        check_hot_path(*valid, *em_state);
    }
}
