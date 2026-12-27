// nexigen::exec cold child-setup unit tests (change raise-aggregate-coverage,
// task 3.2). These functions normally run in the forked application child
// immediately before exec; testing them in-process covers the success and
// failure branches without relying on libgcov data from forked children.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

#include <sched.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/process/detail/child_setup.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/exec/control/start_options.hpp>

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

[[nodiscard]] std::string temp_dir() {
    static int counter = 0;
    ++counter;
    const std::string path = "/tmp/opencode/nexigen_child_setup_" +
                             std::to_string(static_cast<long long>(::getpid())) + "_" +
                             std::to_string(counter);
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path, error);
    return path;
}

void remove_tree(const std::string& path) {
    std::error_code error;
    std::filesystem::remove_all(path, error);
}

void test_verify_executable_trust() {
    const std::vector<std::string> absolute{"/bin/true"};
    const std::vector<std::string> relative{"true"};
    exec::StartOptions options{};

    NX_CHECK(exec::detail::verify_executable_trust(absolute, options).has_value());
    options.expected_executable_digest = std::string(64, '0');
    NX_CHECK(!exec::detail::verify_executable_trust(absolute, options).has_value());
    NX_CHECK(!exec::detail::verify_executable_trust(relative, options).has_value());

    const auto digest = core::integrity::sha256_file("/bin/true");
    NX_CHECK(digest.has_value());
    if (digest.has_value()) {
        options.expected_executable_digest = *digest;
        NX_CHECK(exec::detail::verify_executable_trust(absolute, options).has_value());
    }
}

void test_prepare_working_directory() {
    exec::StartOptions options{};
    NX_CHECK(exec::detail::prepare_working_directory(options).has_value());
    const std::string root = temp_dir();
    const std::string dir = root + "/created";
    options.working_dir = dir;
    NX_CHECK(exec::detail::prepare_working_directory(options).has_value());
    NX_CHECK(std::filesystem::is_directory(dir));
    options.working_dir = "/proc/nexigen-no-working-dir";
    NX_CHECK(!exec::detail::prepare_working_directory(options).has_value());
    remove_tree(root);
}

void test_cpu_mask_above_63() {
    nexigen::runtime::CpuSet cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
    NX_CHECK(cpus.add(64U).has_value());
    cpu_set_t mask;
    CPU_ZERO(&mask);
    nexigen::runtime::thread_management_detail::fill_native_cpu_set(cpus, mask);
    NX_CHECK(CPU_ISSET(0, &mask));
    // @scenario exec/process-supervision#CPUs above 63 reach the child unchanged
    NX_CHECK(CPU_ISSET(64, &mask));
    NX_CHECK(CPU_COUNT(&mask) == 2);
}

void test_child_cgroup() {
    exec::StartOptions options{};
    NX_CHECK(exec::detail::apply_child_cgroup(options) == 0);
    options.cgroup_path = "/nonexistent/nexigen-cgroup";
    NX_CHECK(exec::detail::apply_child_cgroup(options) == 11);

    const std::string dir = temp_dir();
    {
        std::ofstream file(dir + "/cgroup.procs", std::ios::binary);
        file << "x";
    }
    options.cgroup_path = dir;
    NX_CHECK(exec::detail::apply_child_cgroup(options) == 0);
    remove_tree(dir);
}

void test_child_capabilities() {
    exec::StartOptions options{};
    options.allow_rt_priority = true;
    NX_CHECK(exec::detail::apply_child_capabilities(options) == 0);
    options.allow_rt_priority = false;
    // A non-root test process skips the bounding-set drop; a root run either
    // drops the capability or reports the documented setup failure.
    const int result = exec::detail::apply_child_capabilities(options);
    if (::geteuid() != 0) {
        NX_CHECK(result == 0);
    } else {
        NX_CHECK(result == 0 || result == 12);
    }
}

void test_child_credentials() {
    exec::StartOptions options{};
    NX_CHECK(exec::detail::apply_child_credentials(options) == 0);

    options.uid = ::getuid();
    options.gid = ::getgid();
    NX_CHECK(exec::detail::apply_child_credentials(options) == 0);

    if (::geteuid() != 0) {
        exec::StartOptions invalid_gid{};
        invalid_gid.uid = ::getuid();
        invalid_gid.gid = std::numeric_limits<std::uint32_t>::max();
        NX_CHECK(exec::detail::apply_child_credentials(invalid_gid) == 8);

        exec::StartOptions invalid_uid{};
        invalid_uid.uid = std::numeric_limits<std::uint32_t>::max() - 1U;
        invalid_uid.gid = ::getgid();
        NX_CHECK(exec::detail::apply_child_credentials(invalid_uid) == 9);
    }
}

void test_child_resources() {
    exec::StartOptions options{};
    NX_CHECK(exec::detail::apply_child_resources(options) == 0);

    options.working_dir = "/proc/nexigen-no-working-dir";
    NX_CHECK(exec::detail::apply_child_resources(options) == 5);

    const std::string dir = temp_dir();
    const auto previous = std::filesystem::current_path();
    options.working_dir = dir;
    NX_CHECK(exec::detail::apply_child_resources(options) == 0);
    std::filesystem::current_path(previous);

    rlimit current{};
    if (::getrlimit(RLIMIT_AS, &current) == 0) {
        options.working_dir.clear();
        options.memory_limit_bytes = static_cast<std::uint64_t>(current.rlim_cur);
        NX_CHECK(exec::detail::apply_child_resources(options) == 0);
    }
    remove_tree(dir);
}

void test_privileged_setup() {
    exec::StartOptions options{};
    NX_CHECK(exec::detail::apply_child_privileged_setup(options) == 0);

    options.cgroup_path = "/nonexistent/nexigen-cgroup";
    NX_CHECK(exec::detail::apply_child_privileged_setup(options) ==
             exec::detail::kChildSetupCgroupAccountingDegraded);
    options.cgroup_required = true;
    NX_CHECK(exec::detail::apply_child_privileged_setup(options) ==
             exec::detail::kChildSetupCgroupFailed);

    const std::string dir = temp_dir();
    {
        std::ofstream file(dir + "/cgroup.procs", std::ios::binary);
        file << "x";
    }
    exec::StartOptions composed{};
    composed.cgroup_path = dir;
    composed.allow_rt_priority = true;
    NX_CHECK(exec::detail::apply_child_privileged_setup(composed) == 0);

    if (::geteuid() != 0) {
        composed.uid = ::getuid();
        composed.gid = std::numeric_limits<std::uint32_t>::max();
        NX_CHECK(exec::detail::apply_child_privileged_setup(composed) == 8);
    }
    remove_tree(dir);
}

} // namespace

int main() {
    test_verify_executable_trust();
    test_prepare_working_directory();
    test_cpu_mask_above_63();
    test_child_cgroup();
    test_child_capabilities();
    test_child_credentials();
    test_child_resources();
    test_privileged_setup();
    std::printf("child_setup: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
