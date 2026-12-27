#include "app_runtime_test_support.hpp"

void test_supervision_gate_and_reporting() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};

    // Unsupervised: no handles, every reporting method reports InvalidState.
    function_group.clear();
    {
        auto argv = args({"--app-id", "UNSUPV"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-unsup",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (!created.has_value() || !*created) {
            return;
        }
        auto app = std::move(*created);
        // @scenario app/runtime#No supervision without the signal
        NX_CHECK(!app->supervised());
        NX_CHECK(app->report_checkpoint(1).error() == com::Error::InvalidState);
        NX_CHECK(app->report_health(phm::HealthState::Ok).error() == com::Error::InvalidState);
        NX_CHECK(app->report_ready().error() == com::Error::InvalidState);
        NX_CHECK(app->group_state().error() == com::Error::InvalidState);
        NX_CHECK(app->trigger("Running", "tester").error() == com::Error::InvalidState);
        NX_CHECK(app->shutdown().has_value());
    }

    // Supervised: the local field stands in for a running SM publication.
    function_group.set("Simulation");
    auto field = make_group_state_field("Simulation");
    NX_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }
    auto argv = args({"--app-id", "SUPV", "--app-name", "supervised_app"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-sup",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    // @scenario app/runtime#Supervision is enabled from the environment
    NX_CHECK(app->supervised());
    NX_CHECK(app->report_checkpoint(2).has_value());
    NX_CHECK(app->report_health(phm::HealthState::Warning).has_value());
    NX_CHECK(app->report_ready().has_value());

    auto state = app->group_state();
    NX_CHECK(state.has_value());
    if (state.has_value()) {
        NX_CHECK(std::string_view(state->state) == "Off");
    }
    set_group_state(*field, "Simulation", "Running");
    state = app->group_state();
    NX_CHECK(state.has_value());
    if (state.has_value()) {
        NX_CHECK(std::string_view(state->state) == "Running");
    }
    // @scenario sm/status-snapshot#Application observes its group state from the snapshot
    // @scenario sm/status-snapshot#Late application reads the current state

    // The trigger client forwards to the request-response transport; with no
    // SM server the call reports its bounded timeout instead of blocking.
    const auto response = app->trigger("Running", "tester", std::chrono::milliseconds{10});
    NX_CHECK(!response.has_value());
    if (!response.has_value()) {
        NX_CHECK(response.error() == com::Error::Timeout);
    }
    // A name that cannot fit the fixed request buffer is rejected locally.
    NX_CHECK(app->trigger(std::string(40, 'x'), "tester").error() == com::Error::InvalidArgument);
    NX_CHECK(app->shutdown().has_value());
}

/// Supervision channel construction fails fast on unusable service names.
void test_supervision_snapshot_function_group() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.clear();
    const std::string dir =
        "/tmp/opencode/app-runtime-snapshot-supervision-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    write_text(dir + "/supervision.json", R"({"function_group":"SnapshotGroup"})");

    // A snapshot Function Group enables supervision even without the env var.
    {
        auto field = make_group_state_field("SnapshotGroup");
        NX_CHECK(field.has_value());
        auto argv =
            args({"--settings", dir.c_str(), "--app-id", "SNAPONE", "--app-name", "snap_one"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                       "runtime-snapone", app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            auto app = std::move(*created);
            NX_CHECK(app->supervised());
            if (field.has_value()) {
                const auto state = app->group_state();
                NX_CHECK(state.has_value());
                if (state.has_value()) {
                    NX_CHECK(std::string_view(state->state) == "Off");
                }
            }
            NX_CHECK(app->shutdown().has_value());
        }
    }

    // The snapshot group wins over a conflicting environment fallback.
    function_group.set("EnvGroup");
    {
        auto field = make_group_state_field("SnapshotGroup");
        NX_CHECK(field.has_value());
        auto argv =
            args({"--settings", dir.c_str(), "--app-id", "SNAPTWO", "--app-name", "snap_two"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                       "runtime-snaptwo", app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            auto app = std::move(*created);
            NX_CHECK(app->supervised());
            if (field.has_value()) {
                set_group_state(*field, "SnapshotGroup", "Running");
                const auto state = app->group_state();
                NX_CHECK(state.has_value());
                if (state.has_value()) {
                    NX_CHECK(std::string_view(state->state) == "Running");
                }
            }
            NX_CHECK(app->shutdown().has_value());
        }
    }
    function_group.clear();

    // Both the snapshot and environment empty leave supervision disabled.
    write_text(dir + "/supervision.json", "{}");
    {
        auto argv = args({"--settings", dir.c_str(), "--app-id", "SNAPNONE"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                       "runtime-snapnone", app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            NX_CHECK(!(*created)->supervised());
            NX_CHECK((*created)->shutdown().has_value());
        }
    }

    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_supervision_channel_failures() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("Simulation");

    // An over-long function group makes the group-state service name invalid.
    {
        const std::string long_group(300, 'G');
        EnvGuard long_env{"NEXIGEN_FUNCTION_GROUP"};
        long_env.set(long_group.c_str());
        auto argv = args({"--app-id", "BADGRP", "--app-name", "bad_group_app"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-badgrp",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }

    // An over-long application name is rejected before any transport opens.
    {
        const std::string long_name(200, 'A');
        auto argv = args({"--app-id", "LONGNAME", "--app-name", long_name.c_str()});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-long",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }

    // Over-long claim channel/event overrides are rejected while enabling
    // supervision.
    const auto claim_case = [&](bool channel_case) {
        const std::string dir = "/tmp/opencode/app-runtime-claim-" + std::to_string(::getpid()) +
                                (channel_case ? "-channel" : "-event");
        write_settings_directory(dir, "{}");
        const std::string long_value(300, 'C');
        nlohmann::json supervision{{"claim",
                                    {{"channel", channel_case ? long_value : "Nexigen/Claim"},
                                     {"event", channel_case ? "Nexigen/ClaimEvent" : long_value}}}};
        write_text(dir + "/supervision.json", supervision.dump());
        auto argv = args({"--settings", dir.c_str(), "--app-id", "CLAIM"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-claim",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
        std::error_code error;
        std::filesystem::remove_all(dir, error);
    };
    claim_case(true);
    claim_case(false);
}

/// Supervision setup failures across health names, reporter, trigger and PHM.
void test_supervision_setup_failures() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("Simulation");

    // An over-long health service name fails after the checkpoint name opened.
    {
        const std::string dir = "/tmp/opencode/app-runtime-health-" + std::to_string(::getpid());
        write_settings_directory(dir, "{}");
        write_text(dir + "/supervision.json",
                   R"({"health_service":")" + std::string(300, 'H') + R"("})");
        auto argv = args({"--settings", dir.c_str(), "--app-id", "BADHEALTH"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-health",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
        if (!created.has_value()) {
            NX_CHECK(created.error().has_transport_error());
            if (created.error().has_transport_error()) {
                NX_CHECK(*created.error().transport == com::Error::InvalidArgument);
            }
        }
        std::error_code error;
        std::filesystem::remove_all(dir, error);
    }

    // A long application name fails only at the readiness reporter once the
    // external time base is valid.
    {
        const std::string dir = "/tmp/opencode/app-runtime-reporter-" + std::to_string(::getpid());
        write_settings_directory(dir, "{}");
        write_text(dir + "/chrono.json", std::string(R"({"segment_name":")") +
                                             std::string(DefaultTimeBaseFixture::name()) + R"("})");
        const std::string long_name(300, 'R');
        auto argv = args(
            {"--settings", dir.c_str(), "--app-id", "LONGREP", "--app-name", long_name.c_str()});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                       "runtime-reporter", app::TimeBaseMode::External);
        NX_CHECK(!created.has_value());
        if (!created.has_value()) {
            NX_CHECK(created.error().has_transport_error());
            if (created.error().has_transport_error()) {
                NX_CHECK(*created.error().transport == com::Error::InvalidArgument);
            }
        }
        std::error_code error;
        std::filesystem::remove_all(dir, error);
    }

    // An over-long trigger service name fails after the group-state reader.
    {
        auto field = make_group_state_field("Simulation");
        NX_CHECK(field.has_value());
        if (field.has_value()) {
            const std::string dir =
                "/tmp/opencode/app-runtime-trigger-bad-" + std::to_string(::getpid());
            write_settings_directory(dir, "{}");
            write_text(dir + "/supervision.json",
                       R"({"trigger_service":")" + std::string(300, 'T') + R"("})");
            auto argv = args({"--settings", dir.c_str(), "--app-id", "BADTRIG"});
            auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                           "runtime-badtrig", app::TimeBaseMode::Embedded);
            NX_CHECK(!created.has_value());
            if (!created.has_value()) {
                NX_CHECK(created.error().has_transport_error());
                if (created.error().has_transport_error()) {
                    NX_CHECK(*created.error().transport == com::Error::InvalidArgument);
                }
            }
            std::error_code error;
            std::filesystem::remove_all(dir, error);
        }
    }

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    {
        const auto hook = [](core::fault_injection::FaultPoint point) noexcept {
            return point == core::fault_injection::FaultPoint::Phm_checkpoint_channel;
        };
        core::fault_injection::set_fault_hook(hook);
        auto argv = args({"--app-id", "FAULTENT"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                       "runtime-faultent", app::TimeBaseMode::Embedded);
        core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(!created.has_value());
        if (!created.has_value()) {
            NX_CHECK(created.error().has_transport_error());
            if (created.error().has_transport_error()) {
                NX_CHECK(*created.error().transport == com::Error::CreationFailed);
            }
        }
    }
#endif
}

/// Successful ClaimConfig wiring passes both resolved claim names to PHM.
void test_supervision_claim_configuration() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("Simulation");
    auto field = make_group_state_field("Simulation");
    NX_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }
    const std::string dir = "/tmp/opencode/app-runtime-claim-ok-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    write_text(dir + "/supervision.json", R"({"claim":{"channel":"Nexigen/Test/AppClaim",)"
                                          R"("event":"Nexigen/Test/AppClaimEvent"}})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "CLAIMOK"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-claimok",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (created.has_value() && *created) {
        NX_CHECK((*created)->supervised());
        NX_CHECK((*created)->shutdown().has_value());
    }
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_supervision_rollback_on_checkpoint_failure() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("Simulation");
    auto field = make_group_state_field("Simulation");
    NX_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }

    const std::string dir =
        "/tmp/opencode/app-runtime-supervision-bad-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    // A service name longer than the transport limit makes checkpoint-channel
    // creation fail; every other handle would have opened.
    write_text(dir + "/supervision.json",
               R"({"checkpoint_service":")" + std::string(300, 'a') + R"("})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "ROLLBK"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-rollbk",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(!created.has_value());
    if (!created.has_value()) {
        NX_CHECK(created.error() == core::ErrorCode::InvalidArgument ||
                 created.error() == core::ErrorCode::SystemError);
        NX_CHECK(created.error().has_transport_error());
        if (created.error().has_transport_error()) {
            NX_CHECK(*created.error().transport == com::Error::InvalidArgument);
        }
        NX_CHECK(created.error().to_string().find("transport=") != std::string::npos);
    }

    // Rollback released signal ownership and the node: a fresh unsupervised
    // create succeeds instead of returning Conflict.
    function_group.clear();
    auto retry_argv = args({"--app-id", "ROLLBK"});
    auto retry = TestApp::create(static_cast<int>(retry_argv.size()), retry_argv.data(),
                                 "runtime-rollbk-retry", app::TimeBaseMode::Embedded);
    NX_CHECK(retry.has_value());
    if (retry.has_value() && *retry) {
        NX_CHECK((*retry)->shutdown().has_value());
    }
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_supervision_trigger_response() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("Simulation");
    auto field = make_group_state_field("Simulation");
    NX_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }

    const std::string dir = "/tmp/opencode/app-runtime-trigger-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    const std::string trigger_service = unique_service("trigger");
    write_text(dir + "/supervision.json",
               std::string(R"({"trigger_service":")") + trigger_service + R"("})");

    auto server_node = com::Node::create();
    auto trigger_name = com::ServiceName::create(trigger_service.c_str());
    NX_CHECK(server_node.has_value());
    NX_CHECK(trigger_name.has_value());
    if (!server_node || !trigger_name) {
        std::error_code cleanup_error;
        std::filesystem::remove_all(dir, cleanup_error);
        return;
    }
    auto server =
        com::Server<nexigen::contracts::TriggerRequest,
                    nexigen::contracts::TriggerResponse>::create(*server_node, *trigger_name);
    NX_CHECK(server.has_value());
    if (!server.has_value()) {
        std::error_code cleanup_error;
        std::filesystem::remove_all(dir, cleanup_error);
        return;
    }

    std::atomic<bool> served{false};
    nexigen::contracts::TriggerRequest seen{};
    std::jthread responder{[&](std::stop_token token) {
        while (!token.stop_requested() && !served.load(std::memory_order_acquire)) {
            auto received = server->receive();
            if (received && received->has_value()) {
                seen = (*received)->payload();
                static_cast<void>((*received)->send_copy(nexigen::contracts::TriggerResponse{
                    nexigen::contracts::TransitionResult::Success}));
                served.store(true, std::memory_order_release);
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }};

    auto argv = args({"--settings", dir.c_str(), "--app-id", "TRIGSRV"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-trigger",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        responder.join();
        std::error_code cleanup_error;
        std::filesystem::remove_all(dir, cleanup_error);
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->supervised());

    const auto response = app->trigger("Running", "tester", std::chrono::milliseconds{1000});
    NX_CHECK(response.has_value());
    if (response.has_value()) {
        NX_CHECK(response->result == nexigen::contracts::TransitionResult::Success);
    }
    NX_CHECK(served.load(std::memory_order_acquire));
    NX_CHECK(std::string_view(seen.function_group) == "Simulation");
    NX_CHECK(std::string_view(seen.target_state) == "Running");
    NX_CHECK(std::string_view(seen.requester_id) == "tester");
    NX_CHECK(app->shutdown().has_value());
    responder.join();
    std::error_code cleanup_error;
    std::filesystem::remove_all(dir, cleanup_error);
}

void test_supervision_tick_allocation() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("Simulation");
    auto field = make_group_state_field("Simulation");
    NX_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }
    auto argv = args({"--app-id", "SUPALLOC"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-supalloc",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->supervised());

    // Warm the claim/group paths once so the measured loop covers steady state.
    static_cast<void>(app->report_checkpoint(1));
    static_cast<void>(app->report_health(phm::HealthState::Ok));
    static_cast<void>(app->group_state());

    int ticks = 0;
    [[maybe_unused]] const std::size_t before = ::mallinfo2().uordblks;
    const auto reason = app->run([&] {
        ++ticks;
        static_cast<void>(app->report_checkpoint(static_cast<std::uint32_t>(ticks)));
        static_cast<void>(app->group_state());
        return ticks < 1000;
    });
    [[maybe_unused]] const std::size_t after = ::mallinfo2().uordblks;
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Requested);
    }
#ifndef NX_SANITIZER_BUILD
    NX_CHECK(after == before);
#endif
    NX_CHECK(app->shutdown().has_value());
}
