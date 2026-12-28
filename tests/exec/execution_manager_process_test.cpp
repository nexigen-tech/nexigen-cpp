#include "execution_manager_test_support.hpp"

void test_execution_manager_session_isolation() {
    const std::string root = unique_dir("session");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "exec sleep 60"};

    exec::ExecutionManager execution_manager;
    int report_pipe[2]{-1, -1};
    NX_CHECK(::pipe(report_pipe) == 0);

    const pid_t launcher = ::fork();
    NX_CHECK(launcher >= 0);
    if (launcher == 0) {
        // Run `start` from a disposable session, then wait to be killed.
        static_cast<void>(::close(report_pipe[0]));
        static_cast<void>(::setsid());
        exec::ExecutionManager launcher_runner;
        const bool ok = launcher_runner.start(identity, k_test_app, command, 0).has_value();
        const char report = ok ? 1 : 0;
        const ssize_t written = ::write(report_pipe[1], &report, sizeof(report));
        static_cast<void>(written);
        static_cast<void>(::close(report_pipe[1]));
        if (!ok) {
            _exit(1);
        }
        for (;;) {
            ::pause();
        }
    }

    static_cast<void>(::close(report_pipe[1]));
    char report = 0;
    const ssize_t received = ::read(report_pipe[0], &report, sizeof(report));
    static_cast<void>(received);
    static_cast<void>(::close(report_pipe[0]));

    NX_CHECK(report == 1);
    if (report == 1) {
        // Kill the whole session that performed the start.
        NX_CHECK(::kill(-launcher, SIGKILL) == 0);
        int launcher_status = 0;
        while (::waitpid(launcher, &launcher_status, 0) < 0 && errno == EINTR) {}

        std::string state;
        NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
        // clang-format off
        // @scenario exec/process-supervision#Killing the execution_manager session does not reach the child
        // clang-format on
        NX_CHECK(state == "running");

        const exec::ResourceMetadata metadata = read_resource(identity.instance_dir);
        NX_CHECK(metadata.pid > 0);
        NX_CHECK(::kill(static_cast<pid_t>(metadata.pid), 0) == 0);

        NX_CHECK(execution_manager.stop(identity.instance_dir, 0).has_value());
    } else {
        int launcher_status = 0;
        while (::waitpid(launcher, &launcher_status, 0) < 0 && errno == EINTR) {}
    }

    reap_supervisors();
    remove_tree(root);
}

// --- Idle timeout ---
void test_idle_timeout() {
    const std::string root = unique_dir("timeout");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 2);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    // @scenario exec/process-supervision#Timeout stops the child
    NX_CHECK(wait_until(
        [&] {
            struct stat status{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
        },
        10000));

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state == "stopped");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGTERM);

    reap_supervisors();
    remove_tree(root);
}

// --- SIGKILL after an unresponsive grace period ---
void test_sigkill_after_grace() {
    const std::string root = unique_dir("sigkill");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "trap '' TERM; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    const exec::ResourceMetadata metadata = read_resource(identity.instance_dir);
    NX_CHECK(metadata.pid > 0);

    // Wait for the shell to install the ignored-SIGTERM disposition.
    NX_CHECK(wait_until([&] { return sigterm_ignored(static_cast<std::uint32_t>(metadata.pid)); },
                        5000));

    // @scenario exec/process-supervision#SIGKILL terminates an unresponsive child
    const core::Status stopped = execution_manager.stop(identity.instance_dir, 0);
    NX_CHECK(stopped.has_value());

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/instance-lifecycle#exit.json records a signal kill
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGKILL);
    NX_CHECK(!exit_metadata.exit_code.has_value());

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state == "stopped");

    reap_supervisors();
    remove_tree(root);
}

// --- Idle timeout escalates to SIGKILL for a TERM-ignoring child ---
void test_idle_timeout_sigkill() {
    const std::string root = unique_dir("timeout-kill");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "trap '' TERM; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 1);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    NX_CHECK(wait_until(
        [&] {
            struct stat status{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
        },
        15000));

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/process-supervision#Deadline expires and forces termination
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGKILL);
    NX_CHECK(!exit_metadata.exit_code.has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Error and unknown paths ---
// --- Start options validation and the suite-style settings path ---
void test_start_options() {
    const std::string root = unique_dir("options");
    const std::string artifacts = unique_dir("options_artifacts");
    const std::string settings = unique_dir("options_settings");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    std::filesystem::create_directories(settings, error);
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/true"};
    exec::ExecutionManager execution_manager;

    auto invalid = [&](const exec::StartOptions& options) {
        return failed_with(execution_manager.start(identity, k_test_app, command, 0, options),
                           core::ErrorCode::InvalidArgument);
    };

    exec::StartOptions bad;
    bad.artifact_dir = "relative/artifacts";
    NX_CHECK(invalid(bad));
    bad = {};
    bad.artifact_dir = "/" + std::string(600, 'a');
    NX_CHECK(invalid(bad));
    bad = {};
    bad.settings_dir = "relative";
    NX_CHECK(invalid(bad));
    bad = {};
    bad.settings_dir = "relative";
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{"", "value"}};
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{"A=B", "value"}};
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{std::string("A\0B", 3), "value"}};
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{"KEY", std::string("value\0split", 12)}};
    // NUL inside an env VALUE is rejected like keys/suite manifests
    // (spec process-supervision "Supervisor environment rejects NUL in
    // values"; analysis #14 CLI-path parity).
    // @scenario exec/process-supervision#NUL byte in an environment value is rejected before fork
    NX_CHECK(invalid(bad));
    bad = {};
    static_cast<void>(bad.cpus.add(1023));
    // @scenario exec/process-supervision#Invalid CPU index is rejected before fork
    NX_CHECK(invalid(bad));
    if (const auto cpu = first_allowed_cpu(); cpu.has_value()) {
        bad = {};
        static_cast<void>(bad.cpus.add(1023));
        NX_CHECK(invalid(bad));
    }

    // Privilege-drop validation: uid/gid zero and gid without uid are refused.
    bad = {};
    bad.uid = 0U;
    NX_CHECK(invalid(bad));
    bad = {};
    bad.gid = 0U;
    NX_CHECK(invalid(bad));
    bad = {};
    bad.gid = 12345U;
    NX_CHECK(invalid(bad));

    // An executable digest mismatch is a security failure, not InvalidArgument.
    bad = {};
    bad.expected_executable_digest = std::string(64, '0');
    // @scenario exec/process-supervision#Trust gate runs before the fork
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SecurityError));
    NX_CHECK(!std::filesystem::exists(identity.instance_dir));
    {
        int orphan_status = 0;
        errno = 0;
        NX_CHECK(::waitpid(-1, &orphan_status, WNOHANG) <= 0);
    }
    // A missing cgroup and an impossible working directory fail the start.
    bad = {};
    bad.cgroup_path = "/nonexistent/nexigen-cgroup";
    bad.cgroup_required = true;
    // @scenario exec/process-supervision#Setup failures still fail the start before exec
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SystemError));
    NX_CHECK(!std::filesystem::exists(identity.instance_dir + "/resource.json"));
    bad = {};
    bad.working_dir = "/proc/nexigen-no-working-dir";
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SystemError));

    // A read-only artifact directory passes layout creation but fails when the
    // child log files are opened.
    const std::string read_only = unique_dir("options_read_only");
    std::filesystem::create_directories(read_only, error);
    std::filesystem::permissions(
        read_only, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace, error);
    bad = {};
    bad.artifact_dir = read_only;
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SystemError));
    std::filesystem::permissions(read_only, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, error);

    // An over-long instance directory is rejected before the layout is built.
    app::RunIdentity long_identity = identity;
    long_identity.instance_dir = "/" + std::string(600, 'b');
    NX_CHECK(failed_with(execution_manager.start(long_identity, k_test_app, command, 0),
                         core::ErrorCode::InvalidArgument));

    exec::StartOptions options;
    options.artifact_dir = artifacts;
    options.settings_dir = settings;
    options.settings_dir = settings;
    options.log_level = core::LogLevel::Warning;
    options.env = {{"NEXIGEN_TEST_OPTION", "yes"}};
    if (const auto cpu = first_allowed_cpu(); cpu.has_value()) {
        options.cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL << *cpu);
    }
    NX_CHECK(!options.to_string().empty());
    const std::vector<std::string> child_command{
        "/bin/sh", "-c", "echo \"option=$NEXIGEN_TEST_OPTION\"; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, child_command, 0, options).has_value());
    // @scenario exec/process-supervision#Environment entries are visible to the child
    NX_CHECK(wait_until(
        [&] { return contains(read_text(artifacts + "/stdout.log"), "option=yes"); }, 3000));
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
        struct stat status_info{};
        NX_CHECK(::stat((identity.instance_dir + "/settings/" + name).c_str(), &status_info) == 0);
    }

    reap_supervisors();
    remove_tree(root);
    remove_tree(artifacts);
    remove_tree(settings);
}

void test_start_argv_without_snapshot_fields() {
    const std::string root = unique_dir("argv_default");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const app::RunIdentity identity = identity_for(root);
    exec::ExecutionManager manager;
    const std::vector<std::string> command{"/bin/sh", "-c", "printf 'ARG=%s\\n' \"$@\"", "sh"};
    NX_CHECK(manager.start(identity, k_test_app, command, 0).has_value());
    NX_CHECK(wait_until(
        [&] {
            struct stat status_info{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status_info) == 0;
        },
        3000));
    const std::string output = read_text(identity.instance_dir + "/stdout.log");
    NX_CHECK(contains(output, "ARG=--app-name"));
    NX_CHECK(contains(output, "ARG=test_app"));
    NX_CHECK(!contains(output, "--settings"));
    reap_supervisors();
    remove_tree(root);
}

// --- P2 platform controls: digest, working folder, memory limit ---
void test_platform_controls_start() {
    // @scenario exec/trusted-executable#Empty input matches
    NX_CHECK(core::integrity::sha256_hex("") ==
             "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    // @scenario exec/trusted-executable#Known vector matches
    NX_CHECK(core::integrity::sha256_hex("abc") ==
             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    NX_CHECK(
        core::integrity::sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    const std::string root = unique_dir("p2_controls");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const app::RunIdentity identity = identity_for(root);
    const std::string working = root + "/work";
    exec::ExecutionManager execution_manager;

    exec::StartOptions options;
    options.working_dir = working;
    options.memory_limit_bytes = 128ULL * 1024ULL * 1024ULL;
    const std::vector<std::string> command{"/bin/sh", "-c",
                                           "pwd > cwd.txt; ulimit -v > limit.txt; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, command, 0, options).has_value());
    NX_CHECK(wait_until([&] { return std::filesystem::exists(working + "/cwd.txt"); }, 3000));
    // @scenario exec/resource-groups#Working folder is applied
    // @scenario exec/process-supervision#Working folder is applied before exec
    NX_CHECK(read_text(working + "/cwd.txt") == working + "\n");
    // @scenario exec/resource-groups#Memory limit is applied
    NX_CHECK(!read_text(working + "/limit.txt").empty());
    NX_CHECK(read_text(working + "/limit.txt").find("131072") != std::string::npos);
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());

    const auto digest = core::integrity::sha256_file("/bin/true");
    NX_CHECK(digest.has_value());
    const std::string trusted_root = unique_dir("p2_trusted_ok");
    std::filesystem::create_directories(trusted_root, error);
    const app::RunIdentity trusted_identity = identity_for(trusted_root);
    exec::StartOptions trusted;
    if (digest) {
        trusted.expected_executable_digest = *digest;
    }
    // @scenario exec/trusted-executable#Matching digest starts
    NX_CHECK(execution_manager.start(trusted_identity, k_test_app, {"/bin/true"}, 0, trusted)
                 .has_value());
    static_cast<void>(execution_manager.stop(trusted_identity.instance_dir, 2));

    const std::string refused_root = unique_dir("p2_trusted_refused");
    std::filesystem::create_directories(refused_root, error);
    const app::RunIdentity refused_identity = identity_for(refused_root);
    exec::StartOptions refused;
    refused.expected_executable_digest = std::string(64, '0');
    // @scenario exec/trusted-executable#Mismatch is refused
    // @scenario exec/process-supervision#Failed trust gate creates no layout
    NX_CHECK(failed_with(
        execution_manager.start(refused_identity, k_test_app, {"/bin/true"}, 0, refused),
        core::ErrorCode::SecurityError));
    NX_CHECK(!std::filesystem::exists(refused_identity.instance_dir));
    NX_CHECK(!std::filesystem::exists(refused_identity.instance_dir + "/resource.json"));
    NX_CHECK(!std::filesystem::exists(refused_identity.instance_dir + "/exit.json"));

    const std::string missing_root = unique_dir("p2_trusted_missing");
    std::filesystem::create_directories(missing_root, error);
    const app::RunIdentity missing_identity = identity_for(missing_root);
    exec::StartOptions missing;
    missing.expected_executable_digest = std::string(64, '0');
    // @scenario exec/trusted-executable#Missing executable is refused
    NX_CHECK(
        failed_with(execution_manager.start(missing_identity, k_test_app,
                                            {"/nonexistent/nexigen-trusted-missing"}, 0, missing),
                    core::ErrorCode::SecurityError));
    NX_CHECK(!std::filesystem::exists(missing_identity.instance_dir));
    NX_CHECK(!std::filesystem::exists(missing_identity.instance_dir + "/resource.json"));

    reap_supervisors();
    remove_tree(root);
    remove_tree(trusted_root);
    remove_tree(refused_root);
    remove_tree(missing_root);
}

// --- Stop and status edge conditions ---
void test_lifecycle_edges() {
    exec::ExecutionManager execution_manager;
    std::string state;

    NX_CHECK(failed_with(execution_manager.stop("", 0), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(execution_manager.status("", state), core::ErrorCode::InvalidArgument));

    const std::string root = unique_dir("edges");
    NX_CHECK(exec::create_instance_dir(root).has_value());

    // resource.json with a non-positive PID is rejected by stop and reported
    // as unknown by status.
    exec::ResourceMetadata invalid_resource{};
    invalid_resource.pid = 0;
    NX_CHECK(exec::write_resource_json(root, invalid_resource).has_value());
    NX_CHECK(failed_with(execution_manager.stop(root, 0), core::ErrorCode::InvalidArgument));
    NX_CHECK(execution_manager.status(root, state).has_value());
    NX_CHECK(state == "unknown");

    // A dead PID without exit.json becomes exited, and stop writes the
    // fallback completion record.
    exec::ResourceMetadata dead_resource{};
    dead_resource.pid = 999999;
    dead_resource.start_time_mono_ns = 1;
    NX_CHECK(exec::write_resource_json(root, dead_resource).has_value());
    NX_CHECK(execution_manager.status(root, state).has_value());
    NX_CHECK(state == "exited");
    NX_CHECK(execution_manager.stop(root, 0).has_value());
    const exec::ExitMetadata fallback = read_exit(root);
    NX_CHECK(fallback.terminated_by == exec::TerminatedBy::Unknown);

    // An exit record with a missing resource directory is a successful no-op.
    const std::string completed = unique_dir("edges_completed");
    NX_CHECK(exec::create_instance_dir(completed).has_value());
    exec::ExitMetadata exit_metadata{};
    exit_metadata.exit_code = 0;
    exit_metadata.terminated_by = exec::TerminatedBy::Self;
    NX_CHECK(exec::write_exit_json(completed, exit_metadata).has_value());
    NX_CHECK(execution_manager.stop(completed, 0).has_value());

    // A completed record whose process group is still alive is a conflict.
    const pid_t live_group = ::fork();
    if (live_group == 0) {
        static_cast<void>(::setpgid(0, 0));
        ::execl("/bin/sleep", "sleep", "60", nullptr);
        _exit(127);
    }
    NX_CHECK(live_group > 0);
    if (live_group > 0) {
        static_cast<void>(::setpgid(live_group, live_group));
        exec::ResourceMetadata alive{};
        alive.pid = static_cast<std::int32_t>(live_group);
        NX_CHECK(exec::write_resource_json(root, alive).has_value());
        NX_CHECK(exec::write_exit_json(root, exit_metadata).has_value());
        NX_CHECK(failed_with(execution_manager.stop(root, 0), core::ErrorCode::SystemError));
        static_cast<void>(::kill(-live_group, SIGKILL));
        int status = 0;
        static_cast<void>(::waitpid(live_group, &status, 0));
    }

    reap_supervisors();
    remove_tree(root);
    remove_tree(completed);
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
void test_fault_injection() {
    const std::string root = unique_dir("faults");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/true"};

    core::fault_injection::set_fault_hook(test_fault_hook);
    exec::ExecutionManager launcher;
    auto run_fault = [&](core::fault_injection::FaultPoint point) {
        g_fault_point = point;
        g_fault_enabled = true;
        const core::Status status = launcher.start(identity, k_test_app, command, 0);
        g_fault_enabled = false;
        return status;
    };

    NX_CHECK(failed_with(run_fault(core::fault_injection::FaultPoint::ExecutionManager_pipe2),
                         core::ErrorCode::SystemError));
    const std::size_t fds_before_fork = open_fd_count();
    NX_CHECK(failed_with(run_fault(core::fault_injection::FaultPoint::ExecutionManager_fork),
                         core::ErrorCode::SystemError));
    // @scenario exec/process-supervision#Failed fork closes all opened fds
    NX_CHECK(open_fd_count() == fds_before_fork);
    NX_CHECK(failed_with(run_fault(core::fault_injection::FaultPoint::ExecutionManager_open_null),
                         core::ErrorCode::SystemError));
    core::fault_injection::set_fault_hook(nullptr);

    reap_supervisors();
    remove_tree(root);
}
#endif

void test_error_paths() {
    exec::ExecutionManager execution_manager;

    std::string state;
    NX_CHECK(execution_manager.status("/tmp/opencode/nexigen_exec_missing", state).has_value());
    NX_CHECK(state == "unknown");

    const core::Status stop_missing =
        execution_manager.stop("/tmp/opencode/nexigen_exec_missing", 0);
    NX_CHECK(failed_with(stop_missing, core::ErrorCode::SystemError));

    // Empty command.
    const std::string root = unique_dir("errors");
    app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> empty_command;
    // @scenario exec/process-supervision#Empty command returns early
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, empty_command, 0),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(!std::filesystem::exists(root));

    // Empty identity cannot derive an instance directory.
    const app::RunIdentity empty_identity{};
    const std::vector<std::string> command{"/bin/true"};
    NX_CHECK(failed_with(execution_manager.start(empty_identity, "", command, 0),
                         core::ErrorCode::InvalidArgument));

    // Relative instance directory.
    app::RunIdentity relative = identity_for(root);
    relative.instance_dir = "relative/path";
    NX_CHECK(failed_with(execution_manager.start(relative, k_test_app, command, 0),
                         core::ErrorCode::InvalidArgument));

    // Unwritable parent.
    app::RunIdentity denied = identity_for(root);
    denied.instance_dir = "/proc/nexigen_exec_denied_" +
                          std::to_string(static_cast<long long>(::getpid())) + "/instance";
    NX_CHECK(failed_with(execution_manager.start(denied, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    // Identity derived from the three components when instance_dir is empty.
    app::RunIdentity derived{"run-2", root, "derived", ""};
    const core::Status derived_start = execution_manager.start(derived, k_test_app, command, 0);
    NX_CHECK(derived_start.has_value());
    if (derived_start) {
        const std::string target = root + "/test_app/derived";
        NX_CHECK(execution_manager.status(target, state).has_value());
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((target + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(execution_manager.status(target, state).has_value());
        NX_CHECK(state == "exited");
    }

    // Trailing slashes are normalized before the layout is created.
    app::RunIdentity padded = identity_for(root);
    padded.instance_dir = root + "/test_app/instance-padded///";
    NX_CHECK(execution_manager.start(padded, k_test_app, command, 0).has_value());

    // An instance directory beyond the path budget is rejected.
    app::RunIdentity too_long = identity_for(root);
    too_long.instance_dir = "/" + std::string(600, 'x');
    NX_CHECK(failed_with(execution_manager.start(too_long, k_test_app, command, 0),
                         core::ErrorCode::InvalidArgument));

    const std::string task_root = unique_dir("errors_io");
    NX_CHECK(exec::create_instance_dir(task_root + "/test_app/instance-1").has_value());
    std::error_code io_error;
    std::filesystem::create_directories(task_root + "/test_app/instance-1/stdout.log", io_error);
    app::RunIdentity stdout_blocked{"run-1", task_root, "instance-1",
                                    task_root + "/test_app/instance-1"};
    NX_CHECK(failed_with(execution_manager.start(stdout_blocked, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    const std::string stderr_root = unique_dir("errors_io2");
    NX_CHECK(exec::create_instance_dir(stderr_root + "/test_app/instance-1").has_value());
    std::filesystem::create_directories(stderr_root + "/test_app/instance-1/stderr.log", io_error);
    app::RunIdentity stderr_blocked{"run-1", stderr_root, "instance-1",
                                    stderr_root + "/test_app/instance-1"};
    NX_CHECK(failed_with(execution_manager.start(stderr_blocked, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    // Each generated settings file is written in turn; blocking any one with a
    // directory fails the preparation phase.
    for (const char* name : {"logging.json", "metrics.json", "tracing.json"}) {
        const std::string settings_root = unique_dir(std::string("errors_settings_") + name);
        NX_CHECK(exec::create_instance_dir(settings_root + "/test_app/instance-1").has_value());
        std::filesystem::create_directories(settings_root + "/test_app/instance-1/settings/" + name,
                                            io_error);
        app::RunIdentity blocked{"run-1", settings_root, "instance-1",
                                 settings_root + "/test_app/instance-1"};
        NX_CHECK(failed_with(execution_manager.start(blocked, k_test_app, command, 0),
                             core::ErrorCode::SystemError));
        remove_tree(settings_root);
    }

    // A stream file that cannot be created fails the preparation phase.
    const std::string stream_root = unique_dir("errors_stream");
    NX_CHECK(exec::create_instance_dir(stream_root + "/test_app/instance-1").has_value());
    std::filesystem::create_directories(stream_root + "/test_app/instance-1/app.jsonl", io_error);
    app::RunIdentity stream_blocked{"run-1", stream_root, "instance-1",
                                    stream_root + "/test_app/instance-1"};
    NX_CHECK(failed_with(execution_manager.start(stream_blocked, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    reap_supervisors();
    remove_tree(root);
    remove_tree(task_root);
    remove_tree(stderr_root);
    remove_tree(stream_root);
}
