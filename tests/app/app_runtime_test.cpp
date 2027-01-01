#include "app_runtime_test_support.hpp"

void test_time_base_mode_serialization() {
    NX_CHECK(app::to_string(app::TimeBaseMode::External) == "external");
    NX_CHECK(app::to_string(app::TimeBaseMode::Embedded) == "embedded");
    app::TimeBaseMode mode = app::TimeBaseMode::External;
    NX_CHECK(app::from_string("embedded", mode));
    NX_CHECK(mode == app::TimeBaseMode::Embedded);
    // @scenario app/runtime#Mode formats directly
    NX_CHECK(std::format("{}", app::TimeBaseMode::Embedded) == "embedded");
    NX_CHECK(std::format("{}", mode) == "embedded");
    nlohmann::json json;
    app::to_json(json, app::TimeBaseMode::External);
    NX_CHECK(json == "external");
    app::from_json(nlohmann::json("embedded"), mode);
    NX_CHECK(mode == app::TimeBaseMode::Embedded);

    // @scenario app/runtime#Mode names round-trip
    struct ModeCase {
        app::TimeBaseMode value;
        std::string_view text;
    };
    constexpr ModeCase kModes[] = {
        {app::TimeBaseMode::External, "external"},
        {app::TimeBaseMode::Embedded, "embedded"},
    };
    for (const ModeCase& entry : kModes) {
        NX_CHECK(app::to_string(entry.value) == entry.text);
        app::TimeBaseMode parsed = app::TimeBaseMode::External;
        NX_CHECK(app::from_string(entry.text, parsed));
        NX_CHECK(parsed == entry.value);
        nlohmann::json encoded;
        app::to_json(encoded, entry.value);
        NX_CHECK(encoded.get<std::string>() == entry.text);
        app::from_json(encoded, parsed);
        NX_CHECK(parsed == entry.value);
    }
}

void test_app_requires_identity() {
    auto argv = args({});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                   app::TimeBaseMode::Embedded);
    // @scenario app/runtime#Missing identifier fails create
    NX_CHECK(!created.has_value());
    if (!created.has_value()) {
        NX_CHECK(created.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(created.error().message.find("--app-id") != std::string::npos);
    }
}

void test_app_identity_option_forms() {
    // Adjacent short forms of the identity parser (no settings directory).
    {
        auto argv = args({"-aiFORM1", "-anform-one", "-lgldebug"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            NX_CHECK((*created)->shutdown().has_value());
        }
    }
    // '=' long forms.
    {
        auto argv = args({"--app-id=FORM2", "--app-name=form-two", "--log-level=warning"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            NX_CHECK((*created)->shutdown().has_value());
        }
    }
    // Missing value, unknown option and an unknown log level are rejected by
    // the identity parser before any transport is created.
    {
        auto argv = args({"--app-id"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }
    {
        auto argv = args({"--app-id", "FORM3", "--bogus"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }
    {
        auto argv = args({"--app-id", "FORM4", "--log-level", "bogus"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }
    {
        auto argv = args({"--app-id", "FORM5", "--", "positional"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }
    {
        auto argv = args({"--app-id=bad!"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }
    {
        auto argv = args({"-lglbogus", "--app-id", "FORM6"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
    }
    // Separated short aliases exercise apply_identity_value.
    {
        auto argv = args({"-ai", "SEP1", "-an", "sep-one", "-lgl", "info"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            NX_CHECK((*created)->shutdown().has_value());
        }
    }
    // A trailing bare `--` is accepted by the identity parser.
    {
        auto argv = args({"--app-id=FORM7", "--"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            NX_CHECK((*created)->shutdown().has_value());
        }
    }
}

void test_app_create_error_and_embedded_guard() {
    const app::ApplicationCreateError plain{core::ErrorCode::InvalidArgument, "bad option"};
    NX_CHECK(plain.to_string().find("message=bad option") != std::string::npos);
    NX_CHECK(plain.user_message() == "bad option");
    const app::ApplicationCreateError transport{core::ErrorCode::SystemError, com::Error::Timeout};
    NX_CHECK(transport.to_string().find("transport=Timeout") != std::string::npos);
    NX_CHECK(transport.user_message() == transport.to_string());

    // A pre-existing embedded segment makes the embedded time base fail fast
    // before the signal/transport setup.
    const std::string suffix = "runtime-embedded-conflict";
    const std::string segment =
        "/nexigen-example-timebase-" + std::to_string(static_cast<long>(::getpid())) + "-" + suffix;
    auto conflicting = chrono::time_base_access::TimeBaseSegment::create(segment, 0x4558U);
    NX_CHECK(conflicting.has_value());
    auto argv = args({"--app-id", "EMBCONF"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), suffix.c_str(),
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(!created.has_value());
    if (!created.has_value()) {
        NX_CHECK(created.error() == core::ErrorCode::SystemError);
        NX_CHECK(created.error().message.find("embedded time base") != std::string::npos);
    }
}

void test_app_parse_error_with_settings() {
    const std::string dir = "/tmp/opencode/app-runtime-parse-error-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "PARSE", "--bogus"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-parse",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(!created.has_value());
    if (!created.has_value()) {
        NX_CHECK(created.error() == core::ErrorCode::InvalidArgument);
    }
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_lifecycle_and_sigpipe() {
    struct sigaction before{};
    NX_CHECK(::sigaction(SIGPIPE, nullptr, &before) == 0);
    auto argv = args({"--app-id", "RUNTIME"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime",
                                   app::TimeBaseMode::Embedded);
    // @scenario app/runtime#Create without a settings directory
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    // @scenario app/runtime#Embedded mode runs standalone
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }

    struct sigaction during{};
    NX_CHECK(::sigaction(SIGPIPE, nullptr, &during) == 0);
    // @scenario app/runtime#SIGPIPE cannot kill the process
    NX_CHECK(during.sa_handler == SIG_IGN);
    int pipe_fds[2]{-1, -1};
    NX_CHECK(::pipe(pipe_fds) == 0);
    if (pipe_fds[0] >= 0) {
        static_cast<void>(::close(pipe_fds[0]));
        const char byte = 'x';
        errno = 0;
        NX_CHECK(::write(pipe_fds[1], &byte, 1U) == -1);
        NX_CHECK(errno == EPIPE);
        static_cast<void>(::close(pipe_fds[1]));
    }
    const std::string rendered = app->to_string();
    // @scenario app/runtime#App renders its state
    NX_CHECK(!rendered.empty());
    NX_CHECK(rendered.find("name=runtime") != std::string::npos);
    NX_CHECK(rendered.find("mode=embedded") != std::string::npos);
    NX_CHECK(rendered.find("initialized=true") != std::string::npos);
    NX_CHECK(rendered.find("diagnostics=0") != std::string::npos);
    NX_CHECK(std::format("{}", *app) == rendered);
    NX_CHECK(app->counter("signals_processed") != nullptr);
    NX_CHECK(app->gauge("last_value") != nullptr);
    const double bounds[] = {1.0, 2.0, 3.0};
    NX_CHECK(app->histogram("latency", std::span<const double>{bounds}) != nullptr);
    NX_CHECK(app->logger().has_value());
    NX_CHECK(app->tracer_for("runtime").has_value());

    std::jthread stopper{[] {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};
    const auto reason = app->run();
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sigterm);
    }
    // @scenario app/runtime#Shutdown drains telemetry
    NX_CHECK(app->shutdown().has_value());
    stopper.join();

    struct sigaction after{};
    NX_CHECK(::sigaction(SIGPIPE, nullptr, &after) == 0);
    NX_CHECK(after.sa_handler == before.sa_handler);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_help_and_short_identity() {
    std::string usage;
    decltype(TestApp::create(0, nullptr, "", app::TimeBaseMode::Embedded)) help =
        std::unexpected(app::ApplicationCreateError{core::ErrorCode::InvalidArgument, "unset"});
    usage = capture_stdout([&] {
        auto help_argv = args({"--help"});
        help = TestApp::create(static_cast<int>(help_argv.size()), help_argv.data(), "runtime",
                               app::TimeBaseMode::Embedded);
    });
    // @scenario app/runtime#Help is not an error
    NX_CHECK(help.has_value());
    if (help.has_value()) {
        NX_CHECK(*help == nullptr);
    }
    NX_CHECK(usage.find("Usage:") != std::string::npos);
    NX_CHECK(usage.find("--app-id") != std::string::npos);

    // --help through the settings-directory branch prints usage and returns a
    // null application without loading the directory.
    const std::string dir = "/tmp/opencode/app-help-settings-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    auto dir_help_argv = args({"--settings", dir.c_str(), "--help"});
    auto dir_help = TestApp::create(static_cast<int>(dir_help_argv.size()), dir_help_argv.data(),
                                    "runtime", app::TimeBaseMode::Embedded);
    NX_CHECK(dir_help.has_value());
    if (dir_help.has_value()) {
        NX_CHECK(*dir_help == nullptr);
    }

    auto id_argv = args({"-aiADJACENT"});
    auto created = TestApp::create(static_cast<int>(id_argv.size()), id_argv.data(), "runtime",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    NX_CHECK(*created != nullptr);
    if (*created) {
        NX_CHECK((*created)->shutdown().has_value());
    }
}

void test_app_second_instance_rejected() {
    auto first_argv = args({"--app-id", "FIRST"});
    auto second_argv = args({"--app-id", "SECOND"});
    auto first = TestApp::create(static_cast<int>(first_argv.size()), first_argv.data(), "first",
                                 app::TimeBaseMode::Embedded);
    NX_CHECK(first.has_value());
    if (!first.has_value() || !*first) {
        return;
    }
    auto second = TestApp::create(static_cast<int>(second_argv.size()), second_argv.data(),
                                  "second", app::TimeBaseMode::Embedded);
    // @scenario app/runtime#Second App is rejected
    NX_CHECK(!second.has_value());
    if (!second.has_value()) {
        NX_CHECK(second.error() == core::ErrorCode::Conflict);
    }
    NX_CHECK((*first)->shutdown().has_value());
}

void test_app_settings_directory_path() {
    EnvGuard level_env{"NEXIGEN_LOG_LEVEL"};
    level_env.clear();
    const std::string dir = "/tmp/opencode/app-runtime-settings-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    {
        auto argv = args({"--settings", dir.c_str(), "--app-id", "FILED"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-file",
                                       app::TimeBaseMode::Embedded);
        // @scenario app/runtime#Create with a settings directory
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            auto logger = (*created)->logger();
            NX_CHECK(logger.has_value());
            if (logger.has_value()) {
                // @scenario app/settings#Snapshot files form the base layer
                NX_CHECK((*logger)->level() == core::LogLevel::Debug);
            }
            NX_CHECK((*created)->shutdown().has_value());
        }
    }
    // An explicit child environment override wins over the snapshot value.
    level_env.set("warning");
    {
        auto argv = args({"--settings", dir.c_str(), "--app-id", "FILED"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-file",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            auto logger = (*created)->logger();
            NX_CHECK(logger.has_value());
            if (logger.has_value()) {
                // @scenario app/settings#Narrow environment overrides the snapshot
                NX_CHECK((*logger)->level() == core::LogLevel::Warning);
            }
            NX_CHECK((*created)->shutdown().has_value());
        }
    }
    level_env.clear();
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_no_settings_environment() {
    EnvGuard level_env{"NEXIGEN_LOG_LEVEL"};
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    level_env.clear();
    interval_env.clear();

    auto argv = args({"--app-id", "ENVNO"});
    const int argc = static_cast<int>(argv.size());
    {
        auto loaded =
            app::detail::load_or_default_settings(argc, argv.data(), "runtime-env-defaults");
        NX_CHECK(loaded.has_value());
        if (loaded.has_value()) {
            // Without environment overrides the standalone metrics cadence stays 1s.
            const auto& s = loaded->settings;
            NX_CHECK(s.metrics().options().collect_interval() == std::chrono::seconds{1});
            NX_CHECK(s.logging().options().initial_log_level() == core::LogLevel::Info);
            NX_CHECK(s.app_id().text() == "ENVNO");
        }
    }
    level_env.set("warning");
    interval_env.set("42");
    {
        auto loaded = app::detail::load_or_default_settings(argc, argv.data(), "runtime-env");
        NX_CHECK(loaded.has_value());
        if (loaded.has_value()) {
            const auto& s = loaded->settings;
            // @scenario app/settings#No settings directory applies defaults and environment
            NX_CHECK(s.logging().options().initial_log_level() == core::LogLevel::Warning);
            NX_CHECK(s.metrics().options().collect_interval() == std::chrono::nanoseconds{42});
            NX_CHECK(s.logging().diagnostics().empty());
            NX_CHECK(s.metrics().diagnostics().empty());
        }
    }
    interval_env.clear();
    level_env.set("chatty");
    {
        auto loaded = app::detail::load_or_default_settings(argc, argv.data(), "runtime-env-bad");
        NX_CHECK(!loaded.has_value());
        if (!loaded.has_value()) {
            NX_CHECK(loaded.error() == core::ErrorCode::InvalidArgument);
            NX_CHECK(loaded.error().message.find("settings diagnostic") != std::string::npos);
            NX_CHECK(loaded.error().message.find("settings failed") != std::string::npos);
        }
    }
    {
        // Application::create returns the same diagnostic failure for an
        // invalid environment override without --settings.
        auto created =
            TestApp::create(argc, argv.data(), "runtime-env-bad", app::TimeBaseMode::Embedded);
        NX_CHECK(!created.has_value());
        if (!created.has_value()) {
            NX_CHECK(created.error() == core::ErrorCode::InvalidArgument);
            NX_CHECK(created.error().message.find("settings diagnostic") != std::string::npos);
            NX_CHECK(created.error().message.find("settings failed") != std::string::npos);
        }
    }
    level_env.clear();

    // A valid documented environment level reaches the initialized logger.
    level_env.set("warning");
    {
        auto created =
            TestApp::create(argc, argv.data(), "runtime-env", app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (created.has_value() && *created) {
            auto logger = (*created)->logger();
            NX_CHECK(logger.has_value());
            if (logger.has_value()) {
                NX_CHECK((*logger)->level() == core::LogLevel::Warning);
            }
            NX_CHECK((*created)->shutdown().has_value());
        }
    }
    level_env.clear();
}

void test_app_settings_failure_returns_diagnostics() {
    const std::string dir = "/tmp/opencode/app-runtime-bad-settings-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    write_text(dir + "/logging.json", R"({"initial_log_level":"chatty"})");

    int pipe_fds[2]{};
    NX_CHECK(::pipe(pipe_fds) == 0);
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_err >= 0);
    if (saved_err < 0) {
        ::close(pipe_fds[0]);
        ::close(pipe_fds[1]);
        std::error_code error;
        std::filesystem::remove_all(dir, error);
        return;
    }
    NX_CHECK(::dup2(pipe_fds[1], STDERR_FILENO) == STDERR_FILENO);
    ::close(pipe_fds[1]);

    auto argv = args({"--settings", dir.c_str(), "--app-id", "BADCFG"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-bad",
                                   app::TimeBaseMode::Embedded);
    // @scenario app/runtime#Settings failure prints diagnostics
    NX_CHECK(!created.has_value());
    if (!created.has_value()) {
        NX_CHECK(created.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(created.error().message.find("settings diagnostic") != std::string::npos);
        NX_CHECK(created.error().message.find("initial_log_level") != std::string::npos);
        NX_CHECK(created.error().message.find("settings failed") != std::string::npos);
    }

    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    ::close(saved_err);
    char buffer[2048]{};
    const ssize_t n = ::read(pipe_fds[0], buffer, sizeof buffer - 1U);
    ::close(pipe_fds[0]);
    NX_CHECK(n == 0);

    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void run_app_runtime_suites() {
    run_suite("app_runtime_time_base", test_time_base_mode_serialization);
    run_suite("app_runtime_identity", test_app_requires_identity);
    run_suite("app_runtime_identity_forms", test_app_identity_option_forms);
    run_suite("app_runtime_create_error", test_app_create_error_and_embedded_guard);
    run_suite("app_runtime_parse_error", test_app_parse_error_with_settings);
    run_suite("app_runtime_lifecycle", test_app_lifecycle_and_sigpipe);
    run_suite("app_runtime_help", test_app_help_and_short_identity);
    run_suite("app_runtime_sighup", test_app_sighup);
    run_suite("app_runtime_files", test_app_settings_directory_path);
    run_suite("app_runtime_no_settings_env", test_app_no_settings_environment);
    run_suite("app_runtime_bad_settings", test_app_settings_failure_returns_diagnostics);
    run_suite("app_runtime_counter_gate", test_app_counter_capacity_gate);
    run_suite("app_runtime_gauge_histogram_gates", test_app_gauge_histogram_capacity_gates);
    run_suite("app_runtime_invalid_metrics", test_app_invalid_metrics_capacity);
    run_suite("app_runtime_meter_gate", test_app_meter_capacity_gates);
    run_suite("app_runtime_external", test_app_external_base_missing);
    run_suite("app_runtime_single", test_app_second_instance_rejected);
    run_suite("app_runtime_outcfg", test_app_output_config_and_loss_overload);
    run_suite("app_runtime_cfgsub", test_app_subscribe_with_config_overloads);
    run_suite("app_runtime_loss", test_app_explicit_loss_callback);
    run_suite("app_runtime_loss_default", test_app_default_loss_callback);
    run_suite("app_runtime_consumer_fail", test_app_consumer_create_failure);
    run_suite("app_runtime_done", test_app_after_shutdown_and_type_mismatch);
    run_suite("app_runtime_ports", test_app_input_and_output);
    run_suite("app_runtime_second", test_app_multiple_subscriptions);
    run_suite("app_runtime_limits", test_app_subscription_limits);
    run_suite("app_runtime_diagnostics", test_app_diagnostic_gate);
    run_suite("app_runtime_cyclic", test_app_cyclic_run_tick);
    run_suite("app_runtime_cyclic_subscriptions", test_app_cyclic_run_subscriptions);
    run_suite("app_runtime_supervision", test_supervision_gate_and_reporting);
    run_suite("app_runtime_supervision_snapshot", test_supervision_snapshot_function_group);
    run_suite("app_runtime_supervision_failures", test_supervision_channel_failures);
    run_suite("app_runtime_supervision_setup", test_supervision_setup_failures);
    run_suite("app_runtime_supervision_claim", test_supervision_claim_configuration);
    run_suite("app_runtime_supervision_rollback", test_supervision_rollback_on_checkpoint_failure);
    run_suite("app_runtime_supervision_trigger", test_supervision_trigger_response);
    run_suite("app_runtime_supervision_alloc", test_supervision_tick_allocation);
    run_suite("app_runtime_multi_dispatch", test_app_multiple_subscription_dispatch);
    run_suite("app_runtime_cyclic_lost", test_app_cyclic_run_time_base_lost);
}

int main() {
    run_app_runtime_suites();
    std::printf("app runtime: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
