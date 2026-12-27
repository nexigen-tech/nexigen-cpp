#include "execution_manager_test_support.hpp"

void test_terminated_by() {
    for (const auto value : {exec::TerminatedBy::Self, exec::TerminatedBy::ExecutionManager,
                             exec::TerminatedBy::Unknown}) {
        const std::string_view text = exec::to_string(value);
        exec::TerminatedBy parsed = std::bit_cast<exec::TerminatedBy>(
            static_cast<std::underlying_type_t<exec::TerminatedBy>>(0xff));
        NX_CHECK(exec::from_string(text, parsed));
        NX_CHECK(parsed == value);
    }
    NX_CHECK(exec::to_string(std::bit_cast<exec::TerminatedBy>(
                 static_cast<std::underlying_type_t<exec::TerminatedBy>>(0x7f))) == "Unknown");

    nlohmann::json json;
    exec::to_json(json, exec::TerminatedBy::ExecutionManager);
    exec::TerminatedBy parsed = exec::TerminatedBy::Unknown;
    exec::from_json(json, parsed);
    NX_CHECK(parsed == exec::TerminatedBy::ExecutionManager);

    exec::from_json(nlohmann::json::array(), parsed);
    NX_CHECK(parsed == exec::TerminatedBy::ExecutionManager);

    NX_CHECK(std::format("{}", exec::TerminatedBy::Self) == "self");
}

// --- ResourceMetadata ---
void test_resource_metadata() {
    const app::RunIdentity identity{"run-1", "/runs/run-1", "instance-1",
                                    "/runs/run-1/app/instance-1"};
    exec::ResourceMetadata metadata =
        exec::ResourceMetadata::from_identity(identity, "app", 12345, 67890);
    metadata.proc_start_ticks = 123456ULL;

    NX_CHECK(metadata.run_id == "run-1");
    NX_CHECK(metadata.app_name == "app");
    NX_CHECK(metadata.instance_id == "instance-1");
    NX_CHECK(metadata.instance_dir == "/runs/run-1/app/instance-1");
    NX_CHECK(metadata.pid == 12345);
    NX_CHECK(metadata.ppid == 67890);
    NX_CHECK(metadata.version == "nexigen-cpp");
    NX_CHECK(metadata.start_time_rfc3339.size() == 30);
    NX_CHECK(metadata.start_time_rfc3339.back() == 'Z');
    NX_CHECK(metadata.start_time_mono_ns > 0ULL);

    nlohmann::json json;
    exec::to_json(json, metadata);
    NX_CHECK(json["ppid"] == 67890);

    // clang-format off
    // @scenario exec/instance-lifecycle#resource.json uses the same names as the telemetry-layout contract
    // clang-format on
    NX_CHECK(json["run_id"] == metadata.run_id);
    NX_CHECK(json["app_name"] == metadata.app_name);
    NX_CHECK(json["instance_id"] == metadata.instance_id);
    NX_CHECK(json["instance_dir"] == metadata.instance_dir);

    // @scenario exec/instance-lifecycle#proc_start_ticks is serializable round-trip
    NX_CHECK(json["proc_start_ticks"] == metadata.proc_start_ticks);
    NX_CHECK(json.dump().find('\0') == std::string::npos);

    exec::ResourceMetadata parsed{};
    exec::from_json(json, parsed);
    // @scenario exec/instance-lifecycle#Start metadata round-trips through JSON
    NX_CHECK(parsed.run_id == metadata.run_id);
    NX_CHECK(parsed.app_name == metadata.app_name);
    NX_CHECK(parsed.instance_id == metadata.instance_id);
    NX_CHECK(parsed.instance_dir == metadata.instance_dir);
    NX_CHECK(parsed.pid == metadata.pid);
    NX_CHECK(parsed.ppid == metadata.ppid);
    NX_CHECK(parsed.start_time_rfc3339 == metadata.start_time_rfc3339);
    NX_CHECK(parsed.start_time_mono_ns == metadata.start_time_mono_ns);
    NX_CHECK(parsed.proc_start_ticks == metadata.proc_start_ticks);
    NX_CHECK(parsed.version == metadata.version);

    NX_CHECK(std::format("{}", metadata) == metadata.to_string());

    // Hostile JSON: arrays, wrong types, and extra fields change nothing.
    // @scenario exec/instance-lifecycle#Hostile JSON leaves metadata unchanged
    exec::from_json(nlohmann::json::array(), parsed);
    NX_CHECK(parsed.run_id == metadata.run_id);
    exec::from_json(nlohmann::json{{"pid", "bad"}, {"ppid", nullptr}, {"extra", true}}, parsed);
    NX_CHECK(parsed.pid == metadata.pid);
    NX_CHECK(parsed.ppid == metadata.ppid);
    exec::from_json(nlohmann::json{{"pid", std::int64_t{1} << 40}}, parsed);
    NX_CHECK(parsed.pid == metadata.pid);
}

// --- ExitMetadata ---
void test_exit_metadata() {
    const exec::ExitMetadata normal =
        exec::ExitMetadata::from_child_status(100, 0, 42, exec::TerminatedBy::Self);
    NX_CHECK(normal.exit_code.has_value());
    NX_CHECK(*normal.exit_code == 0);
    NX_CHECK(!normal.signal.has_value());
    NX_CHECK(normal.uptime_s == 42ULL);
    NX_CHECK(normal.terminated_by == exec::TerminatedBy::Self);

    nlohmann::json json;
    exec::to_json(json, normal);
    NX_CHECK(json["exit_code"] == 0);
    NX_CHECK(json["signal"].is_null());

    exec::ExitMetadata parsed{};
    exec::from_json(json, parsed);
    NX_CHECK(parsed.exit_code.has_value());
    NX_CHECK(*parsed.exit_code == 0);
    NX_CHECK(!parsed.signal.has_value());
    NX_CHECK(parsed.uptime_s == 42ULL);
    NX_CHECK(parsed.terminated_by == exec::TerminatedBy::Self);

    const exec::ExitMetadata killed = exec::ExitMetadata::from_child_status(
        100, SIGKILL, 3, exec::TerminatedBy::ExecutionManager);
    NX_CHECK(!killed.exit_code.has_value());
    NX_CHECK(killed.signal.has_value());
    NX_CHECK(*killed.signal == SIGKILL);
    NX_CHECK(killed.terminated_by == exec::TerminatedBy::ExecutionManager);

    nlohmann::json killed_json;
    exec::to_json(killed_json, killed);
    NX_CHECK(killed_json["exit_code"].is_null());
    NX_CHECK(killed_json["signal"] == SIGKILL);
    NX_CHECK(killed_json["terminated_by"] == "execution_manager");

    NX_CHECK(std::format("{}", killed) == killed.to_string());

    // Hostile input leaves the target untouched.
    const exec::ExitMetadata before = parsed;
    exec::from_json(nlohmann::json::array(), parsed);
    NX_CHECK(parsed.uptime_s == before.uptime_s);
    exec::from_json(nlohmann::json{{"exit_code", "bad"}, {"signal", false}, {"uptime_s", "bad"}},
                    parsed);
    NX_CHECK(parsed.exit_code == before.exit_code);
    NX_CHECK(parsed.signal == before.signal);
    NX_CHECK(parsed.uptime_s == before.uptime_s);
    exec::from_json(
        nlohmann::json{{"exit_code", std::int64_t{1} << 40}, {"signal", std::int64_t{1} << 40}},
        parsed);
    NX_CHECK(parsed.exit_code == before.exit_code);
    NX_CHECK(parsed.signal == before.signal);
    exec::from_json(nlohmann::json{{"signal", 15}}, parsed);
    NX_CHECK(parsed.signal.has_value());
    NX_CHECK(*parsed.signal == 15);
}

// --- Directory creation ---
void test_instance_dir_creation() {
    const std::string root = unique_dir("dir");
    const std::string nested = root + "/a/b/c";
    NX_CHECK(exec::create_instance_dir(nested).has_value());

    struct stat status{};
    NX_CHECK(::stat((nested + "/settings").c_str(), &status) == 0);
    NX_CHECK(S_ISDIR(status.st_mode));

    // Second creation is idempotent.
    NX_CHECK(exec::create_instance_dir(nested).has_value());

    // Relative paths and over-long paths are rejected before any syscall.
    NX_CHECK(
        failed_with(exec::create_instance_dir("relative/path"), core::ErrorCode::InvalidArgument));
    const std::string too_long = "/tmp/" + std::string(600, 'x');
    NX_CHECK(failed_with(exec::create_instance_dir(too_long), core::ErrorCode::InvalidArgument));

    // A permission failure surfaces as SystemError.
    const std::string denied =
        "/proc/nexigen_exec_denied_" + std::to_string(static_cast<long long>(::getpid()));
    NX_CHECK(failed_with(exec::create_instance_dir(denied), core::ErrorCode::SystemError));

    // An existing non-directory component is rejected by the mkdir walk.
    const std::string component = root + "/component-file";
    {
        std::ofstream output(component, std::ios::binary | std::ios::trunc);
        output << "x";
    }
    NX_CHECK(
        failed_with(exec::create_instance_dir(component + "/child"), core::ErrorCode::SystemError));

    remove_tree(root);
}

// --- Settings generation ---
void test_generate_settings() {
    const std::string directory = unique_dir("settings");
    NX_CHECK(exec::create_instance_dir(directory).has_value());

    app::TelemetryPaths resolved{
        directory + "/custom-metrics.jsonl",
        "/etc/traces.jsonl",
    };
    NX_CHECK(exec::generate_settings(directory, resolved).has_value());

    for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
        const std::string path = directory + "/settings/" + std::string(name);
        struct stat status{};
        NX_CHECK(::stat(path.c_str(), &status) == 0);
        NX_CHECK(status.st_size > 0);
        const auto document = exec::read_json_file(path);
        NX_CHECK(document.has_value());
        if (document) {
            NX_CHECK(document->is_object());
        }
    }

    const auto logging = exec::read_json_file(directory + "/settings/logging.json");
    NX_CHECK(logging.has_value());
    if (logging) {
        // @scenario exec/instance-lifecycle#Logging settings use the correct root
        NX_CHECK((*logging)["sinks"]["iceoryx2"].contains("service_name"));
        NX_CHECK((*logging)["sinks"]["file"]["log_root_directory"] == directory);
        NX_CHECK((*logging)["sinks"]["file"]["max_file_size_bytes"] == 104857600ULL);
        NX_CHECK(!logging->contains("log_root_directory"));
        NX_CHECK(!logging->contains("sink"));
    }

    // Inside the instance directory: resolved path is kept verbatim.
    const auto metrics = exec::read_json_file(directory + "/settings/metrics.json");
    NX_CHECK(metrics.has_value());
    if (metrics) {
        NX_CHECK((*metrics)["sinks"]["iceoryx2"].contains("service_name"));
        NX_CHECK((*metrics)["sinks"]["file"]["path"] == directory + "/custom-metrics.jsonl");
        NX_CHECK(!metrics->contains("sink"));
    }

    // Outside the instance directory: deterministic fallback is used.
    const auto tracing = exec::read_json_file(directory + "/settings/tracing.json");
    NX_CHECK(tracing.has_value());
    if (tracing) {
        NX_CHECK((*tracing)["sinks"]["iceoryx2"].contains("service_name"));
        NX_CHECK((*tracing)["sinks"]["file"]["path"] == directory + "/traces.jsonl");
        NX_CHECK(!tracing->contains("sink"));
    }

    // @scenario exec/instance-lifecycle#Every sink.path points under the instance directory
    if (logging) {
        NX_CHECK((*logging)["sinks"]["file"]["log_root_directory"] == directory);
    }
    for (const auto& document : {*metrics, *tracing}) {
        const std::string sink = document["sinks"]["file"]["path"].get<std::string>();
        NX_CHECK(sink.rfind(directory + "/", 0) == 0);
    }

    // The time-base history is suite-level (nexigen-chronod), not per instance.
    NX_CHECK(!exec::read_json_file(directory + "/settings/chrono.json").has_value());

    remove_tree(directory);
}

// --- JSON file I/O ---
void test_json_file_io() {
    const std::string directory = unique_dir("json");
    NX_CHECK(exec::create_instance_dir(directory).has_value());
    const std::string path = directory + "/sample.json";

    nlohmann::json document{{"a", 1}, {"b", "hello"}};
    NX_CHECK(exec::write_json_file(path, document).has_value());

    const auto parsed = exec::read_json_file(path);
    NX_CHECK(parsed.has_value());
    if (parsed) {
        NX_CHECK((*parsed)["a"] == 1);
        NX_CHECK((*parsed)["b"] == "hello");
    }

    const std::string invalid_path = directory + "/invalid.json";
    {
        std::ofstream output(invalid_path, std::ios::binary | std::ios::trunc);
        output << "{not json";
    }
    NX_CHECK(failed_with(exec::read_json_file(invalid_path), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::read_json_file(directory + "/missing.json"),
                         core::ErrorCode::SystemError));
    NX_CHECK(failed_with(exec::read_json_file(directory), core::ErrorCode::SystemError));

    // Write failures are reported and keep the error contract.
    NX_CHECK(failed_with(exec::write_json_file(directory + "/missing/state.json", document),
                         core::ErrorCode::SystemError));

    const std::string missing = unique_dir("json_missing");
    NX_CHECK(failed_with(exec::write_resource_json(missing, {}), core::ErrorCode::SystemError));
    NX_CHECK(failed_with(exec::write_exit_json(missing, {}), core::ErrorCode::SystemError));

    NX_CHECK(failed_with(exec::create_instance_dir(""), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::create_instance_dir("relative"), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::create_artifact_dir(""), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::create_artifact_dir("/proc/nexigen_artifact_denied"),
                         core::ErrorCode::SystemError));
    NX_CHECK(failed_with(exec::create_instance_dir("/proc/self"), core::ErrorCode::SystemError));
    NX_CHECK(
        failed_with(exec::generate_settings("relative", {}), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::generate_settings("/proc/nexigen_settings_denied", {}),
                         core::ErrorCode::SystemError));

    for (const char* blocked : {"metrics.json", "tracing.json"}) {
        const std::string settings_root = unique_dir(std::string("settings_") + blocked);
        std::error_code mkdir_error;
        std::filesystem::create_directories(settings_root + "/settings/" + blocked, mkdir_error);
        NX_CHECK(
            failed_with(exec::generate_settings(settings_root, {}), core::ErrorCode::SystemError));
        remove_tree(settings_root);
    }

    const app::RunIdentity identity{"run-1", directory, "instance-1", directory};
    const exec::ResourceMetadata resource =
        exec::ResourceMetadata::from_identity(identity, "app", 4242, 4343);
    NX_CHECK(exec::write_resource_json(directory, resource).has_value());
    const auto resource_document = exec::read_json_file(directory + "/resource.json");
    NX_CHECK(resource_document.has_value());
    if (resource_document) {
        exec::ResourceMetadata parsed_resource{};
        exec::from_json(*resource_document, parsed_resource);
        NX_CHECK(parsed_resource.pid == 4242);
        NX_CHECK(parsed_resource.ppid == 4343);
        NX_CHECK(parsed_resource.instance_dir == directory);
    }

    exec::ExitMetadata exit_metadata;
    exit_metadata.exit_code = 0;
    exit_metadata.uptime_s = 9;
    exit_metadata.terminated_by = exec::TerminatedBy::Self;
    NX_CHECK(exec::write_exit_json(directory, exit_metadata).has_value());
    const auto exit_document = exec::read_json_file(directory + "/exit.json");
    NX_CHECK(exit_document.has_value());
    if (exit_document) {
        exec::ExitMetadata parsed_exit{};
        exec::from_json(*exit_document, parsed_exit);
        NX_CHECK(parsed_exit.exit_code.has_value());
        NX_CHECK(*parsed_exit.exit_code == 0);
        NX_CHECK(parsed_exit.uptime_s == 9ULL);
        NX_CHECK(parsed_exit.terminated_by == exec::TerminatedBy::Self);
    }

    remove_tree(directory);
}

// --- Start / status / stop ---
void test_start_status_stop() {
    const std::string root = unique_dir("lifecycle");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c",
                                           "echo hello-out; echo hello-err >&2; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    // @scenario exec/process-supervision#Successful exec observes EOF, not a pre-exec magic write
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Status after start is running
    NX_CHECK(state == "running");

    // A second start on a live instance is rejected without touching it.
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0),
                         core::ErrorCode::Conflict));

    const exec::ResourceMetadata metadata = read_resource(identity.instance_dir);
    // @scenario exec/instance-lifecycle#resource.json is present after start
    struct stat resource_status{};
    NX_CHECK(::stat((identity.instance_dir + "/resource.json").c_str(), &resource_status) == 0);
    NX_CHECK(metadata.pid > 0);
    NX_CHECK(metadata.ppid > 0);
    // Identity anchor present on real starts (spec execution_manager/instance-lifecycle
    // "resource.json captures start-time metadata"; analysis #5).
    NX_CHECK(metadata.proc_start_ticks > 0);
    NX_CHECK(metadata.app_name == "test_app");
    NX_CHECK(metadata.instance_dir == identity.instance_dir);
    // @scenario exec/process-supervision#Child starts in a separate session
    NX_CHECK(::getsid(static_cast<pid_t>(metadata.pid)) != ::getsid(::getpid()));

    // @scenario exec/instance-lifecycle#Directory layout is created on start
    for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
        struct stat status_info{};
        NX_CHECK(::stat((identity.instance_dir + "/settings/" + name).c_str(), &status_info) == 0);
    }
    for (const auto* name : {"app.jsonl", "metrics.jsonl", "traces.jsonl"}) {
        struct stat status_info{};
        NX_CHECK(::stat((identity.instance_dir + "/" + name).c_str(), &status_info) == 0);
    }

    // @scenario exec/process-supervision#Child stdout goes to the instance log
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "hello-out"); },
        3000));
    // @scenario exec/process-supervision#Child stderr goes to the instance log
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stderr.log"), "hello-err"); },
        3000));

    const core::Status stopped = execution_manager.stop(identity.instance_dir, 2);
    NX_CHECK(stopped.has_value());

    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Status after stop is stopped
    NX_CHECK(state == "stopped");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    struct stat exit_file_status{};
    NX_CHECK(::stat((identity.instance_dir + "/exit.json").c_str(), &exit_file_status) == 0);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGTERM);
    NX_CHECK(!exit_metadata.exit_code.has_value());

    // Idempotent double stop: no second signal, still successful.
    // @scenario exec/process-supervision#Already-stopped instance is idempotent
    NX_CHECK(execution_manager.stop(identity.instance_dir, 0).has_value());
    NX_CHECK(::kill(static_cast<pid_t>(metadata.pid), 0) != 0);

    // Atomic writes must not leave scratch files behind.
    // @scenario exec/instance-lifecycle#Creating the layout before launch leaves no residual
    NX_CHECK(!has_temporary_files(identity.instance_dir));
    for (const auto& entry : std::filesystem::directory_iterator(identity.instance_dir)) {
        const std::string name = entry.path().filename().string();
        static const std::set<std::string> expected{
            "resource.json", "exit.json",    "settings",   "app.jsonl",
            "metrics.jsonl", "traces.jsonl", "stdout.log", "stderr.log"};
        NX_CHECK(expected.contains(name));
    }

    reap_supervisors();
    remove_tree(root);
}

// --- Failed exec fails the start visibly (change fix-p0-critical-defects):
// a nonexistent or unexecutable argv[0] reports SystemError immediately, and
// the execution_manager publishes neither resource.json nor exit.json (the redirect of
// stdout/stderr into files must not make the failure invisible).
void test_failed_exec_visible() {
    const std::string root = unique_dir("execfail");
    exec::ExecutionManager execution_manager;

    // (a) nonexistent file: every setup step succeeds, `execvp` fails (ENOENT).
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/nonexistent/nexigen/test-binary", "--flag"};
    NX_CHECK(failed_with(execution_manager.start(identity, "execfail", command, 0),
                         core::ErrorCode::SystemError));
    struct stat resource_status{};
    NX_CHECK(::stat((identity.instance_dir + "/resource.json").c_str(), &resource_status) != 0);
    struct stat exit_status{};
    NX_CHECK(::stat((identity.instance_dir + "/exit.json").c_str(), &exit_status) != 0);

    // No zombie supervisor remains behind the failed start (spec
    // process-supervision "A failed start reaps the supervisor child";
    // analysis #14): the launcher drained it, so a fresh non-blocking probe
    // finds no pending child — 0 = none, positive = un-reaped zombie.
    {
        int orphan_status = 0;
        errno = 0;
        const pid_t orphan = ::waitpid(-1, &orphan_status, WNOHANG);
        // @scenario exec/process-supervision#Failed handshake leaves no zombie
        NX_CHECK(orphan <= 0);
    }

    // (b) existing but not executable file: `execvp` fails (EACCES).
    const std::string blocked = root + "/blocked.sh";
    {
        std::ofstream file(blocked, std::ios::binary);
        NX_CHECK(file.is_open());
        file << "#!/bin/sh\necho never\n";
    }
    NX_CHECK(::chmod(blocked.c_str(), 0444) == 0);
    app::RunIdentity identity2 = identity_for(root);
    identity2.instance_dir = root + "/test_app/instance-2";
    const std::vector<std::string> blocked_command{blocked};
    NX_CHECK(failed_with(execution_manager.start(identity2, "execacc", blocked_command, 0),
                         core::ErrorCode::SystemError));
    struct stat blocked_resource{};
    NX_CHECK(::stat((identity2.instance_dir + "/resource.json").c_str(), &blocked_resource) != 0);
    struct stat blocked_exit{};
    NX_CHECK(::stat((identity2.instance_dir + "/exit.json").c_str(), &blocked_exit) != 0);
    {
        int orphan_status = 0;
        errno = 0;
        const pid_t orphan = ::waitpid(-1, &orphan_status, WNOHANG);
        NX_CHECK(orphan <= 0);
    }

    reap_supervisors();
    remove_tree(root);
}

// --- PID-recycling identity gate (change fix-p1-races-process-correctness):
// a resource.json whose proc_start_ticks differs from the live process's
// /proc starttime is, by the identity contract, a different occupant of that
// PID slot — stop must signal nobody and finalize the instance as unknown,
// and status must not report running (spec execution_manager/process-supervision
// "Identity is verified before signals are sent").
void test_recycled_pid_identity() {
    const std::string root = unique_dir("recycle");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "echo started; exec sleep 120"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        reap_supervisors();
        remove_tree(root);
        return;
    }

    const exec::ResourceMetadata genuine = read_resource(identity.instance_dir);
    // Real starts record a positive /proc anchor (analysis #5).
    NX_CHECK(genuine.proc_start_ticks > 0);

    // Doctor the anchor: positive and differing = foreign occupant.
    exec::ResourceMetadata recycled{genuine};
    recycled.proc_start_ticks = genuine.proc_start_ticks + 999999;
    {
        nlohmann::json doctored;
        exec::to_json(doctored, recycled);
        NX_CHECK(
            exec::write_json_file(identity.instance_dir + "/resource.json", doctored).has_value());
    }
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "started"); },
        3000));

    // Status: running only for the verified process.
    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state != "running");

    // Stop: mismatch finalizes the instance (unknown), never signals.
    // @scenario exec/process-supervision#Recycled PID is not signaled
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/process-supervision#Recycled PID is not signalled
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Unknown);
    NX_CHECK(!exit_metadata.exit_code.has_value());
    NX_CHECK(!exit_metadata.signal.has_value());

    // The unverified live process was NOT signaled — the real child still
    // runs. Rewind the fallback record (it belongs to the synthetic
    // mismatch-stop, not to the live instance), restore the genuine anchor
    // and observe the normal stop contract ("Verified identity is still
    // signalled").
    ::unlink((identity.instance_dir + "/exit.json").c_str());
    {
        nlohmann::json genuine_json;
        exec::to_json(genuine_json, genuine);
        NX_CHECK(exec::write_json_file(identity.instance_dir + "/resource.json", genuine_json)
                     .has_value());
    }
    // @scenario exec/process-supervision#Verified identity is still signalled
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    const exec::ExitMetadata real_stop = read_exit(identity.instance_dir);
    NX_CHECK(real_stop.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(real_stop.signal.has_value() || real_stop.exit_code.has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Self exit ---
void test_self_exit_status() {
    const std::string root = unique_dir("selfexit");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "sleep 1; exit 7"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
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
        5000));

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Status after child self-exits is exited
    NX_CHECK(state == "exited");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/process-supervision#Normal reaping is unchanged
    NX_CHECK(exit_metadata.exit_code.has_value());
    NX_CHECK(*exit_metadata.exit_code == 7);
    NX_CHECK(!exit_metadata.signal.has_value());
    NX_CHECK(exit_metadata.uptime_s >= 1);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Self);

    reap_supervisors();
    remove_tree(root);
}

// --- Normal self exit with code 0 ---
void test_normal_exit_zero() {
    const std::string root = unique_dir("normalexit");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "sleep 1; exit 0"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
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
        5000));

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/instance-lifecycle#exit.json records a normal exit
    NX_CHECK(exit_metadata.exit_code.has_value());
    NX_CHECK(*exit_metadata.exit_code == 0);
    NX_CHECK(!exit_metadata.signal.has_value());
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Self);
    NX_CHECK(exit_metadata.uptime_s >= 1);

    reap_supervisors();
    remove_tree(root);
}

// --- Identity supplied through the environment contract ---
void test_env_identity_layout() {
    const std::string root = unique_dir("env");
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-env", 1) == 0);
    NX_CHECK(::setenv("NEXIGEN_EXEC_DIR", root.c_str(), 1) == 0);
    NX_CHECK(::setenv("NEXIGEN_INSTANCE_ID", "env_instance", 1) == 0);
    NX_CHECK(::unsetenv("NEXIGEN_INSTANCE_DIR") == 0);

    const app::RunIdentity identity = app::load_run_identity();
    NX_CHECK(identity.run_id == "run-env");
    NX_CHECK(identity.run_dir == root);
    NX_CHECK(identity.instance_id == "env_instance");
    NX_CHECK(identity.instance_dir.empty());

    const std::vector<std::string> command{"/bin/true"};
    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, "env_app", command, 0);
    NX_CHECK(started.has_value());

    const std::string instance_dir = root + "/env_app/env_instance";
    // @scenario exec/instance-lifecycle#Non-null identity fields produce the same layout
    if (started) {
        for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
            struct stat status_info{};
            NX_CHECK(::stat((instance_dir + "/settings/" + name).c_str(), &status_info) == 0);
        }
        struct stat resource_status{};
        NX_CHECK(::stat((instance_dir + "/resource.json").c_str(), &resource_status) == 0);
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(read_resource(instance_dir).pid > 0);
    }

    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    static_cast<void>(::unsetenv("NEXIGEN_EXEC_DIR"));
    static_cast<void>(::unsetenv("NEXIGEN_INSTANCE_ID"));

    reap_supervisors();
    remove_tree(root);
}

// --- Restarting an instance truncates the captured logs ---
void test_log_truncation_on_restart() {
    const std::string root = unique_dir("restart");
    const app::RunIdentity identity = identity_for(root);
    exec::ExecutionManager execution_manager;

    const std::vector<std::string> first{"/bin/sh", "-c",
                                         "echo first-run; echo first-err >&2; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, first, 0).has_value());
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(identity.instance_dir + "/stdout.log"), "first-run") &&
                   contains(read_text(identity.instance_dir + "/stderr.log"), "first-err");
        },
        3000));
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());

    const std::vector<std::string> second{"/bin/sh", "-c",
                                          "echo second-run; echo second-err >&2; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, second, 0).has_value());
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(identity.instance_dir + "/stdout.log"), "second-run") &&
                   contains(read_text(identity.instance_dir + "/stderr.log"), "second-err");
        },
        3000));

    const std::string stdout_text = read_text(identity.instance_dir + "/stdout.log");
    const std::string stderr_text = read_text(identity.instance_dir + "/stderr.log");
    // @scenario exec/process-supervision#Log files are truncated on each start
    NX_CHECK(contains(stdout_text, "second-run"));
    NX_CHECK(!contains(stdout_text, "first-run"));
    NX_CHECK(contains(stderr_text, "second-err"));
    NX_CHECK(!contains(stderr_text, "first-err"));

    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Graceful SIGTERM keeps the child's exit code ---
void test_graceful_sigterm() {
    const std::string root = unique_dir("graceful");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{
        "/bin/sh", "-c", "trap 'exit 0' TERM; echo trap-ready; while :; do sleep 1; done"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    // Wait for the trap to be installed before signalling.
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "trap-ready"); },
        3000));

    // @scenario exec/process-supervision#SIGTERM stops the process gracefully
    NX_CHECK(execution_manager.stop(identity.instance_dir, 5).has_value());

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state == "stopped");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    NX_CHECK(exit_metadata.exit_code.has_value());
    NX_CHECK(*exit_metadata.exit_code == 0);
    NX_CHECK(!exit_metadata.signal.has_value());
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);

    reap_supervisors();
    remove_tree(root);
}

int main() {
    run_suite("terminated_by", test_terminated_by);
    run_suite("resource_metadata", test_resource_metadata);
    run_suite("exit_metadata", test_exit_metadata);
    run_suite("instance_dir", test_instance_dir_creation);
    run_suite("generate_settings", test_generate_settings);
    run_suite("json_file_io", test_json_file_io);
    run_suite("start_status_stop", test_start_status_stop);
    run_suite("failed_exec_visible", test_failed_exec_visible);
    run_suite("recycled_pid_identity", test_recycled_pid_identity);
    run_suite("self_exit_status", test_self_exit_status);
    run_suite("normal_exit_zero", test_normal_exit_zero);
    run_suite("env_identity_layout", test_env_identity_layout);
    run_suite("child_credentials", test_child_credentials);
    run_suite("cgroup_join", test_cgroup_join);
    run_suite("rt_capability", test_rt_capability);
    run_suite("log_truncation", test_log_truncation_on_restart);
    run_suite("graceful_sigterm", test_graceful_sigterm);
    run_suite("session_isolation", test_execution_manager_session_isolation);
    run_suite("idle_timeout", test_idle_timeout);
    run_suite("idle_timeout_sigkill", test_idle_timeout_sigkill);
    run_suite("sigkill_after_grace", test_sigkill_after_grace);
    run_suite("start_options", test_start_options);
    run_suite("start_argv_default", test_start_argv_without_snapshot_fields);
    run_suite("platform_controls_start", test_platform_controls_start);
    run_suite("lifecycle_edges", test_lifecycle_edges);
    run_suite("error_paths", test_error_paths);
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    run_suite("fault_injection", test_fault_injection);
#endif
    run_suite("legacy_resource_anchor", test_legacy_resource_anchor);
    run_suite("echild_sigkill_unknown", test_echild_sigkill_unknown);
    run_suite("memory_limit_failure", test_memory_limit_failure);
    run_suite("non_root_policy", test_non_root_policy);
    // clang-format off
    // @scenario exec/process-supervision#Existing execution_manager supervision tests pass unchanged
    // clang-format on
    NX_CHECK(g_failures == 0);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
