// Behaviour guard for the application compile-surface split.
//
// The split moves the runtime body behind an opaque pointer and compiles the
// built-in policies once. These checks are the oracle that the extraction did
// not change bootstrap semantics: identity validation, time-base mode
// selection, and supervision establishment before `run`.
#include <cstdint>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/phm/health_state.hpp>

namespace {

namespace app = nexigen::app;
namespace com = nexigen::com;
namespace core = nexigen::core;

int g_checks = 0;
int g_failures = 0;

#define GUARD_CHECK(condition)                                                                     \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(condition)) {                                                                        \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);              \
        }                                                                                          \
    } while (false)

using Runtime = app::Application<app::policies::ConsolePolicy>;

std::unique_ptr<Runtime> create(std::initializer_list<const char*> values, app::TimeBaseMode mode) {
    std::unique_ptr<const char*[]> argv{new const char*[values.size() + 1U]};
    argv[0] = "behaviour-guard";
    std::size_t index = 1U;
    for (const char* value : values) {
        argv[index++] = value;
    }
    auto created =
        Runtime::create(static_cast<int>(values.size() + 1U), argv.get(), "behaviour-guard", mode);
    if (!created.has_value() || !*created) {
        return nullptr;
    }
    return std::move(*created);
}

void test_identity_is_required_before_run() {
    auto missing = Runtime::create(1, nullptr, "behaviour-guard", app::TimeBaseMode::Embedded);
    GUARD_CHECK(!missing.has_value());
    if (!missing.has_value()) {
        GUARD_CHECK(missing.error() == core::ErrorCode::InvalidArgument);
        GUARD_CHECK(missing.error().message.find("--app-id") != std::string::npos);
    }
}

void test_embedded_mode_is_selected() {
    auto runtime = create({"--app-id", "GUARD1"}, app::TimeBaseMode::Embedded);
    GUARD_CHECK(runtime != nullptr);
    if (runtime != nullptr) {
        GUARD_CHECK(runtime->to_string().find("mode=embedded") != std::string::npos);
        GUARD_CHECK(runtime->shutdown().has_value());
    }
}

void test_external_mode_fails_without_a_time_base() {
    auto runtime = create({"--app-id", "GUARD2"}, app::TimeBaseMode::External);
    GUARD_CHECK(runtime == nullptr);
}

void test_supervision_is_established_before_run() {
    // A local field stands in for a running SM publication; opening the
    // PHM/EM/SM handles then happens inside `create`, before any `run` call.
    auto node = com::Node::create();
    GUARD_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string run_id = "guard" + std::to_string(static_cast<long long>(::getpid()));
    auto service = com::ServiceName::create(("Nexigen/" + run_id + "/SM/Status").c_str());
    GUARD_CHECK(service.has_value());
    if (!service.has_value()) {
        return;
    }
    nexigen::contracts::SmStatusSnapshot payload{};
    payload.group_count = 1U;
    payload.groups[0].set_name("Simulation");
    payload.groups[0].set_state("Off");
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) == 0) {
        payload.mono_ns = static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                          static_cast<std::uint64_t>(ts.tv_nsec);
    }
    auto field = com::Field<nexigen::contracts::SmStatusSnapshot>::create(*node, *service, payload);
    GUARD_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }

    static_cast<void>(::setenv("NEXIGEN_FUNCTION_GROUP", "Simulation", 1));
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1));
    auto runtime = create({"--app-id", "GUARD3"}, app::TimeBaseMode::Embedded);
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    static_cast<void>(::unsetenv("NEXIGEN_FUNCTION_GROUP"));
    GUARD_CHECK(runtime != nullptr);
    if (runtime != nullptr) {
        GUARD_CHECK(runtime->supervised());
        GUARD_CHECK(runtime->report_checkpoint(1U).has_value());
        GUARD_CHECK(runtime->report_health(nexigen::phm::HealthState::Ok).has_value());
        GUARD_CHECK(runtime->shutdown().has_value());
    }
}

} // namespace

// @scenario app/compile-surface#Custom core and optional definitions preserve behavior
// @scenario app/compile-surface#Optional definitions are necessary only when used
int main() {
    test_identity_is_required_before_run();
    test_embedded_mode_is_selected();
    test_external_mode_fails_without_a_time_base();
    test_supervision_is_established_before_run();
    std::printf("app compile surface guard: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
