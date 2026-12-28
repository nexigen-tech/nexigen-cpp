#include "execution_manager_test_support.hpp"

void test_legacy_resource_anchor() {
    const std::string root = unique_dir("legacy_anchor");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "echo legacy; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    const auto document = exec::read_json_file(identity.instance_dir + "/resource.json");
    NX_CHECK(document.has_value());
    if (document) {
        nlohmann::json legacy = *document;
        legacy.erase("proc_start_ticks");
        NX_CHECK(
            exec::write_json_file(identity.instance_dir + "/resource.json", legacy).has_value());
    }
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "legacy"); },
        3000));

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Legacy resource.json without the anchor
    NX_CHECK(state == "running");
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);

    reap_supervisors();
    remove_tree(root);
}

// --- ECHILD during the SIGKILL leg records an unknown outcome ---
void test_echild_sigkill_unknown() {
    const std::string root = unique_dir("echild");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "trap '' TERM; exec sleep 60"};

    using SignalHandler = void (*)(int);
    const SignalHandler previous = ::signal(SIGCHLD, SIG_IGN);
    NX_CHECK(previous != SIG_ERR);

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 1);
    NX_CHECK(started.has_value());
    if (started) {
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            9000));
        const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
        // @scenario exec/process-supervision#ECHILD during the SIGKILL leg reports unknown
        NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Unknown);
        NX_CHECK(!exit_metadata.exit_code.has_value());
        NX_CHECK(!exit_metadata.signal.has_value());
    }

    ::signal(SIGCHLD, previous);
    reap_supervisors();
    remove_tree(root);
}

// --- A setrlimit(RLIMIT_AS) failure in the child fails the start ---
std::uint64_t read_vm_size_bytes() {
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmSize:", 0) == 0) {
            const unsigned long long kilobytes = std::strtoull(line.c_str() + 7, nullptr, 10);
            return static_cast<std::uint64_t>(kilobytes) * 1024ULL;
        }
    }
    return 0;
}

bool lower_memory_hard_limit(std::uint64_t& hard) {
    const std::uint64_t vm_bytes = read_vm_size_bytes();
    struct rlimit current{};
    if (vm_bytes == 0 || ::getrlimit(RLIMIT_AS, &current) != 0) {
        return false;
    }
    hard = current.rlim_max == RLIM_INFINITY ? vm_bytes + 256ULL * 1024ULL * 1024ULL
                                             : static_cast<std::uint64_t>(current.rlim_max);
    if (hard < vm_bytes + 16ULL * 1024ULL * 1024ULL ||
        hard > std::numeric_limits<std::uint64_t>::max() - (1ULL << 20)) {
        return false;
    }
    const rlimit limited{static_cast<rlim_t>(hard), static_cast<rlim_t>(hard)};
    return ::setrlimit(RLIMIT_AS, &limited) == 0;
}

bool run_memory_limit_trial(const std::string& root, std::uint64_t hard) {
    const std::string instance_root = root + "/mem";
    const app::RunIdentity identity{"run-mem", instance_root, "1", instance_root + "/mem_app/1"};
    exec::StartOptions options{};
    options.memory_limit_bytes = hard + (1ULL << 20);
    exec::ExecutionManager manager;
    const core::Status result = manager.start(identity, "mem_app", {"/bin/true"}, 0, options);
    return failed_with(result, core::ErrorCode::SystemError) &&
           !std::filesystem::exists(identity.instance_dir + "/resource.json");
}

void test_memory_limit_failure() {
    const std::string root = unique_dir("memory_fail");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    NX_CHECK(::chmod(root.c_str(), 0777) == 0);

    int report_pipe[2]{-1, -1};
    NX_CHECK(::pipe(report_pipe) == 0);
    const pid_t trial = ::fork();
    NX_CHECK(trial >= 0);
    if (trial == 0) {
        static_cast<void>(::close(report_pipe[0]));
        if (::geteuid() == 0 && (::setgid(65534U) != 0 || ::setuid(65534U) != 0)) {
            _exit(2);
        }
        std::uint64_t hard = 0;
        const bool ok = lower_memory_hard_limit(hard) && run_memory_limit_trial(root, hard);
        const char byte = ok ? 1 : 0;
        if (::write(report_pipe[1], &byte, sizeof(byte)) != 1) {
            _exit(3);
        }
        static_cast<void>(::close(report_pipe[1]));
        _exit(ok ? 0 : 1);
    }

    static_cast<void>(::close(report_pipe[1]));
    char byte = 0;
    const ssize_t received = ::read(report_pipe[0], &byte, sizeof(byte));
    static_cast<void>(::close(report_pipe[0]));
    int trial_status = 0;
    static_cast<void>(::waitpid(trial, &trial_status, 0));
    // @scenario exec/resource-groups#Limit failure is visible
    // @scenario exec/process-supervision#Memory limit failure fails the start
    NX_CHECK(received == 1 && byte == 1);
    NX_CHECK(WIFEXITED(trial_status) && WEXITSTATUS(trial_status) == 0);
    reap_supervisors();
    remove_tree(root);
}

// --- Non-root launch policy (exercised when the test runs as root) ---
void test_non_root_policy() {
    if (::geteuid() != 0) {
        std::printf("[non_root_policy] skipped (requires root)\n");
        return;
    }
    const std::string root = unique_dir("nonroot_policy");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::ExecutionManager execution_manager;

    const std::string drop_root = root + "/drop";
    const app::RunIdentity drop_identity{"run-nr", drop_root, "1", drop_root + "/drop_app/1"};
    exec::StartOptions policy{};
    policy.require_non_root = true;
    policy.uid = 65534U;
    policy.gid = 65534U;
    const core::Status started =
        execution_manager.start(drop_identity, "drop_app", {"/bin/sh", "-c", "id -u"}, 0, policy);
    // @scenario exec/process-supervision#An explicit uid satisfies the policy
    NX_CHECK(started.has_value());
    if (started) {
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((drop_identity.instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(contains(read_text(drop_identity.instance_dir + "/stdout.log"), "65534"));
    }

    const std::string refuse_root = root + "/refuse";
    const app::RunIdentity refuse_identity{"run-nr2", refuse_root, "1", refuse_root + "/refused/1"};
    exec::StartOptions refuse{};
    refuse.require_non_root = true;
    // @scenario exec/process-supervision#Root is refused under the policy
    NX_CHECK(
        failed_with(execution_manager.start(refuse_identity, "refused", {"/bin/true"}, 0, refuse),
                    core::ErrorCode::SecurityError));
    NX_CHECK(!std::filesystem::exists(refuse_identity.instance_dir + "/resource.json"));

    const std::string allow_root = root + "/allow";
    const app::RunIdentity allow_identity{"run-nr3", allow_root, "1", allow_root + "/allow_app/1"};
    exec::StartOptions allow{};
    const core::Status default_started =
        execution_manager.start(allow_identity, "allow_app", {"/bin/sh", "-c", "id -u"}, 0, allow);
    // @scenario exec/process-supervision#The policy is off by default
    NX_CHECK(!allow.require_non_root);
    NX_CHECK(default_started.has_value());
    if (default_started) {
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((allow_identity.instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(contains(read_text(allow_identity.instance_dir + "/stdout.log"), "0"));
    }

    reap_supervisors();
    remove_tree(root);
}

// --- Least privilege: the child drops to the configured user ---
void test_child_credentials() {
    const std::string root = unique_dir("credentials");
    const app::RunIdentity identity{"run-cr", root, "1", {}};
    const std::string marker = root + "/uid.txt";
    const std::vector<std::string> command{"/bin/sh", "-c", "id -u > " + marker};

    exec::ExecutionManager execution_manager;
    exec::StartOptions options{};
    options.uid = ::getuid();
    options.gid = ::getgid();

    // A setuid failure in the child fails the setup handshake and starts nothing.
    exec::StartOptions failed_drop{};
    failed_drop.uid = std::numeric_limits<std::uint32_t>::max();
    failed_drop.gid = ::getgid() != 0 ? ::getgid() : 65534U;
    const app::RunIdentity fail_identity{"run-cr-fail", root + "/faildrop", "1",
                                         root + "/faildrop/instance"};
    // @scenario exec/process-supervision#A failed drop starts nothing
    NX_CHECK(
        failed_with(execution_manager.start(fail_identity, "drop_app", command, 0, failed_drop),
                    core::ErrorCode::SystemError));
    NX_CHECK(!std::filesystem::exists(fail_identity.instance_dir + "/resource.json"));

    if (::getuid() == 0) {
        // UID 0 is rejected by validation; the drop path cannot be exercised.
        NX_CHECK(!execution_manager.start(identity, "cred_app", command, 0, options).has_value());
        reap_supervisors();
        remove_tree(root);
        return;
    }

    const core::Status started = execution_manager.start(identity, "cred_app", command, 0, options);
    NX_CHECK(started.has_value());
    if (started) {
        const std::string instance_dir = root + "/cred_app/1";
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        std::ifstream marker_in(marker);
        std::uint32_t observed = 0;
        marker_in >> observed;
        // @scenario exec/process-supervision#The child runs as the configured user
        NX_CHECK(observed == ::getuid());
    }

    // Explicit UID 0 is invalid before any process is created.
    options.uid = 0U;
    NX_CHECK(!execution_manager.start(identity, "cred_zero", command, 0, options).has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Resource budgets: the child joins its prepared cgroup ---
void test_cgroup_join() {
    const std::string root = unique_dir("cgroup_join");
    const std::string cgroup = root + "/cg";
    std::error_code error;
    std::filesystem::create_directories(cgroup, error);
    { std::ofstream procs(cgroup + "/cgroup.procs", std::ios::binary | std::ios::trunc); }

    const app::RunIdentity identity{"run-cg", root, "1", {}};
    const std::vector<std::string> command{"/bin/true"};
    exec::ExecutionManager execution_manager;
    exec::StartOptions options{};
    options.cgroup_path = cgroup;
    const core::Status started = execution_manager.start(identity, "cg_app", command, 0, options);
    NX_CHECK(started.has_value());
    if (started) {
        const std::string instance_dir = root + "/cg_app/1";
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        std::ifstream procs(cgroup + "/cgroup.procs");
        std::string value;
        std::getline(procs, value);
        NX_CHECK(value == "0");
    }

    reap_supervisors();
    remove_tree(root);
}

/// @brief Whether a `/proc/<pid>/status` text has a capability bit set.
[[nodiscard]] bool status_has_capability(const std::string& status_text, std::string_view field,
                                         unsigned bit) {
    const auto pos = status_text.find(field);
    if (pos == std::string::npos) {
        return false;
    }
    const auto start = status_text.find_first_not_of(" \t", pos + field.size());
    if (start == std::string::npos) {
        return false;
    }
    const auto end = status_text.find('\n', start);
    const std::string hex = status_text.substr(start, end - start);
    const unsigned long long value = std::strtoull(hex.c_str(), nullptr, 16);
    return ((value >> bit) & 1ULL) != 0ULL;
}

/// @brief Whether a `/proc/<pid>/status` text has CAP_SYS_NICE in CapBnd.
[[nodiscard]] bool cap_bnd_has_sys_nice(const std::string& status_text) {
    return status_has_capability(status_text, "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE));
}

/// @brief RT priority capability is opt-in; requires a privileged supervisor.
void test_rt_capability() {
    // Parser contract first: this runs in every environment.
    NX_CHECK(status_has_capability("CapBnd:\t000001ffffffffff\n",
                                   "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE)));
    NX_CHECK(!status_has_capability("CapBnd:\t0000000000000000\n",
                                    "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE)));
    NX_CHECK(
        !status_has_capability("Uid:\t1000\n", "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE)));

    if (::geteuid() != 0) {
        std::printf("[rt_capability] skipped (requires root)\n");
        return;
    }
    std::ifstream self("/proc/self/status");
    const std::string text((std::istreambuf_iterator<char>(self)),
                           std::istreambuf_iterator<char>());
    if (!cap_bnd_has_sys_nice(text) ||
        !status_has_capability(text, "CapEff:", static_cast<unsigned>(CAP_SETPCAP))) {
        // A privileged supervisor still needs CAP_SETPCAP for PR_CAPBSET_DROP;
        // without it the drop fails by design, so the scenario is not testable.
        std::printf("[rt_capability] skipped (needs CAP_SYS_NICE in CapBnd and "
                    "CAP_SETPCAP in CapEff)\n");
        return;
    }

    const std::string root = unique_dir("rt_cap");
    exec::ExecutionManager execution_manager;

    const auto bounding_after = [&](bool allow) {
        const std::string marker = root + (allow ? "/bnd_allow.txt" : "/bnd_drop.txt");
        const std::vector<std::string> command{"/bin/sh", "-c",
                                               "grep CapBnd /proc/self/status > " + marker};
        const app::RunIdentity identity{"run-rt", root, "1", {}};
        exec::StartOptions options{};
        options.allow_rt_priority = allow;
        NX_CHECK(execution_manager.start(identity, "rt_app", command, 0, options).has_value());
        const std::string instance_dir = root + "/rt_app/1";
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        std::ifstream in(marker);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    // @scenario exec/process-supervision#The default drops CAP_SYS_NICE
    NX_CHECK(!cap_bnd_has_sys_nice(bounding_after(false)));
    // @scenario exec/process-supervision#Opt-in keeps the capability
    NX_CHECK(cap_bnd_has_sys_nice(bounding_after(true)));
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    {
        // Force PR_CAPBSET_DROP to fail and prove the setup handshake reports a
        // failed start instead of launching the application unconfined.
        core::fault_injection::set_fault_hook(test_fault_hook);
        g_fault_point = core::fault_injection::FaultPoint::ExecutionManager_capability;
        g_fault_enabled = true;
        const std::string fail_root = unique_dir("rt_cap_fail");
        const app::RunIdentity fail_identity{"run-rt-fail", fail_root, "1", {}};
        exec::StartOptions fail_options{};
        const std::vector<std::string> fail_command{"/bin/true"};
        const core::Status failed =
            execution_manager.start(fail_identity, "rt_fail", fail_command, 0, fail_options);
        g_fault_enabled = false;
        core::fault_injection::set_fault_hook(nullptr);
        // @scenario exec/process-supervision#A failed capability drop starts nothing
        NX_CHECK(failed_with(failed, core::ErrorCode::SystemError));
        NX_CHECK(!std::filesystem::exists(fail_root + "/rt_fail/1/resource.json"));
        remove_tree(fail_root);
    }
#endif
    reap_supervisors();
    remove_tree(root);
}
