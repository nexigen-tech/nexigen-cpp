# ExecutionManager in depth

`nexigen::exec::ExecutionManager` is the stateless control surface of the
nexigen Execution Manager. This article is a deep dive into the one class — its
contract, the `start` pipeline, the forked supervisor, the exec handshake, the
PID-recycling defense, and the `stop`/`status` logic. For the wider namespace
(suite supervision, Function Groups, state), see `docs/exec.md`.

---

## The contract in one paragraph

`ExecutionManager` starts an application by forking a **detached supervisor**
that owns the child; `start` returns once the child's pid is recorded in
`resource.json`, not when the child exits. `stop` and `status` address an
instance **through its directory** (`resource.json`/`exit.json`/`/proc`), never
through in-process state — so two `nexigen-exec` processes coordinate the same
instance purely through files. Everything is cold path: fork/wait/kill and JSON
file I/O, never an application tick, producer, snapshot, or sink callback.

```cpp
// include/nexigen/exec/control/execution_manager.hpp
class ExecutionManager {
public:
    [[nodiscard]] core::Status start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s = 0);
    [[nodiscard]] core::Status start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s, const StartOptions& options);
    [[nodiscard]] core::Status start_suite(const SuiteManifest& manifest, std::string& suite_dir_out);
    [[nodiscard]] core::Status stop(std::string_view instance_dir, std::uint64_t grace_s = 5);
    [[nodiscard]] core::Status status(std::string_view instance_dir, std::string& state) noexcept;
};
```

---

## The `start` pipeline

The options overload is the real implementation; the three-argument overload
forwards an empty `StartOptions`. The pipeline is strict: validate, then
prepare, then fork — and any failure returns before anything is forked.

```cpp
// src/exec/control/execution_manager.cpp
core::Status ExecutionManager::start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s, const StartOptions& options) {
    if (const core::Status valid = validate_start_request(command, options); !valid) {
        return valid;
    }
    if (const core::Status working = prepare_working_directory(options); !working) {
        return working;
    }

    StartLayout layout;
    if (const core::Status prepared = prepare_instance_layout(identity, app_name, options, layout);
        !prepared) {
        return prepared;
    }
    // ... open logs, build argv, fork the supervisor, read the start report
}
```

### Phase 1 — validate

`validate_start_request` rejects an empty command, an invalid environment entry,
an out-of-range CPU set, and a bad artifact/settings directory. Validation is
pure: no I/O, no fork.

### Phase 2 — working directory and layout

`prepare_working_directory` applies an optional `chdir`. Then
`prepare_instance_layout` does the layout work:

1. **Resolve identity** — if `instance_dir` is empty, derive it as
   `<run_dir>/<app_name>/<instance_id>`; strip trailing slashes; validate.
2. **Reject a live instance** — if `resource.json` exists but `exit.json` does
   not, the directory holds an unfinished run, and `start` returns `Conflict`
   rather than clobber it:

```cpp
// src/exec/control/execution_manager.cpp
    if (file_exists(resource_path) && !file_exists(out.exit_path)) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
```

3. **Create the layout** — `create_instance_dir` (the instance directory and
   its `settings/` subdirectory) plus the artifact directory when the runtime
   streams are relocated there.
4. **Resolve telemetry paths** — where the four streams land, from explicit
   settings or run identity.
5. **Generate settings** — absolute-path settings so the telemetry and logging
   streams land at known locations under the instance root.
6. **Pre-create the streams** — `app.jsonl`, `metrics.jsonl`, `traces.jsonl` are
   opened and closed so their paths exist.
7. **Drop a stale exit record** — `unlink(exit_path)` so a new run supersedes
   any previous completion record.

### Phase 3 — launch

`open_start_logs` opens the child's stdout/stderr (falling back to `/dev/null`),
`build_argv` appends `--app-name` and `--app-id`, and `ResourceMetadata` is built
from the resolved identity. Then a **start-report pipe** is created and the
supervisor is forked:

```cpp
// src/exec/control/execution_manager.cpp
    const pid_t supervisor =
        core::fault_injection::fault(core::fault_injection::FaultPoint::ExecutionManager_fork)
            ? -1
            : ::fork();
    if (supervisor < 0) { /* close fds; SystemError */ }
    if (supervisor == 0) {
        static_cast<void>(::close(pipe_fds[0]));
        run_instance_supervisor(context);
    }
    // --- Start caller ---
    static_cast<void>(::close(pipe_fds[1]));
    close_start_fds(stdout_fd, stderr_fd, null_fd);
    return read_start_report(pipe_fds[0], supervisor);
```

The fork point is a **fault-injection point** (`ExecutionManager_fork`), so a
fork failure is testable. The caller blocks on `read_start_report`, which
returns the child pid and a status the moment the supervisor publishes them —
and only then does `start` return success.

---

## The supervisor

`run_instance_supervisor` runs in the forked process and never returns (it
exits from inside). It detaches itself (`setsid`), forks the actual application
child, and waits.

```cpp
// src/exec/control/execution_manager.cpp
[[noreturn]] void run_instance_supervisor(SupervisorContext& context) noexcept {
    static_cast<void>(reset_execution_manager_affinity());
    static_cast<void>(::setsid());
    redirect_to_null(context.null_fd);

    int setup_pipe[2]{-1, -1};
    static_cast<void>(setup_exec_pipe(context.report_fd, setup_pipe));

    const pid_t child = ::fork();
    if (child < 0) { /* close; report_supervisor_failure */ }
    if (child == 0) {
        launch_application_child(context, setup_pipe);
    }

    static_cast<void>(::close(setup_pipe[1]));
    const bool failure_reported = await_exec_handshake(setup_pipe[0]);
    close_supervisor_fds(context.null_fd, context.stdout_fd, context.stderr_fd);

    if (failure_reported) {
        static_cast<void>(::kill(-child, SIGKILL));
        reap_child(child);
        report_supervisor_failure(context.report_fd);
    }

    finalize_supervision(context, child);
}
```

The supervisor's exit path is `finalize_supervision`: it records the child pid
and its `/proc/<pid>/stat` start-ticks, writes `resource.json`, publishes the
start report, then blocks in `supervise_child` until the child exits (or the
idle timeout fires), computes the `TerminatedBy` attribution, writes `exit.json`,
and exits.

---

## The application child and the exec handshake

`launch_application_child` is the grandchild — the actual application. It runs a
strict setup sequence before replacing its image:

```cpp
// src/exec/control/execution_manager.cpp
[[noreturn]] void launch_application_child(SupervisorContext& context, int setup_pipe[2]) {
    static_cast<void>(::close(context.report_fd));
    static_cast<void>(::close(setup_pipe[0]));
    static_cast<void>(reset_execution_manager_affinity());
    start_child_session(setup_pipe[1]);        // setsid → new session/group
    redirect_child_stdio(context, setup_pipe[1]); // dup2 null/stdout/stderr
    apply_child_environment(context, setup_pipe[1]); // sched_setaffinity + NEXIGEN_* env
    apply_child_setup(context, setup_pipe[1]);  // cgroup, credentials, capabilities
    exec_child(context, setup_pipe[1]);         // execvp
}
```

`exec_child` calls `execvp`; on failure it writes status `4` through the setup
pipe and exits 127. The pipe is the **exec handshake**, and its design is the
subtle part:

```cpp
// src/exec/control/execution_manager.cpp
[[nodiscard]] bool await_exec_handshake(int setup_read_fd) noexcept {
    std::int32_t setup_status = 0;
    const bool failure_reported = read_all(setup_read_fd, &setup_status, sizeof(setup_status));
    static_cast<void>(::close(setup_read_fd));
    return failure_reported || setup_status != 0;
}
```

The setup pipe is opened with `O_CLOEXEC`. A **successful `execvp` closes the
child's fd** (the kernel closes close-on-exec descriptors), so the supervisor
reads **EOF = success**. Only a failure writes a nonzero status through the pipe
before dying. The status codes name the failing step: `1` setsid, `2` affinity,
`3` setenv, `4` exec, `7` setgroups, `8` setgid, `9` setuid, `10` verification,
`11` cgroup (fatal for budgeted joins), `12` capability, `13` accounting-only cgroup degradation (handled as a start flag rather than failure). This is why `start` never returns success for a
failed launch: `resource.json` is written only *after* the handshake.

---

## The identity anchor: PID-recycling defense

The single most safety-critical field is `ResourceMetadata::proc_start_ticks` —
the Linux `/proc/<pid>/stat` `starttime`, read by the supervisor *while it owns
the child*, before `resource.json` is written.

```cpp
// src/exec/control/execution_manager.cpp  (finalize_supervision)
    context.metadata.proc_start_ticks = detail::proc_start_ticks(child);
    const core::Status resource_status =
        write_resource_json(*context.instance_dir, context.metadata);
```

Because a recycled pid gets a *new* starttime, `stop` and `status` can tell "the
process I launched" from "an unrelated process that reused the pid". If the
start-ticks differ, the manager never signals the foreign process group, and it
finalizes the instance as `terminated_by: "unknown"`. A legacy anchor of `0`
(an unreadable `/proc`) falls back to the plain pid check.

---

## Supervision and the idle timeout

`supervise_child` dispatches to a blocking wait (no timeout) or a deadline wait:

```cpp
// src/exec/control/execution_manager.cpp
[[nodiscard]] SuperviseResult supervise_child(pid_t child, std::uint64_t timeout_s,
                                              std::uint64_t start_mono_ns, int& status) noexcept {
    if (timeout_s == 0) {
        return wait_child_blocking(child, status);
    }
    return wait_child_deadline(child, status, timeout_s, start_mono_ns);
}
```

`wait_child_deadline` polls with `waitpid(WNOHANG)`; when the deadline expires it
runs the same stop sequence as `stop` — SIGTERM, a grace window, then SIGKILL —
and marks `execution_manager_stopped`.

Two rules matter here:

- **Honest outcome** — only a real `waitpid` success validates `status`.
  A `waitpid` error (`ECHILD` after a foreign reap, or anything except `EINTR`)
  is *not* presented as a reap with a stale status, so an unreapable child never
  fabricates success. The supervisor then writes an `exit.json` with
  `terminated_by: Unknown`.

- **Attribution** — `TerminatedBy` is derived, not guessed:

```cpp
// src/exec/control/execution_manager.cpp
[[nodiscard]] TerminatedBy attribution(bool execution_manager_stopped, bool reaped,
                                       int status) noexcept {
    if (execution_manager_stopped) return TerminatedBy::ExecutionManager;
    if (!reaped) return TerminatedBy::Unknown;
    if (WIFEXITED(status)) return TerminatedBy::Self;
    if (WIFSIGNALED(status)) {
        const int signal_number = WTERMSIG(status);
        if (signal_number == SIGTERM || signal_number == SIGKILL)
            return TerminatedBy::ExecutionManager;
    }
    return TerminatedBy::Unknown;
}
```

A process that exits normally is `Self`; one killed by the manager's stop
sequence is `ExecutionManager`; a signal death by any other signal is `Unknown`.

---

## `stop`

`stop` is idempotent and identity-gated. It resolves the target first, then
signals.

```cpp
// src/exec/control/execution_manager.cpp
core::Status ExecutionManager::stop(std::string_view instance_dir, std::uint64_t grace_s) {
    if (instance_dir.empty()) return std::unexpected(core::ErrorCode::InvalidArgument);
    // ... resolve resource.json/exit.json paths ...
    const std::optional<StopSignalTarget> target =
        resolve_stop_state(resource_path, exit_path, early_status);
    if (!target.has_value()) return early_status;

    bool sent_signal = false;
    std::optional<std::int32_t> last_signal;
    if (const core::Status sig_status =
            send_instance_signal(target->pid, SIGTERM, sent_signal, last_signal);
        !sig_status) return sig_status;

    // grace window, then SIGKILL if the group is still alive, then settle
    if (group_alive(target->pid) || !file_exists(exit_path)) {
        static_cast<void>(send_instance_signal(target->pid, SIGKILL, sent_signal, last_signal));
    }
    // ...
    return finalize_stop(exit_path, target->pid, target->resource, sent_signal, last_signal);
}
```

`resolve_stop_state` handles four cases:

- `exit.json` exists → **idempotent**: nothing to signal; success still requires
  the whole group to be gone (the stop contract promises the group is gone).
- identity mismatch → a recycled pid: write a fallback `exit.json` with
  `terminated_by: Unknown` and return success **without signalling**.
- process and group dead → wait briefly for a supervisor that may be mid-write
  of its own `exit.json`, then fall back if none appears.
- otherwise → the live `StopSignalTarget`.

The actual signal is `kill(-pid, SIGTERM)` — the **negative pid targets the
process group**, because the child is a session/group leader. `finalize_stop`
rewrites `terminated_by: ExecutionManager` if the manager signalled, or writes a
fallback `Unknown` record, and reports `SystemError` if the group is somehow
still alive.

---

## `status`

`status` derives four states from the files and `/proc`:

```cpp
// src/exec/control/execution_manager.cpp
core::Status ExecutionManager::status(std::string_view instance_dir, std::string& state) noexcept {
    state = "unknown";
    // ... read resource.json; a missing record means unknown ...
    if (process_alive(resource.pid) && identity_matches(resource.pid, resource.proc_start_ticks)) {
        state = "running";  // live pid whose start-ticks match the anchor
        return {};
    }
    // ... read exit.json; absent means exited ...
    state = exit_metadata.terminated_by == TerminatedBy::ExecutionManager ? "stopped" : "exited";
    return {};
}
```

The `running` classification is the identity gate again: a live pid whose
`/proc` start-ticks differ from `resource.json` is a recycled pid of an
unrelated process — **not** this instance running.

---

## Key invariants and gotchas

- **Stateless across processes** — the files are the source of truth; the class
  holds no per-instance state.
- **Exec-correct handshake** — EOF means success, a nonzero status means a named
  failure; `resource.json` is written only after the handshake.
- **One live instance per directory** — `resource.json` without `exit.json`
  means an unfinished run, and `start` refuses with `Conflict`.
- **PID-recycling defense** — `proc_start_ticks` is the identity anchor; a
  mismatch means "never signal this group".
- **Atomic metadata** — `resource.json`/`exit.json` are temp-then-rename.
- **Honest outcome** — a `waitpid` error never fabricates a reap or a success.
- **Idempotent `stop`** — `exit.json` is the marker; a completed instance is
  left untouched.
- **Fault injection** — the fork point is injectable (`ExecutionManager_fork`).

---

## Code map

| Step | Function (in `src/exec/control/execution_manager.cpp`) |
|---|---|
| Validate | `validate_start_request`, `validate_start_inputs`, `validate_cpu_set`, `validate_artifact_dir`, `validate_settings_dir` |
| Layout | `resolve_start_layout`, `resolve_instance_identity`, `resolve_instance_paths`, `prepare_start_layout`, `prepare_instance_layout` |
| Logs / argv | `open_start_logs`, `build_argv`, `open_report_pipe` |
| Supervisor | `run_instance_supervisor`, `finalize_supervision`, `make_supervisor_context` |
| Child setup | `launch_application_child`, `start_child_session`, `redirect_child_stdio`, `apply_child_environment`, `apply_child_setup`, `exec_child` |
| Handshake | `setup_exec_pipe`, `await_exec_handshake` |
| Wait / reap | `supervise_child`, `wait_child_blocking`, `wait_child_deadline`, `reap_child`, `attribution` |
| Stop | `resolve_stop_state`, `send_instance_signal`, `wait_for_exit_or_settle`, `finalize_stop` |
| Identity / proc | `detail::proc_start_ticks`, `identity_matches`, `process_alive`, `group_alive` |
