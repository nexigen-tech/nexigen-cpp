// Tests for app::Application<Policy> (change add-app-runtime-facade; spec app/runtime).
//
// COM-gated: the runtime owns one event input and an optional event output, so
// these tests build only with NEXIGEN_ENABLE_COM=ON.
#include "app_test_support.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <unistd.h>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/transition_result.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>

namespace {

namespace com = nexigen::com;
namespace core = nexigen::core;
namespace phm = nexigen::phm;

struct RuntimeSignal {
    std::uint64_t sequence{};
    double value{};
};

struct OtherSignal {
    std::uint64_t sequence{};
};

using TestPolicy = app::policies::ConsolePolicy;
using TestApp = app::Application<TestPolicy>;

std::string unique_service(std::string_view suffix) {
    return "Nexigen/Test/AppRuntime/" + std::to_string(::getpid()) + "/" + std::string(suffix);
}

std::vector<const char*> args(std::initializer_list<const char*> values) {
    std::vector<const char*> out;
    out.reserve(values.size() + 1);
    out.push_back("app-runtime-test");
    for (const char* value : values) {
        out.push_back(value);
    }
    return out;
}

void write_settings_directory(const std::string& dir, std::string_view metrics) {
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    write_text(dir + "/logging.json", R"({"initial_log_level":"debug"})");
    write_text(dir + "/metrics.json", metrics);
    write_text(dir + "/tracing.json", "{}");
    write_text(dir + "/chrono.json", "{}");
}

template <class Fn> std::string capture_stdout(Fn&& action) {
    std::fflush(stdout);
    int pipe_fds[2]{};
    NX_CHECK(::pipe(pipe_fds) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    NX_CHECK(saved_out >= 0);
    NX_CHECK(::dup2(pipe_fds[1], STDOUT_FILENO) == STDOUT_FILENO);
    static_cast<void>(::close(pipe_fds[1]));
    action();
    std::fflush(stdout);
    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    static_cast<void>(::close(saved_out));
    std::string captured;
    char buffer[256]{};
    for (;;) {
        const ssize_t n = ::read(pipe_fds[0], buffer, sizeof buffer);
        if (n <= 0) {
            break;
        }
        captured.append(buffer, static_cast<std::size_t>(n));
    }
    static_cast<void>(::close(pipe_fds[0]));
    return captured;
}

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

template <class T>
std::optional<com::EventProducer<T>>
make_event_producer(com::Node& node, const std::string& service, const char* tag) {
    auto name = com::ServiceName::create(service.c_str());
    if (!name) {
        return std::nullopt;
    }
    auto channel = com::EventChannel<T>::create(node, *name);
    if (!channel) {
        return std::nullopt;
    }
    auto producer = channel->producer(tag);
    if (!producer) {
        return std::nullopt;
    }
    return std::optional<com::EventProducer<T>>{std::move(*producer)};
}

void send_runtime_input_once(const std::string& in_service) {
    std::this_thread::sleep_for(std::chrono::milliseconds{100});
    auto node = com::Node::create();
    auto name = com::ServiceName::create(in_service.c_str());
    if (!node || !name) {
        return;
    }
    auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name);
    if (!channel) {
        return;
    }
    auto producer = channel->producer("TEST");
    if (!producer) {
        return;
    }
    static_cast<void>(producer->publish_now(RuntimeSignal{42U, 3.5}, 0x1001U));
    std::this_thread::sleep_for(std::chrono::milliseconds{200});
    static_cast<void>(::kill(::getpid(), SIGTERM));
}

bool observe_runtime_output(
    com::Result<com::Subscriber<RuntimeSignal, com::EventHeader>>& subscriber) {
    if (!subscriber) {
        return false;
    }
    for (int attempt = 0; attempt < 20; ++attempt) {
        auto got = subscriber->receive();
        if (got && got->has_value()) {
            NX_CHECK((**got).payload().sequence == 42U);
            NX_CHECK((**got).payload().value == 7.0);
            // @scenario app/runtime#Manifest identity is accepted
            // @scenario app/runtime#Output carries the application identity
            NX_CHECK((**got).user_header().app_id_text() == "IO_TEST");
            NX_CHECK((**got).user_header().event_code == 0x2001U);
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    return false;
}

void test_app_input_and_output() {
    auto argv = args({"--app-id", "IO_TEST"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-io",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }

    const std::string in_service = unique_service("in");
    const std::string out_service = unique_service("out");
    std::atomic<std::uint64_t> received{0};
    auto* output = app->publish<RuntimeSignal>(out_service);
    NX_CHECK(output != nullptr);
    auto subscriber_node = com::Node::create();
    auto output_name = com::ServiceName::create(out_service.c_str());
    NX_CHECK(subscriber_node.has_value());
    NX_CHECK(output_name.has_value());
    com::ChannelConfig subscribe_config{};
    auto output_subscriber =
        subscriber_node && output_name
            ? com::Subscriber<RuntimeSignal, com::EventHeader>::create(
                  *subscriber_node, *output_name, subscribe_config.publish_subscribe_options())
            : com::Result<com::Subscriber<RuntimeSignal, com::EventHeader>>{
                  std::unexpected(com::Error::Unknown)};
    NX_CHECK(output_subscriber.has_value());
    if (!output_subscriber.has_value()) {
        std::fprintf(stderr, "output subscriber: %s\n",
                     std::string(com::to_string(output_subscriber.error())).c_str());
    }
    std::atomic<std::uint32_t> input_code{0};
    std::thread::id input_thread{};
    const bool subscribed = app->subscribe<RuntimeSignal>(
        in_service, [&](const com::EventHeader& header, const RuntimeSignal& signal) {
            input_thread = std::this_thread::get_id();
            received.store(signal.sequence + 1U, std::memory_order_release);
            input_code.store(header.event_code, std::memory_order_release);
            if (output != nullptr) {
                static_cast<void>(output->publish_now(
                    RuntimeSignal{signal.sequence, signal.value * 2.0}, 0x2001U));
            }
        });
    NX_CHECK(subscribed);

    std::jthread sender{[&in_service] { send_runtime_input_once(in_service); }};

    const auto reason = app->run();
    NX_CHECK(reason.has_value());
    // @scenario app/runtime#Input is delivered to the callback
    NX_CHECK(received.load(std::memory_order_acquire) == 43U);
    NX_CHECK(input_code.load(std::memory_order_acquire) == 0x1001U);
    NX_CHECK(input_thread == std::this_thread::get_id());
    NX_CHECK(observe_runtime_output(output_subscriber));
    NX_CHECK(app->shutdown().has_value());
    sender.join();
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
            NX_CHECK(loaded->settings.metrics.options.collect_interval == std::chrono::seconds{1});
            NX_CHECK(loaded->settings.logging.options.initial_log_level == core::LogLevel::Info);
            NX_CHECK(loaded->settings.app_id.text() == "ENVNO");
        }
    }

    level_env.set("warning");
    interval_env.set("42");
    {
        auto loaded = app::detail::load_or_default_settings(argc, argv.data(), "runtime-env");
        NX_CHECK(loaded.has_value());
        if (loaded.has_value()) {
            NX_CHECK(loaded->settings.logging.options.initial_log_level == core::LogLevel::Warning);
            NX_CHECK(loaded->settings.metrics.options.collect_interval ==
                     std::chrono::nanoseconds{42});
            NX_CHECK(loaded->settings.logging.diagnostics.empty());
            NX_CHECK(loaded->settings.metrics.diagnostics.empty());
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

void test_app_counter_capacity_gate() {
    const std::string dir = "/tmp/opencode/app-runtime-counter-" + std::to_string(::getpid());
    write_settings_directory(dir, R"({"max_counters":7})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "CGATE"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-counter",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        std::error_code cleanup_error;
        std::filesystem::remove_all(dir, cleanup_error);
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->counter("filler") != nullptr);
    auto* signals = app->counter("signals_processed");
    // @scenario app/runtime#Failed counter blocks run
    NX_CHECK(signals == nullptr);
    if (signals == nullptr) {
        const auto reason = app->run();
        NX_CHECK(!reason.has_value());
        if (!reason.has_value()) {
            NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
        }
        bool named = false;
        for (const auto& diagnostic : app->diagnostics()) {
            named = named || diagnostic.field == "signals_processed";
        }
        // @scenario app/runtime#Diagnostics are inspectable
        NX_CHECK(named);
    }
    NX_CHECK(app->shutdown().has_value());
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

/// Gauge and histogram capacity gates fail like the counter gate: the handle
/// is null, the diagnostic names it, and run() refuses to start.
void test_app_gauge_histogram_capacity_gates() {
    const auto run_gate = [&](const char* tag, const char* metrics, bool gauge_case) {
        const std::string dir =
            "/tmp/opencode/app-runtime-" + std::string(tag) + "-" + std::to_string(::getpid());
        write_settings_directory(dir, metrics);
        auto argv = args({"--settings", dir.c_str(), "--app-id", gauge_case ? "GGATE" : "HGATE"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), tag,
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (!created.has_value() || !*created) {
            std::error_code cleanup_error;
            std::filesystem::remove_all(dir, cleanup_error);
            return;
        }
        auto app = std::move(*created);
        const double bounds[] = {1.0, 2.0};
        void* first = gauge_case ? static_cast<void*>(app->gauge("first"))
                                 : static_cast<void*>(app->histogram("first", bounds));
        NX_CHECK(first != nullptr);
        void* handle = gauge_case ? static_cast<void*>(app->gauge("value"))
                                  : static_cast<void*>(app->histogram("latency", bounds));
        NX_CHECK(handle == nullptr);
        const auto reason = app->run();
        NX_CHECK(!reason.has_value());
        if (!reason.has_value()) {
            NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
        }
        bool named = false;
        for (const auto& diagnostic : app->diagnostics()) {
            named = named || diagnostic.field == (gauge_case ? "value" : "latency");
        }
        NX_CHECK(named);
        NX_CHECK(app->shutdown().has_value());
        std::error_code error;
        std::filesystem::remove_all(dir, error);
    };
    run_gate("gauge-gate", R"({"max_gauges":1})", true);
    run_gate("histogram-gate", R"({"max_explicit_histograms":1})", false);
}

/// An unusable metrics capacity configuration is rejected at create time.
void test_app_invalid_metrics_capacity() {
    const std::string dir = "/tmp/opencode/app-runtime-nometer-" + std::to_string(::getpid());
    write_settings_directory(dir, R"({"max_meters":0})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "NOMETER"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-nometer",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(!created.has_value());
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_external_base_missing() {
    const std::string dir = "/tmp/opencode/app-runtime-external-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    const std::string segment =
        "/nexigen-app-runtime-missing-" + std::to_string(static_cast<long>(::getpid()));
    write_text(dir + "/chrono.json",
               std::string(R"({"segment_name":")") + segment + std::string(R"("})"));
    auto argv = args({"--settings", dir.c_str(), "--app-id", "EXT"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-external",
                                   app::TimeBaseMode::External);
    // @scenario app/runtime#Missing external base fails
    NX_CHECK(!created.has_value());
    if (!created.has_value()) {
        NX_CHECK(created.error() == core::ErrorCode::NotFound);
    }
    NX_CHECK(!chrono::TimeBaseClock::attached());
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_sighup() {
    auto argv = args({"--app-id", "SIGHUP"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-hup",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }
    std::jthread stopper{[] {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        static_cast<void>(::kill(::getpid(), SIGHUP));
    }};
    const auto reason = app->run();
    // @scenario app/runtime#SIGHUP drains and exits cleanly
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sighup);
        NX_CHECK(app::exit_code(*reason) == 0);
    }
    NX_CHECK(app->shutdown().has_value());
    stopper.join();
}

void test_app_multiple_subscriptions() {
    auto argv = args({"--app-id", "SECOND"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-second",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }
    NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("first"), [](const RuntimeSignal&) {}));
    NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("second"), [](const RuntimeSignal&) {}));
    std::jthread stopper{[] {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};
    const auto reason = app->run();
    // @scenario app/runtime#Idle input still observes stop
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sigterm);
    }
    NX_CHECK(app->shutdown().has_value());
    stopper.join();
}

void test_app_multiple_subscription_dispatch() {
    auto argv = args({"--app-id", "MULTI"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-multi",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    const std::string first_service = unique_service("multi-first");
    const std::string second_service = unique_service("multi-second");
    std::atomic<std::uint64_t> first_value{0};
    std::atomic<std::uint64_t> second_value{0};
    std::thread::id first_thread{};
    std::thread::id second_thread{};
    // @scenario app/runtime#Multiple subscriptions are accepted
    NX_CHECK(app->subscribe<RuntimeSignal>(first_service, [&](const RuntimeSignal& signal) {
        first_thread = std::this_thread::get_id();
        first_value.store(signal.sequence + 1U, std::memory_order_release);
    }));
    NX_CHECK(app->subscribe<OtherSignal>(second_service, [&](const OtherSignal& signal) {
        second_thread = std::this_thread::get_id();
        second_value.store(signal.sequence + 2U, std::memory_order_release);
    }));

    std::jthread sender{[&] {
        auto node = com::Node::create();
        if (!node) {
            static_cast<void>(::kill(::getpid(), SIGTERM));
            return;
        }
        auto first_producer = make_event_producer<RuntimeSignal>(*node, first_service, "MUL1");
        auto second_producer = make_event_producer<OtherSignal>(*node, second_service, "MUL2");
        if (!first_producer || !second_producer) {
            static_cast<void>(::kill(::getpid(), SIGTERM));
            return;
        }
        for (int attempt = 0; attempt < 5000; ++attempt) {
            if (first_value.load(std::memory_order_acquire) == 0U) {
                static_cast<void>(first_producer->publish_now(RuntimeSignal{41U, 3.5}, 0x4001U));
            }
            if (second_value.load(std::memory_order_acquire) == 0U) {
                static_cast<void>(second_producer->publish_now(OtherSignal{7U}, 0x4002U));
            }
            if (first_value.load(std::memory_order_acquire) != 0U &&
                second_value.load(std::memory_order_acquire) != 0U) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};

    const auto reason = app->run();
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sigterm);
    }
    sender.join();
    NX_CHECK(first_value.load(std::memory_order_acquire) == 42U);
    NX_CHECK(second_value.load(std::memory_order_acquire) == 9U);
    // @scenario app/runtime#Callback work stays on the run thread
    NX_CHECK(first_thread == std::this_thread::get_id());
    NX_CHECK(second_thread == std::this_thread::get_id());
    NX_CHECK(app->shutdown().has_value());
}

void test_app_subscription_limits() {
    auto argv = args({"--app-id", "LIMIT"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-limit",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("limit0"), [](const RuntimeSignal&) {}));
    NX_CHECK(app->subscribe<OtherSignal>(unique_service("other"), [](const OtherSignal&) {}));
    for (std::size_t i = 2; i < TestApp::max_subscriptions; ++i) {
        NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("limit" + std::to_string(i)),
                                               [](const RuntimeSignal&) {}));
    }
    // @scenario app/runtime#Seventeenth subscription is rejected
    NX_CHECK(
        !app->subscribe<RuntimeSignal>(unique_service("limit16"), [](const RuntimeSignal&) {}));
    bool limit_named = false;
    for (const auto& diagnostic : app->diagnostics()) {
        limit_named = limit_named || diagnostic.field.find("limit16") != std::string::npos;
    }
    NX_CHECK(limit_named);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_output_config_and_loss_overload() {
    auto argv = args({"--app-id", "OUTCFG"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-outcfg",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig valid{};
    valid.max_publishers = 2U;
    const std::string service = unique_service("outcfg");
    NX_CHECK(app->publish<RuntimeSignal>(service, valid) != nullptr);
    auto service_name = com::ServiceName::create(service.c_str());
    NX_CHECK(service_name.has_value());
    if (service_name.has_value()) {
        auto second_channel =
            com::EventChannel<RuntimeSignal>::create(app->node(), *service_name, valid);
        NX_CHECK(second_channel.has_value());
        if (second_channel.has_value()) {
            auto second_producer = second_channel->producer("SECOND");
            // @scenario app/runtime#Output channel uses explicit limits
            NX_CHECK(second_producer.has_value());
        }
    }
    com::ChannelConfig invalid{};
    invalid.queue_size = 0U;
    // @scenario app/runtime#Invalid output configuration is diagnosed
    NX_CHECK(app->publish<RuntimeSignal>(unique_service("badcfg"), invalid) == nullptr);
    NX_CHECK(!app->diagnostics().empty());
    bool badcfg_named = false;
    for (const auto& diagnostic : app->diagnostics()) {
        badcfg_named = badcfg_named || diagnostic.field.find("badcfg") != std::string::npos;
    }
    NX_CHECK(badcfg_named);
    NX_CHECK(app->subscribe<RuntimeSignal>(
        unique_service("loss"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {}));
    NX_CHECK(app->shutdown().has_value());
}

void test_app_subscribe_with_config_overloads() {
    auto argv = args({"--app-id", "CFGSUB"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-cfgsub",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig config{};
    config.max_publishers = 2U;
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-payload"), [](const RuntimeSignal&) {}, config));
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-header"), [](const com::EventHeader&, const RuntimeSignal&) {},
        config));
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-loss"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {},
        config));
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-loss-header"), [](const com::EventHeader&, const RuntimeSignal&) {},
        [](const com::LossInfo&) {}, config));
    // Invalid names and channel limits take the diagnostic paths.
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>("", [](const RuntimeSignal&) {}, config));
    NX_CHECK(app->publish<RuntimeSignal>("") == nullptr);
    NX_CHECK(app->publish<RuntimeSignal>("", com::ChannelConfig{}) == nullptr);
    NX_CHECK(!app->subscribe<RuntimeSignal>(
        "", [](const RuntimeSignal&) {}, [](const com::LossInfo&) {}));
    com::ChannelConfig invalid{};
    invalid.queue_size = 0U;
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-bad"), [](const RuntimeSignal&) {}, invalid));
    // Fill the subscription table, then both overloads reject the 17th.
    for (std::size_t i = 4U; i < TestApp::max_subscriptions; ++i) {
        NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
            unique_service("cfg-fill" + std::to_string(i)), [](const RuntimeSignal&) {}, config));
    }
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-over"), [](const RuntimeSignal&) {}, config));
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-over-loss"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {},
        config));
    NX_CHECK(!app->subscribe<RuntimeSignal>(
        unique_service("plain-over"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {}));
    NX_CHECK(!app->diagnostics().empty());
    NX_CHECK(app->shutdown().has_value());
}

void test_app_meter_capacity_gates() {
    const std::string dir = "/tmp/opencode/app-runtime-meter-gate-" + std::to_string(::getpid());
    write_settings_directory(dir, R"({"max_meters":1})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "METERGATE"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-meter",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (created.has_value() && *created) {
        auto app = std::move(*created);
        // The logging meter consumed the single slot during TelemetryCore
        // initialization, so every app instrument records the meter failure.
        NX_CHECK(app->counter("late_counter") == nullptr);
        NX_CHECK(app->gauge("late_gauge") == nullptr);
        const std::array<double, 1> bounds{1.0};
        NX_CHECK(app->histogram("late_histogram", bounds) == nullptr);
        NX_CHECK(!app->diagnostics().empty());
        const auto reason = app->run();
        NX_CHECK(!reason.has_value());
        if (!reason.has_value()) {
            NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(app->shutdown().has_value());
    }
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_explicit_loss_callback() {
    auto argv = args({"--app-id", "LOSSIO"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-loss",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    const std::string service = unique_service("loss-explicit");
    std::atomic<std::uint64_t> lost{0};
    std::atomic<std::uint64_t> events{0};
    std::thread::id loss_thread{};
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        service,
        [&events](const RuntimeSignal&) { events.fetch_add(1U, std::memory_order_relaxed); },
        [&lost, &loss_thread](const com::LossInfo& info) {
            loss_thread = std::this_thread::get_id();
            lost.fetch_add(info.lost_count, std::memory_order_relaxed);
        },
        config));

    auto node = com::Node::create();
    auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(node.has_value() && name.has_value());
    if (!node || !name) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto producer = channel->producer("LOSS");
    NX_CHECK(producer.has_value());
    if (!producer) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }

    // Establish the subscriber with one event, then overflow the four-slot
    // queue with six events in the next tick; the following drain invokes the
    // explicit loss callback with the two dropped events.
    int stage = 0;
    const auto reason = app->run([&] {
        if (stage == 0) {
            NX_CHECK(producer->publish_now(RuntimeSignal{0U, 0.0}, 0x3001U).has_value());
            stage = 1;
            return true;
        }
        if (stage == 1) {
            if (events.load(std::memory_order_relaxed) == 0U) {
                return true;
            }
            for (std::uint64_t sequence = 1U; sequence <= 6U; ++sequence) {
                NX_CHECK(producer
                             ->publish_now(RuntimeSignal{sequence, static_cast<double>(sequence)},
                                           0x3001U)
                             .has_value());
            }
            stage = 2;
            return true;
        }
        return false;
    });
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Requested);
    }
    NX_CHECK(stage == 2);
    // @scenario app/runtime#Loss callback receives transport loss
    NX_CHECK(lost.load(std::memory_order_relaxed) == 2U);
    NX_CHECK(loss_thread == std::this_thread::get_id());
    NX_CHECK(events.load(std::memory_order_relaxed) == 5U);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_default_loss_callback() {
    auto argv = args({"--app-id", "LOSSDEF"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-lossdef",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    const std::string service = unique_service("loss-default");
    std::atomic<std::uint64_t> events{0};
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        service,
        [&events](const RuntimeSignal&) { events.fetch_add(1U, std::memory_order_relaxed); },
        config));

    auto node = com::Node::create();
    auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(node.has_value() && name.has_value());
    if (!node || !name) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto producer = channel->producer("LOSS");
    NX_CHECK(producer.has_value());
    if (!producer) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }

    // Same overflow through the default logger-backed loss callback.
    int stage = 0;
    const auto reason = app->run([&] {
        if (stage == 0) {
            NX_CHECK(producer->publish_now(RuntimeSignal{0U, 0.0}, 0x3002U).has_value());
            stage = 1;
            return true;
        }
        if (stage == 1) {
            if (events.load(std::memory_order_relaxed) == 0U) {
                return true;
            }
            for (std::uint64_t sequence = 1U; sequence <= 6U; ++sequence) {
                NX_CHECK(producer
                             ->publish_now(RuntimeSignal{sequence, static_cast<double>(sequence)},
                                           0x3002U)
                             .has_value());
            }
            stage = 2;
            return true;
        }
        return false;
    });
    NX_CHECK(reason.has_value());
    NX_CHECK(stage == 2);
    NX_CHECK(events.load(std::memory_order_relaxed) == 5U);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_consumer_create_failure() {
    auto argv = args({"--app-id", "SUBCREATE"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-subcreate",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    const std::string service = unique_service("sub-create-fail");
    auto node = com::Node::create();
    auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(node.has_value() && name.has_value());
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    std::optional<com::EventChannel<RuntimeSignal>> other_channel{};
    std::optional<com::EventProducer<RuntimeSignal>> other_producer{};
    std::optional<com::EventListener> existing_listener{};
    if (node && name) {
        auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name, config);
        NX_CHECK(channel.has_value());
        if (channel) {
            other_channel.emplace(std::move(*channel));
            auto producer = other_channel->producer("OTHER");
            NX_CHECK(producer.has_value());
            if (producer.has_value()) {
                other_producer.emplace(std::move(*producer));
            }
        }
        auto listener = com::EventListener::create(*node, *name, config.event_options());
        NX_CHECK(listener.has_value());
        if (listener.has_value()) {
            existing_listener.emplace(std::move(*listener));
        }
    }
    std::atomic<std::uint64_t> callbacks{0};
    // @scenario app/runtime#Failed subscription blocks run
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        service, [&callbacks](const RuntimeSignal&) { callbacks.fetch_add(1U); }, config));
    NX_CHECK(!app->diagnostics().empty());
    bool service_named = false;
    for (const auto& diagnostic : app->diagnostics()) {
        service_named = service_named || diagnostic.field == service;
    }
    NX_CHECK(service_named);
    const auto reason = app->run();
    NX_CHECK(!reason.has_value());
    if (!reason.has_value()) {
        NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(callbacks.load() == 0U);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_after_shutdown_and_type_mismatch() {
    {
        auto argv = args({"--app-id", "DONE1"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-done",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (!created.has_value() || !*created) {
            return;
        }
        auto app = std::move(*created);
        NX_CHECK(app->shutdown().has_value());
        NX_CHECK(!app->run().has_value());
        NX_CHECK(!app->run([] {}).has_value());
        NX_CHECK(!app->logger().has_value());
        NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
        NX_CHECK(app->shutdown().has_value());
    }
}

void test_app_diagnostic_gate() {
    auto argv = args({"--app-id", "DIAG"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-diag",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }
    NX_CHECK(!app->subscribe<RuntimeSignal>("", [](const RuntimeSignal&) {}));
    NX_CHECK(app->counter("") == nullptr);
    NX_CHECK(app->gauge("") == nullptr);
    const std::array<double, 1> bounds{1.0};
    NX_CHECK(app->histogram("", bounds) == nullptr);
    const auto reason = app->run();
    NX_CHECK(!reason.has_value());
    if (!reason.has_value()) {
        NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!app->diagnostics().empty());
    NX_CHECK(!app->to_string().empty());
    NX_CHECK(app->to_string().find("diagnostics=") != std::string::npos);
    const auto cyclic = app->run([] { return false; });
    NX_CHECK(!cyclic.has_value());
    if (!cyclic.has_value()) {
        NX_CHECK(cyclic.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(app->shutdown().has_value());
}

void test_app_cyclic_run_tick() {
    auto argv = args({"--app-id", "CYCLIC"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-cyclic",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    int ticks = 0;
    // @scenario app/runtime#Cyclic tick runs each iteration
    const auto reason = app->run([&ticks]() {
        ++ticks;
        return ticks < 3;
    });
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Requested);
    }
    NX_CHECK(ticks == 3);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_cyclic_run_time_base_lost() {
    const std::string segment_name =
        "/nexigen-app-runtime-cyclic-lost-" + std::to_string(static_cast<long>(::getpid()));
    auto created = chrono::time_base_access::TimeBaseSegment::create(segment_name, 0x5255U);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    chrono::time_base_access::TimeBaseSegment segment = std::move(*created);
    chrono::TimeBaseBlock block{};
    block.status = chrono::TimeBaseStatus::Ready;
    block.boot_token = 0x5255U;
    block.domain_count = 1U;
    block.rows[0].domain_id = chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = 1U;
    block.rows[0].canonical_anchor_ns = 1;
    block.rows[0].valid_from_native = 1U;
    block.rows[0].valid_to_native = std::numeric_limits<std::uint64_t>::max();
    block.rows[0].valid_from_canonical = 1U;
    block.rows[0].valid_to_canonical = std::numeric_limits<std::uint64_t>::max();
    chrono::time_base_access::TimeBaseWriter{*segment.block()}.publish(block, 1U);

    const std::string dir = "/tmp/opencode/app-runtime-cyclic-lost-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    write_text(dir + "/chrono.json", std::string(R"({"segment_name":")") + segment_name +
                                         R"(","stale_after_ns":1,"holdover_ns":2})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "TBLOST"});
    auto app_created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                       "runtime-cyclic-lost", app::TimeBaseMode::External);
    NX_CHECK(app_created.has_value());
    if (app_created.has_value() && *app_created) {
        auto app = std::move(*app_created);
        int ticks = 0;
        const auto reason = app->run([&ticks] { ++ticks; });
        // @scenario app/runtime#Cyclic tick observes stop and time base
        NX_CHECK(reason.has_value());
        if (reason.has_value()) {
            NX_CHECK(*reason == app::StopReason::TimeBaseLost);
        }
        NX_CHECK(ticks == 0);
        NX_CHECK(app->shutdown().has_value());
    }
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_cyclic_run_subscriptions() {
    auto argv = args({"--app-id", "CYCLIO"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-cyclio",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    const std::string in_service = unique_service("cyclic-in");
    std::atomic<std::uint64_t> received{0};
    std::atomic<std::uint64_t> ticks{0};
    NX_CHECK(app->subscribe<RuntimeSignal>(in_service, [&received](const RuntimeSignal& signal) {
        received.store(signal.sequence + 1U, std::memory_order_release);
    }));
    std::jthread sender{[&in_service] { send_runtime_input_once(in_service); }};
    const auto reason = app->run([&ticks] { ticks.fetch_add(1U, std::memory_order_relaxed); });
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sigterm);
    }
    // @scenario app/runtime#Cyclic tick still dispatches subscriptions
    NX_CHECK(received.load(std::memory_order_acquire) == 43U);
    NX_CHECK(ticks.load(std::memory_order_relaxed) > 0U);
    NX_CHECK(app->shutdown().has_value());
    sender.join();
}

nexigen::contracts::GroupStatePayload group_payload(std::string_view state) {
    nexigen::contracts::GroupStatePayload payload{};
    std::snprintf(payload.state, sizeof payload.state, "%.*s", static_cast<int>(state.size()),
                  state.data());
    return payload;
}

std::optional<com::Field<nexigen::contracts::GroupStatePayload>>
make_group_state_field(std::string_view group) {
    auto node = com::Node::create();
    if (!node) {
        return std::nullopt;
    }
    const std::string service = "Nexigen/SM/State/" + std::string(group);
    auto name = com::ServiceName::create(service.c_str());
    if (!name) {
        return std::nullopt;
    }
    auto field = com::Field<nexigen::contracts::GroupStatePayload>::create(*node, *name,
                                                                           group_payload("Off"));
    if (!field) {
        return std::nullopt;
    }
    return std::optional<com::Field<nexigen::contracts::GroupStatePayload>>{std::move(*field)};
}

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
    NX_CHECK(field->set(group_payload("Running")).has_value());
    state = app->group_state();
    NX_CHECK(state.has_value());
    if (state.has_value()) {
        NX_CHECK(std::string_view(state->state) == "Running");
    }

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
                NX_CHECK(field->set(group_payload("Running")).has_value());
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

} // namespace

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
