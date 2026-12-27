// Shared harness, signal types and fixtures for the split app-runtime test TUs.
#pragma once

//
// COM-gated: the runtime owns one event input and an optional event output, so
// these tests build only with NEXIGEN_ENABLE_COM=ON.
#include "app_test_support.hpp"
#include "runtime_supervision_support.hpp"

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
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/contracts/transition_result.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>

namespace com = nexigen::com;
namespace phm = nexigen::phm;
using namespace nexigen::app::test_support;

namespace app_runtime_test_support {

struct RuntimeSignal {
    std::uint64_t sequence{};
    double value{};
};

struct OtherSignal {
    std::uint64_t sequence{};
};

using TestPolicy = app::policies::ConsolePolicy;
using TestApp = app::Application<TestPolicy>;

inline std::string unique_service(std::string_view suffix) {
    return "Nexigen/Test/AppRuntime/" + std::to_string(::getpid()) + "/" + std::string(suffix);
}

inline std::vector<const char*> args(std::initializer_list<const char*> values) {
    std::vector<const char*> out;
    out.reserve(values.size() + 1);
    out.push_back("app-runtime-test");
    for (const char* value : values) {
        out.push_back(value);
    }
    return out;
}

inline void write_settings_directory(const std::string& dir, std::string_view metrics) {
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

} // namespace app_runtime_test_support

using namespace app_runtime_test_support;

void test_time_base_mode_serialization();
void test_app_requires_identity();
void test_app_identity_option_forms();
void test_app_create_error_and_embedded_guard();
void test_app_parse_error_with_settings();
void test_app_lifecycle_and_sigpipe();
void test_app_help_and_short_identity();
void test_app_sighup();
void test_app_settings_directory_path();
void test_app_no_settings_environment();
void test_app_settings_failure_returns_diagnostics();
void test_app_counter_capacity_gate();
void test_app_gauge_histogram_capacity_gates();
void test_app_invalid_metrics_capacity();
void test_app_meter_capacity_gates();
void test_app_external_base_missing();
void test_app_second_instance_rejected();
void test_app_output_config_and_loss_overload();
void test_app_subscribe_with_config_overloads();
void test_app_explicit_loss_callback();
void test_app_default_loss_callback();
void test_app_consumer_create_failure();
void test_app_after_shutdown_and_type_mismatch();
void test_app_input_and_output();
void test_app_multiple_subscriptions();
void test_app_subscription_limits();
void test_app_diagnostic_gate();
void test_app_cyclic_run_tick();
void test_app_cyclic_run_subscriptions();
void test_supervision_gate_and_reporting();
void test_supervision_snapshot_function_group();
void test_supervision_channel_failures();
void test_supervision_setup_failures();
void test_supervision_claim_configuration();
void test_supervision_rollback_on_checkpoint_failure();
void test_supervision_trigger_response();
void test_supervision_tick_allocation();
void test_app_multiple_subscription_dispatch();
void test_app_cyclic_run_time_base_lost();
