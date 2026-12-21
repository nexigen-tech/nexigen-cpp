// nexigen::exec pure suite planning helpers (change raise-aggregate-coverage,
// task 3.2): initial group state selection and dependency-ordered
// termination, tested without a live supervisor.
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/exec/suite/detail/suite_helpers.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace exec = nexigen::exec;
namespace core = nexigen::core;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

[[nodiscard]] exec::AppSpec app(std::string name, std::vector<std::string> dependencies = {}) {
    exec::AppSpec spec{};
    spec.app = std::move(name);
    spec.instance = "1";
    spec.command = "/bin/true";
    spec.function_group = "fg";
    spec.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
    exec::StateDependentStartupConfig config{};
    config.state = "Running";
    for (const std::string& dependency : dependencies) {
        config.dependencies.push_back(
            exec::ExecutionDependency{dependency, exec::ProcessState::Terminated});
    }
    spec.startup_configs.push_back(std::move(config));
    return spec;
}

void test_active_state() {
    exec::FunctionGroupConfig group{};
    group.name = "fg";
    group.states = {"Off", "Running", "Active"};
    group.initial_state = "Active";
    NX_CHECK(exec::detail::active_state_for_group(group) == "Active");

    group.initial_state.clear();
    NX_CHECK(exec::detail::active_state_for_group(group) == "Running");
    // @scenario exec/app-suite#Default initial state is the first non-Off state
    group.states = {"Off", "Starting", "Running"};
    NX_CHECK(exec::detail::active_state_for_group(group) == "Starting");

    group.states = {"Off"};
    NX_CHECK(exec::detail::active_state_for_group(group) == "Off");

    exec::FunctionGroupConfig root{};
    root.name = "RootFG";
    root.states = {"Off", "Startup", "Run"};
    root.initial_state = "Run";
    NX_CHECK(!exec::detail::active_state_for_group(root).empty());
    root.initial_state.clear();
    // @scenario exec/app-suite#RootFG starts in Startup
    NX_CHECK(exec::detail::active_state_for_group(root) == "Startup");
}

void test_termination_order() {
    exec::SuiteManifest manifest{};
    manifest.apps.push_back(app("alpha"));
    manifest.apps.push_back(app("beta", {"alpha"}));
    manifest.apps.push_back(app("gamma", {"beta"}));
    manifest.apps.push_back(app("delta", {"alpha", "beta", "ghost"}));

    const auto linear = exec::detail::termination_order(manifest, manifest.apps[2], "Running");
    NX_CHECK(linear.size() == 3U);
    if (linear.size() == 3U) {
        NX_CHECK(linear[0] == "alpha");
        NX_CHECK(linear[1] == "beta");
        NX_CHECK(linear[2] == "gamma");
    }

    const auto diamond = exec::detail::termination_order(manifest, manifest.apps[3], "Running");
    NX_CHECK(diamond.size() == 3U);
    if (diamond.size() == 3U) {
        NX_CHECK(diamond[0] == "alpha");
        NX_CHECK(diamond[1] == "beta");
        NX_CHECK(diamond[2] == "delta");
    }

    // A dependency cycle terminates after each app is visited once.
    exec::SuiteManifest cyclic{};
    cyclic.apps.push_back(app("one", {"two"}));
    cyclic.apps.push_back(app("two", {"one"}));
    const auto cycle = exec::detail::termination_order(cyclic, cyclic.apps[0], "Running");
    NX_CHECK(cycle.size() == 2U);

    // Unknown state and unknown app keep only the requested app.
    NX_CHECK(exec::detail::termination_order(manifest, manifest.apps[0], "Nope").size() == 1U);
    exec::AppSpec standalone = app("standalone", {"missing"});
    const auto isolated = exec::detail::termination_order(manifest, standalone, "Running");
    NX_CHECK(isolated.size() == 1U && isolated[0] == "standalone");
}

void test_dependency_predicates() {
    exec::SuiteManifest manifest{};
    exec::AppSpec alpha = app("alpha");
    alpha.startup_configs.front().startup_timeout_ms = 100U;
    manifest.apps.push_back(alpha);
    manifest.apps.push_back(app("beta", {"alpha"}));
    exec::AppSpec gamma = app("gamma", {"alpha"});
    gamma.startup_configs.front().dependencies.front().state = exec::ProcessState::Running;
    manifest.apps.push_back(std::move(gamma));

    NX_CHECK(exec::detail::dependency_satisfied(exec::ProcessState::Running,
                                                nexigen::contracts::AppState::Unknown,
                                                exec::ProcessState::Running, true));
    NX_CHECK(!exec::detail::dependency_satisfied(exec::ProcessState::Terminated,
                                                 nexigen::contracts::AppState::Running,
                                                 exec::ProcessState::Running, true));
    NX_CHECK(exec::detail::dependency_satisfied(exec::ProcessState::Idle,
                                                nexigen::contracts::AppState::Running,
                                                exec::ProcessState::Running, false));
    NX_CHECK(exec::detail::dependency_satisfied(exec::ProcessState::Idle,
                                                nexigen::contracts::AppState::Exited,
                                                exec::ProcessState::Terminated, false));
    NX_CHECK(!exec::detail::dependency_satisfied(exec::ProcessState::Idle,
                                                 nexigen::contracts::AppState::Running,
                                                 exec::ProcessState::Terminated, false));

    const auto running_tracked = [](std::string_view) { return exec::ProcessState::Running; };
    const auto terminated_tracked = [](std::string_view) { return exec::ProcessState::Terminated; };
    const auto ready_fallback = [](std::string_view) {
        return nexigen::contracts::AppState::Running;
    };
    NX_CHECK(exec::detail::dependencies_ready(manifest, manifest.apps[1], "Running",
                                              terminated_tracked, ready_fallback, true));
    NX_CHECK(!exec::detail::dependencies_ready(manifest, manifest.apps[1], "Running",
                                               running_tracked, ready_fallback, true));
    NX_CHECK(exec::detail::dependencies_ready(manifest, manifest.apps[1], "Nope", running_tracked,
                                              ready_fallback, true));

    const auto failed = [](std::string_view) { return nexigen::contracts::AppState::Failed; };
    const auto exited = [](std::string_view) { return nexigen::contracts::AppState::Exited; };
    const auto running = [](std::string_view) { return nexigen::contracts::AppState::Running; };
    NX_CHECK(exec::detail::dependency_failed(manifest, manifest.apps[1], "Running", failed));
    NX_CHECK(exec::detail::dependency_failed(manifest, manifest.apps[2], "Running", exited));
    NX_CHECK(!exec::detail::dependency_failed(manifest, manifest.apps[0], "Running", failed));
    NX_CHECK(!exec::detail::dependency_failed(manifest, manifest.apps[1], "Nope", failed));

    const auto alpha_state = [](std::string_view) { return std::string_view("Running"); };
    NX_CHECK(exec::detail::max_dependency_startup_ns(manifest, manifest.apps[1], "Running",
                                                     alpha_state) == 100'000'000U);
    NX_CHECK(exec::detail::max_dependency_startup_ns(manifest, manifest.apps[0], "Running",
                                                     alpha_state) == 0U);

    NX_CHECK(exec::detail::time_base_daemon_running(manifest, running));
    manifest.time_base_process = "alpha";
    NX_CHECK(exec::detail::time_base_daemon_running(manifest, running));
    NX_CHECK(!exec::detail::time_base_daemon_running(manifest, failed));
}

void test_request_decisions() {
    exec::SuiteManifest manifest{};
    exec::FunctionGroupConfig group{};
    group.name = "fg";
    group.states = {"Off", "Running"};
    manifest.function_groups.push_back(group);

    NX_CHECK(exec::detail::initial_state_for_group(manifest, "fg") == "Running");
    NX_CHECK(exec::detail::initial_state_for_group(manifest, "missing") == "Off");

    using exec::detail::StartRequestOutcome;
    NX_CHECK(exec::detail::start_request_outcome(true, true) == StartRequestOutcome::Launch);
    NX_CHECK(exec::detail::start_request_outcome(true, false) ==
             StartRequestOutcome::NothingToLaunch);
    NX_CHECK(exec::detail::start_request_outcome(false, false) == StartRequestOutcome::UnknownApp);

    using nexigen::contracts::RecoveryReason;
    NX_CHECK(
        exec::detail::recovery_admission_reason(exec::SuiteState::Running, true, false, false) ==
        nexigen::contracts::RecoveryReason::None);
    NX_CHECK(
        exec::detail::recovery_admission_reason(exec::SuiteState::Failed, true, false, false) ==
        nexigen::contracts::RecoveryReason::NotOperational);
    NX_CHECK(
        exec::detail::recovery_admission_reason(exec::SuiteState::Running, false, false, false) ==
        nexigen::contracts::RecoveryReason::UnknownProcess);
    NX_CHECK(
        exec::detail::recovery_admission_reason(exec::SuiteState::Running, true, true, false) ==
        nexigen::contracts::RecoveryReason::AlreadyRestarting);
    NX_CHECK(
        exec::detail::recovery_admission_reason(exec::SuiteState::Running, true, false, true) ==
        nexigen::contracts::RecoveryReason::AlreadyRestarting);

    NX_CHECK(
        exec::detail::restart_precheck(exec::SuiteState::Running, true, false, false).has_value());
    NX_CHECK(
        !exec::detail::restart_precheck(exec::SuiteState::Stopped, true, false, false).has_value());
    NX_CHECK(
        exec::detail::restart_precheck(exec::SuiteState::Running, false, false, false).error() ==
        core::ErrorCode::InvalidArgument);
    NX_CHECK(exec::detail::restart_precheck(exec::SuiteState::Running, true, true, false).error() ==
             core::ErrorCode::Conflict);
    NX_CHECK(exec::detail::restart_precheck(exec::SuiteState::Running, true, false, true).error() ==
             core::ErrorCode::Conflict);
}

} // namespace

int main() {
    test_active_state();
    test_termination_order();
    test_dependency_predicates();
    test_request_decisions();
    std::printf("suite_helpers: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
