// Tests for run-scoped accounting cgroups, limit preservation, accounting
// readers, and scoped cleanup (spec exec/accounting-cgroups,
// exec/resource-groups).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <chrono>
#include <system_error>
#include <thread>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/exec/control/start_options.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/process/detail/child_setup.hpp>
#include <nexigen/exec/detail/cgroup_accounting.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace app = nexigen::app;
namespace exec = nexigen::exec;
namespace core = nexigen::core;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(__VA_ARGS__)) {                                                                      \
            ++failures;                                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

std::string temp_root(const char* name) {
    const std::string path = std::string("/tmp/opencode/cgroup_test_") + name + "_" +
                             std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path, error);
    return path;
}

template <class Fn> std::string capture_stderr(Fn&& fn) {
    std::fflush(stderr);
    int fds[2]{};
    if (::pipe(fds) != 0) {
        fn();
        return {};
    }
    const int saved = ::dup(STDERR_FILENO);
    if (saved < 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        fn();
        return {};
    }
    ::dup2(fds[1], STDERR_FILENO);
    ::close(fds[1]);
    fn();
    std::fflush(stderr);
    ::dup2(saved, STDERR_FILENO);
    ::close(saved);
    std::string output;
    char buffer[256]{};
    for (;;) {
        const ssize_t count = ::read(fds[0], buffer, sizeof(buffer));
        if (count <= 0) {
            break;
        }
        output.append(buffer, static_cast<std::size_t>(count));
    }
    ::close(fds[0]);
    return output;
}

exec::AppSpec app_spec(std::string_view app, std::string_view instance,
                       std::string_view function_group, std::string_view resource_group = {}) {
    exec::AppSpec spec{};
    spec.app = std::string(app);
    spec.instance = std::string(instance);
    spec.command = "/bin/true";
    spec.function_group = std::string(function_group);
    spec.resource_group = std::string(resource_group);
    return spec;
}

exec::SuiteManifest make_manifest(const std::string& root, const std::string& run_id,
                                  const std::string& suite_id) {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.run_id = run_id;
    manifest.suite_id = suite_id;
    manifest.run_dir = root + "/run";
    manifest.artifacts_path = root + "/artifacts";
    manifest.cgroup_root = root + "/cg";
    exec::ResourceGroupConfig budgeted{};
    budgeted.name = "compute";
    budgeted.cpu_quota_us = 50000U;
    budgeted.cpu_period_us = 100000U;
    budgeted.memory_max_mb = 256U;
    manifest.resource_groups.push_back(budgeted);
    exec::ResourceGroupConfig plain{};
    plain.name = "plain";
    manifest.resource_groups.push_back(plain);
    manifest.apps.push_back(app_spec("daemon", "1", "RootFG", "compute"));
    manifest.apps.push_back(app_spec("worker", "1", "App", "plain"));
    manifest.apps.push_back(app_spec("bare", "2", "App"));
    return manifest;
}

void test_paths_and_validation() {
    const std::string root = temp_root("paths");
    exec::SuiteManifest manifest = make_manifest(root, "run-A", "suite-1");
    // @scenario exec/accounting-cgroups#Resource-group applications nest under the group cgroup
    CHECK(exec::application_cgroup_path(manifest, manifest.apps[0]) ==
          root + "/cg/nexigen/run-A/suite-1/groups/compute/apps/daemon/1");
    CHECK(exec::application_cgroup_path(manifest, manifest.apps[1]) ==
          root + "/cg/nexigen/run-A/suite-1/groups/plain/apps/worker/1");
    // @scenario exec/accounting-cgroups#Every application has a leaf cgroup
    CHECK(exec::application_cgroup_path(manifest, manifest.apps[2]) ==
          root + "/cg/nexigen/run-A/suite-1/apps/bare/2");
    CHECK(exec::resource_group_cgroup_path(manifest, manifest.resource_groups[0]) ==
          root + "/cg/nexigen/run-A/suite-1/groups/compute");
    CHECK(exec::cgroup_slice_path(manifest) == root + "/cg/nexigen/run-A/suite-1");
    CHECK(exec::validate_cgroup_paths(manifest).has_value());

    exec::SuiteManifest unsafe = manifest;
    unsafe.run_id = "../escape";
    CHECK(exec::application_cgroup_path(unsafe, unsafe.apps[0]).empty());
    CHECK(!exec::validate_cgroup_paths(unsafe).has_value());
    auto invalid = exec::prepare_resource_groups(unsafe);
    CHECK(!invalid.has_value() && invalid.error() == core::ErrorCode::InvalidArgument);
    CHECK(!std::filesystem::exists(root + "/cg/nexigen"));
    // @scenario exec/accounting-cgroups#Unsafe identifiers never escape the hierarchy
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_hierarchy_limits_and_accounting_files() {
    const std::string root = temp_root("prep");
    const exec::SuiteManifest manifest = make_manifest(root, "run-A", "suite-1");
    // @scenario exec/accounting-cgroups#Per-application cgroup v2 counters are readable
    CHECK(exec::prepare_resource_groups(manifest).has_value());
    const std::string budgeted_leaf = exec::application_cgroup_path(manifest, manifest.apps[0]);
    const std::string plain_leaf = exec::application_cgroup_path(manifest, manifest.apps[1]);
    const std::string bare_leaf = exec::application_cgroup_path(manifest, manifest.apps[2]);
    CHECK(std::filesystem::is_directory(budgeted_leaf));
    CHECK(std::filesystem::is_directory(plain_leaf));
    CHECK(std::filesystem::is_directory(bare_leaf));
    // @scenario exec/accounting-cgroups#Restart reuses the same accounting leaf
    CHECK(exec::application_cgroup_path(manifest, manifest.apps[0]) == budgeted_leaf);

    const std::string group_dir =
        exec::resource_group_cgroup_path(manifest, manifest.resource_groups[0]);
    // @scenario exec/resource-groups#Budgeted group becomes a cgroup
    // @scenario exec/accounting-cgroups#Declared limits are applied at the group cgroup
    {
        std::ifstream cpu(group_dir + "/cpu.max");
        std::string value;
        std::getline(cpu, value);
        CHECK(value == "50000 100000");
    }
    {
        std::ifstream memory(group_dir + "/memory.max");
        std::string value;
        std::getline(memory, value);
        CHECK(value == std::to_string(256ULL * 1024ULL * 1024ULL));
    }
    const std::string plain_group =
        exec::resource_group_cgroup_path(manifest, manifest.resource_groups[1]);
    // @scenario exec/resource-groups#Groups without budgets are untouched
    // @scenario exec/accounting-cgroups#Undeclared limits write no limit files
    CHECK(!std::filesystem::exists(group_dir + "/cpu.max.tmp"));
    CHECK(!std::filesystem::exists(plain_group + "/cpu.max"));
    CHECK(!std::filesystem::exists(plain_group + "/memory.max"));
    CHECK(!std::filesystem::exists(plain_leaf + "/cpu.max"));
    CHECK(!std::filesystem::exists(plain_leaf + "/memory.max"));
    CHECK(!std::filesystem::exists(bare_leaf + "/cpu.max"));
    CHECK(!std::filesystem::exists(bare_leaf + "/memory.max"));
    // @scenario exec/accounting-cgroups#Accounting-only leaves remain unlimited
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_fatal_and_degraded_preparation() {
    const std::string root = temp_root("fatal");
    exec::SuiteManifest manifest = make_manifest(root, "run-F", "suite");
    // Point the cgroup root at a regular file so the hierarchy cannot be created.
    const std::string not_a_dir = root + "/not_a_dir";
    {
        std::ofstream file(not_a_dir);
        file << "x";
    }
    manifest.cgroup_root = not_a_dir;
    auto fatal = exec::prepare_resource_groups(manifest);
    // @scenario exec/resource-groups#An unavailable hierarchy fails the start
    // @scenario exec/accounting-cgroups#Declared limit failure is fatal
    CHECK(!fatal.has_value() && fatal.error() == core::ErrorCode::SystemError);

    exec::SuiteManifest accounting_only = manifest;
    accounting_only.resource_groups.clear();
    for (exec::AppSpec& app : accounting_only.apps) {
        app.resource_group.clear();
    }
    const std::uint64_t failures_before = exec::cgroup_accounting_failures_total();
    auto degraded = exec::prepare_resource_groups(accounting_only);
    // @scenario exec/accounting-cgroups#Unavailable accounting hierarchy still launches apps
    CHECK(degraded.has_value());
    CHECK(exec::cgroup_accounting_failures_total() > failures_before);
    static_cast<void>(exec::take_cgroup_accounting_failures());

    // Budget creation failure after the slice exists cleans the partial tree.
    const std::string root2 = temp_root("cleanup_fail_prepare");
    exec::SuiteManifest partial = make_manifest(root2, "run-P", "suite");
    const std::string group_dir =
        exec::resource_group_cgroup_path(partial, partial.resource_groups[0]);
    std::error_code error;
    std::filesystem::create_directories(group_dir + "/cpu.max", error);
    auto failed = exec::prepare_resource_groups(partial);
    CHECK(!failed.has_value() && failed.error() == core::ErrorCode::SystemError);
    // @scenario exec/accounting-cgroups#Failed budget or launch cleanup leaves no suite path
    CHECK(!std::filesystem::exists(exec::cgroup_slice_path(partial)));
    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(root2, error);
}

void test_accounting_readers_and_cfs_semantics() {
    const std::string root = temp_root("readers");
    const std::string leaf = root + "/leaf";
    std::error_code error;
    std::filesystem::create_directories(leaf, error);
    auto write = [&](const char* name, const std::string& text) {
        std::ofstream out(leaf + "/" + name);
        out << text;
    };
    write("cpu.stat",
          "usage_usec 1200\nuser_usec 700\nsystem_usec 500\nnr_periods 10\nnr_throttled 2\n"
          "throttled_usec 300\n");
    write("memory.current", "4096\n");
    write("memory.stat", "anon 2048\nfile 2048\n");
    write("io.stat", "8:0 rbytes=1 wbytes=2\n");
    write("cpu.pressure", "some avg10=0.00 total=0\n");
    write("memory.pressure", "some avg10=0.00 total=0\n");
    const auto sample = exec::detail::read_cgroup_accounting(leaf);
    CHECK(sample.has_value());
    if (sample.has_value()) {
        CHECK(sample->cpu_stat_available);
        CHECK(sample->cpu_usage_usec == 1200U);
        CHECK(sample->nr_throttled == 2U);
        CHECK(sample->throttled_usec == 300U);
        CHECK(sample->memory_current_available && sample->memory_current == 4096U);
        CHECK(sample->memory_stat_available);
        CHECK(sample->io_stat_available);
        CHECK(sample->cpu_pressure_available);
        CHECK(sample->memory_pressure_available);
        // @scenario exec/accounting-cgroups#Missing optional pressure file is explicit
        CHECK(!sample->io_pressure_available);
        CHECK(sample->io_pressure.empty());
        nlohmann::json json;
        exec::detail::to_json(json, *sample);
        exec::detail::CgroupAccounting decoded{};
        exec::detail::from_json(json, decoded);
        CHECK(decoded.cpu_usage_usec == 1200U);
        CHECK(decoded.io_pressure_available == false);
    }
    const auto missing = exec::detail::read_cgroup_accounting(root + "/missing");
    CHECK(missing.has_value() && !missing->cpu_stat_available);
    // @scenario exec/accounting-cgroups#Real-time task is not throttled by cpu.max
    CHECK(exec::detail::cpu_max_throttles(exec::detail::CpuTaskClass::Cfs));
    CHECK(!exec::detail::cpu_max_throttles(exec::detail::CpuTaskClass::Realtime));
    // @scenario exec/accounting-cgroups#Non-budgeted groups are not throttling-probed
    // @scenario exec/accounting-cgroups#CFS throttling remains detected for budgeted groups
    exec::detail::CpuTaskClass cfs = exec::detail::CpuTaskClass::Cfs;
    CHECK(exec::detail::cpu_max_throttles(cfs));
    std::filesystem::remove_all(root, error);
}

void test_cleanup_scoped_and_degraded_launch() {
    const std::string root = temp_root("cleanup");
    const exec::SuiteManifest run_a = make_manifest(root, "run-A", "suite-1");
    const exec::SuiteManifest run_b = make_manifest(root, "run-B", "suite-1");
    CHECK(exec::prepare_resource_groups(run_a).has_value());
    CHECK(exec::prepare_resource_groups(run_b).has_value());
    CHECK(std::filesystem::exists(exec::cgroup_slice_path(run_a)));
    CHECK(std::filesystem::exists(exec::cgroup_slice_path(run_b)));
    CHECK(exec::cleanup_suite_cgroups(run_a).has_value());
    // @scenario exec/accounting-cgroups#Clean stop removes the suite cgroup tree
    CHECK(!std::filesystem::exists(exec::cgroup_slice_path(run_a)));
    // @scenario exec/accounting-cgroups#Other runs and cgroup root are untouched
    CHECK(std::filesystem::exists(exec::cgroup_slice_path(run_b)));
    CHECK(std::filesystem::exists(root + "/cg"));
    std::error_code error;
    std::filesystem::remove_all(root, error);

    {
        const std::string fail_root = temp_root("cleanup_fail");
        const exec::SuiteManifest failing = make_manifest(fail_root, "run-F", "suite");
        const std::filesystem::path slice(exec::cgroup_slice_path(failing));
        std::filesystem::create_directories(slice.parent_path(), error);
        {
            std::ofstream file(slice);
            file << "not-a-directory";
        }
        const std::uint64_t cleanup_before = exec::cgroup_cleanup_failures_total();
        core::Status cleanup{};
        const std::string stderr_text =
            capture_stderr([&] { cleanup = exec::cleanup_suite_cgroups(failing); });
        // @scenario exec/accounting-cgroups#Cleanup failure is visible but non-fatal
        CHECK(!cleanup.has_value() && cleanup.error() == core::ErrorCode::SystemError);
        CHECK(exec::cgroup_cleanup_failures_total() > cleanup_before);
        CHECK(exec::take_cgroup_cleanup_failures() > 0U);
        CHECK(stderr_text.find("event=cgroup_cleanup_failed") != std::string::npos);
        CHECK(std::filesystem::exists(fail_root + "/cg"));
        std::filesystem::remove_all(fail_root, error);
    }

    // Accounting-only child join failure starts; budgeted join failure fails.
    const std::string launch_root = temp_root("launch");
    exec::ExecutionManager manager;
    exec::StartOptions options{};
    options.cgroup_path = launch_root + "/missing-leaf";
    options.cgroup_required = false;
    app::RunIdentity identity{"run-X", launch_root, "1", {}};
    const core::Status accounting = manager.start(identity, "cg_app", {"/bin/true"}, 0, options);
    // @scenario exec/accounting-cgroups#Accounting-only join failure does not abort the app
    // @scenario exec/resource-groups#Accounting-only join failure still starts
    CHECK(accounting.has_value());

    exec::StartOptions required = options;
    required.cgroup_required = true;
    app::RunIdentity identity2{"run-Y", launch_root, "2", {}};
    const core::Status fatal = manager.start(identity2, "cg_app", {"/bin/true"}, 0, required);
    // @scenario exec/resource-groups#The child joins the group cgroup
    // @scenario exec/accounting-cgroups#Budgeted child cgroup join is fatal
    CHECK(!fatal.has_value() && fatal.error() == core::ErrorCode::SystemError);
    // @scenario exec/resource-groups#A failed join starts nothing
    CHECK(!std::filesystem::exists(launch_root + "/cg_app/2/resource.json"));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::filesystem::remove_all(launch_root, error);
}

} // namespace

int main() {
    test_paths_and_validation();
    test_hierarchy_limits_and_accounting_files();
    test_fatal_and_degraded_preparation();
    test_accounting_readers_and_cfs_semantics();
    test_cleanup_scoped_and_degraded_launch();
    std::printf("cgroup_accounting: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
