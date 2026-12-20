// nexigen latency benchmark — benchmark-only suite tick harness object.
//
// Compiled into `nexigen-latency`, never into a production library. The only
// library-side benchmark code is the bridge declared in the exec private
// runtime-state header (change latency-baseline, scenario 2.1 follow-up).
#include "suite_tick_benchmark.hpp"

#include <memory>
#include <string>
#include <utility>

#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/process/child_process.hpp>
#include <nexigen/exec/process/sys_helpers.hpp>
#include <nexigen/exec/suite/detail/suite_runtime_state.hpp>
#include <nexigen/exec/suite/impact_on_app_suite_operability.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_state.hpp>

namespace nexigen::latency {

namespace {

namespace exec = nexigen::exec;
namespace exec_detail = nexigen::exec::detail;
namespace contracts = nexigen::contracts;

} // namespace

/// @brief Benchmark-only state: one minimal runtime suite and its manifest.
struct SuiteTickBenchmark::Impl {
    exec::SuiteManifest manifest{};
    exec_detail::RuntimeSuite suite{};
};

SuiteTickBenchmark::SuiteTickBenchmark(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}

SuiteTickBenchmark::~SuiteTickBenchmark() = default;
SuiteTickBenchmark::SuiteTickBenchmark(SuiteTickBenchmark&& other) noexcept = default;
SuiteTickBenchmark& SuiteTickBenchmark::operator=(SuiteTickBenchmark&& other) noexcept = default;

std::unique_ptr<SuiteTickBenchmark> SuiteTickBenchmark::create(std::string suite_dir) {
    auto impl = std::make_unique<Impl>();
    const std::uint64_t start = exec_detail::monotonic_now_ns();
    if (start == 0) {
        return nullptr;
    }

    exec::SuiteManifest& manifest = impl->manifest;
    manifest.version = 1;
    manifest.suite_id = "latency";
    manifest.run_id = "latency";
    manifest.run_dir = suite_dir;
    manifest.artifacts_path = suite_dir;
    manifest.suite_restart_attempts = 0;

    exec::FunctionGroupConfig group{};
    group.name = "fg";
    group.states = {"Running"};
    group.initial_state = "Running";
    manifest.function_groups.push_back(std::move(group));

    exec::AppSpec spec{};
    spec.app = "bench";
    spec.instance = "1";
    spec.command = "/bin/true";
    spec.function_group = "fg";
    spec.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
    exec::StateDependentStartupConfig config{};
    config.state = "Running";
    spec.startup_configs.push_back(std::move(config));
    manifest.apps.push_back(std::move(spec));

    exec_detail::RuntimeSuite& suite = impl->suite;
    suite.manifest = &manifest;
    suite.suite_dir = suite_dir;
    suite.state_path = suite_dir + "/suite-state.json";
    suite.exit_path = suite_dir + "/suite-exit.json";
    // Short relative name: `file_exists` copies its view into a std::string, and
    // staying inside SSO keeps the measured tick allocation-free. The runner
    // starts in the repository root, where no such file exists; the name is
    // deliberately obscure so a working directory cannot stop the harness.
    suite.stop_path = "latency-stop";
    suite.state = exec::SuiteState::Running;
    suite.start_mono_ns = start;
    suite.dirty = false;

    exec_detail::RuntimeApp app{manifest.apps.front()};
    app.active_state = "Running";
    app.state = contracts::AppState::Restarting;
    app.next_restart_ns = start + 24ULL * 60ULL * 60ULL * 1'000'000'000ULL;
    suite.apps.push_back(std::move(app));

    return std::unique_ptr<SuiteTickBenchmark>(new SuiteTickBenchmark(std::move(impl)));
}

void SuiteTickBenchmark::tick(std::uint64_t now_ns) noexcept {
    exec_detail::supervisor_tick(impl_->suite, impl_->manifest, now_ns);
}

} // namespace nexigen::latency
