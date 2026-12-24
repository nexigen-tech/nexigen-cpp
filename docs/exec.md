# The Execution Manager: supervising a suite of applications

`nexigen::exec` is the **Execution Manager** — the front-end process of *suite
execution*. It launches, monitors, restarts, stops, and reports a coordinated
set of nexigen applications (a **Suite**) described by one declarative JSON
manifest. The binary is `nexigen-exec` (also `nexigen-em` in some tooling).

This article describes the namespace end to end: the two-process architecture,
the manifest, the process model, the instance lifecycle, supervision semantics,
Function Groups and state, restart policy, platform controls, and the integrity
and observability guarantees.

---

## The problem: a coordinated set of processes

A nexigen deployment is not one binary — it is a set of real-time applications
(the time base, the state manager, the health monitor, application processes)
that must start in a dependency order, stay up together, and stop cleanly. A
human operator cannot hand-manage that, and a naive shell script cannot restart
one crashed process without also handling "did it crash or did we stop it",
PID recycling, and per-attempt logs.

The Execution Manager turns that into a declarative contract: describe the set
in a manifest, and the manager launches, supervises, and reports it.

---

## Two processes: front-end and supervisor

The core design is a split between a **front-end** that accepts commands and a
**detached supervisor** that owns the children.

```cpp
// include/nexigen/exec/control/execution_manager.hpp
class ExecutionManager {
public:
    [[nodiscard]] core::Status start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s = 0);
    [[nodiscard]] core::Status start_suite(const SuiteManifest& manifest, std::string& suite_dir_out);
    [[nodiscard]] core::Status stop(std::string_view instance_dir, std::uint64_t grace_s = 5);
    [[nodiscard]] core::Status status(std::string_view instance_dir, std::string& state) noexcept;
};
```

`start` forks a detached supervisor, waits only until the child's pid is written
to `resource.json`, and returns — the child keeps running. `start_suite` does the
same for a whole suite and returns once `suite.json` exists. `stop` and `status`
address an instance **through its directory, never through in-process state**.

That last point is the load-bearing invariant: `ExecutionManager` is **stateless
across processes**. Two invocations of `nexigen-exec` (in two different
processes) coordinate the same instance purely through the files on disk, not
through shared memory or a daemon. The on-disk files are the source of truth.

```cpp
// include/nexigen/exec/suite/detail/suite_supervisor.hpp
void run_suite_supervisor(const SuiteManifest& manifest, const std::string& suite_dir,
                          int report_fd);
```

The supervisor runs a 100 ms polling loop: it scans child liveness, restart
timers, dependency readiness, and a stop-request file, applies the impact and
restart policy, and finally writes `suite-state.json` and `suite-exit.json`.
It is cold path only — it forks and signals processes, but it is never on an
application tick, producer, snapshot, or sink callback.

---

## The manifest: declare, don't script

A suite is declared in a manifest. Two shapes are relevant here — the *suite
manifest* is the Execution Manager's own document.

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp
struct SuiteManifest {
    std::uint32_t version{0};
    std::string suite_id{};
    std::string execution_manager_name{};
    std::string run_id{};
    std::string run_dir{};
    std::string settings_path{};
    std::string artifacts_path{};
    std::optional<core::LogLevel> log_level{};
    std::uint32_t suite_restart_attempts{0};
    std::uint64_t suite_restart_delay_s{5};
    // ... resource groups, trusted platform, settings digests, cgroup root ...
    std::vector<FunctionGroupConfig> function_groups{};
    std::vector<AppSpec> apps{};
};
```

Each application is one `AppSpec`:

```cpp
// include/nexigen/exec/instance/app_spec.hpp
struct AppSpec {
    std::string app{};                 // application name
    std::string instance{};            // instance id
    std::string command{};             // executable + how to run it
    std::string function_group{};      // the Function Group it belongs to
    std::vector<StateDependentStartupConfig> startup_configs{};
    runtime::CpuSet cpus{};               // affinity request
    std::uint64_t idle_timeout_s{0};
    ImpactOnAppSuiteOperability impact{ImpactOnAppSuiteOperability::Degrade};
    ProcessType type{ProcessType::Daemon};
    bool reporting{true};
    // ... settings_path, log_level, resource_group, digest, uid/gid ...
};
```

The manifest is parsed **and validated before any process starts** — the
validator rejects a wrong version, an empty `apps` array, duplicate
`(app, instance)` pairs, unsafe identifiers, relative roots, invalid CPU sets,
and unknown impact/log-level values. Validation is pure: it performs no I/O and
starts nothing, so a bad manifest is a clean `InvalidArgument` before anything
has run.

---

## Process model: `daemon` vs `oneshot`

Each manifested process declares how it terminates, mirroring AUTOSAR Adaptive
`terminationBehavior`.

```cpp
// include/nexigen/exec/process/process_type.hpp
enum class ProcessType : std::uint8_t {
    Daemon,  ///< Continuous process; runs for the whole bound phase.
    Oneshot, ///< Transient process; self-terminates, exit 0 is success.
};
```

- A **`daemon`** is expected to stay up and report readiness; if it exits
  without a stop request, that is a failure.
- A **`oneshot`** is expected to exit on its own, and a `0` exit is success.

The `reporting` flag selects the readiness contract: a *reporting* process must
call `ReportExecutionState(Run)` before it counts as Running, which is how
dependency-ordered startup gates on a `Running` state instead of file polling.
A non-reporting process enters Running immediately after it is created.

---

## Instance lifecycle: one directory, three files

Every application instance lives in a deterministic directory layout.

```
<instance_dir>/
  resource.json        # start-time metadata (written before "started")
  exit.json            # completion metadata (written after reap)
  settings/            # generated absolute-path settings for the streams
```

`resource.json` records the start identity and — critically — a PID-recycling
defense:

```cpp
// include/nexigen/exec/resource/resource_metadata.hpp
struct ResourceMetadata {
    std::string run_id{};
    std::string app_name{};
    std::string instance_id{};
    std::string instance_dir{};
    std::int32_t pid{0};
    std::int32_t ppid{0};
    std::string start_time_rfc3339{};
    std::uint64_t start_time_mono_ns{0};
    std::uint64_t proc_start_ticks{0};  // /proc/<pid>/stat starttime — identity anchor
};
```

`proc_start_ticks` is the Linux `/proc/<pid>/stat` `starttime`, recorded while the
manager still owned the child. Because a recycled pid gets a *new* starttime, the
manager can later tell "this is the process I launched" from "this is an
unrelated process that reused the pid". That is the foundation of the stop/status
identity gate.

`exit.json` records the outcome of one reaped child:

```cpp
// include/nexigen/exec/process/exit_metadata.hpp
struct ExitMetadata {
    std::optional<std::int32_t> exit_code{};   // null when killed by a signal
    std::optional<std::int32_t> signal{};      // null on a normal exit
    std::uint64_t uptime_s{0};
    TerminatedBy terminated_by{TerminatedBy::Unknown};
};
```

Both files are written **atomically** (a temp file renamed into place), so a
concurrent reader sees either the previous document or the complete new one,
never a torn write.

---

## Supervision: `start`, `stop`, `status`

**`start`** is split into three phases — validation, layout, launch — per the
spec. It creates the instance layout, generates the settings, calls `setsid`
then `execvp` so the child runs in a new session and process group, and writes
`resource.json` only after a successful exec handshake. A failed exec fails the
start *visibly*: no `resource.json` is written on failure.

**`stop`** is the graceful-then-forceful sequence:

```cpp
// include/nexigen/exec/control/execution_manager.hpp  (doc comment)
// Sends SIGTERM to the child process group, waits up to `grace_s`, then
// SIGKILL. Writes/patches `exit.json` ... The identity anchor
// (`proc_start_ticks`) is verified before any signal: a recycled pid is not
// signalled and the instance is finalized with `terminated_by: "unknown"`.
[[nodiscard]] core::Status stop(std::string_view instance_dir, std::uint64_t grace_s = 5);
```

`stop` is idempotent: an instance that already has `exit.json` is left
untouched, and it will not signal a recycled pid.

**`status`** derives the lifecycle from the files and `/proc`:

- `running` — the child pid is alive and its live start-ticks match the anchor;
- `stopped` — the manager stopped it deliberately;
- `exited` — it terminated on its own;
- `unknown` — there is no record of this instance.

---

## Function Groups and state

Above single-process supervision sits a state model. A **Function Group** is a
named set of applications with a set of allowed states. Two processes share this
vocabulary but own different halves:

- The **State Manager** (`nexigen-sm`) owns *arbitration*: the state graphs, the
  transitions, and the decision of which state a group should be in.
- The **Execution Manager** owns *execution*: mapping a group onto its processes
  and actually starting and stopping them.

The EM-side receiver is the state client:

```cpp
// include/nexigen/exec/state/state_client.hpp
// The EM-side receiver of the State Manager's SetState commands: a
// request-response server on the ordinary channel plus an emergency channel
// (`<channel>Emergency`) reserved for PHM SafeState commands, which
// serve_once drains first — SafeState always overtakes queued ordinary
// transitions.
```

The EM's own view of groups is the function-group registry, which holds which
applications are bound to which group and the group's current state.

Readiness itself is reported by the application through the **application-state**
client, over typed pub/sub (`ApplicationLifecycleEvent`) on the run-scoped
`Nexigen/<run_id>/EM/State/<app>` service; the EM drains the typed subscriber
and a `Running` report gates a dependency instead of the manager polling files.

The EM also publishes **process lifecycle events** to the health monitor (PHM):

```cpp
// include/nexigen/exec/process/process_lifecycle.hpp
enum class ProcessLifecycleState : std::uint8_t {
    Running,     // confirmed readiness (or needs no report)
    Terminating, // the EM started a deliberate stop
    Terminated,  // the process was reaped
    Failed,      // the restart budget is spent
};
```

These fixed-size PODs let PHM tell "an intentional stop" from "an Alive failure",
so a deliberate stop is not misreported as a fault.

---

## Restart and impact policy

What happens when an application dies is declared, not hard-coded. The
`ImpactOnAppSuiteOperability` value says what one application's abnormal
termination does to the suite:

- **`failure`** — relaunch the whole suite;
- **`degrade`** — retry that application and mark the suite degraded;
- **`not_impact`** — retry it and leave the suite state unchanged.

The manifest carries a shared restart budget (`suite_restart_attempts`), and each
launch of an instance is a new **attempt** with its own artifact directory —
a restart starts the next attempt rather than appending to the previous one, so
logs and streams never mix across attempts.

---

## Platform controls and least privilege

The manager is not just a `fork`/`exec` wrapper; it applies platform constraints
to each child before the exec:

- **cgroup v2** run-scoped accounting membership for every application and
  **resource groups** (named limits written only where declared);
- **CPU affinity** (`AppSpec::cpus`);
- **credential drop** — `uid`/`gid` with `setgid`/`setuid`, `0` rejected;
- **capabilities** — `CAP_SYS_NICE` is removed from the child's bounding set by
  default, and `allow_rt_priority: true` opts back in (incompatible with a
  non-root `uid`, since the drop clears the capability).

---

## EM status snapshot

The suite supervisor publishes one bounded `exec::SuiteStatusSnapshot` through
`com::Field<SuiteStatusSnapshot>` on `Nexigen/<run_id>/EM/Status` (with the
companion `<name>/Event` notification service; standalone names remain
unscoped). The fixed-size `com::Message` carries version, resolved EM owner
`AppId`, run id, EM pid/start ticks, suite state, heartbeat sequence,
`CLOCK_MONOTONIC_RAW` time, and up to 256 `SuiteStatusApp` rows (app/instance
names, `app_id`, pid, attempt, restarts used, lifecycle, state, reported
application phase, flags, start ticks, and change/phase timestamps).

The control thread sets the Field on every transition and at a 1 Hz heartbeat
with an incremented sequence and refreshed `mono_ns`. Consumers treat
snapshots older than 3 s as stale and read the current value immediately on
connect. Field creation or publication failure is best-effort: it is logged as
`event=suite_status_degraded`, counted in the `exec.suite_status_failures_total`
aggregate, and never blocks launch, stop, restart, or state transitions; a
missing Field is retried on later ticks.

The EM also drains typed `ApplicationLifecycleEvent` samples on each
application's `Nexigen/<run_id>/EM/State/<app>` service, matching app/identity
and pid, ignoring stale/duplicate sequences and unmatched reports, updating
that row's reported phase and timestamp, and logging
`event=app_phase app=... app_id=... phase=... detail=...`. The reported phase is
observability data only: EM-owned process lifecycle, exit classification,
attempt numbers, restart budget, and dependency gating do not change because
an application reported `Failed`, `Terminating`, or `Terminated`. No separate
application heartbeat exists; liveness comes from snapshot freshness plus
pid/start ticks and PHM supervision.

## Run-scoped accounting cgroups

The EM prepares `<cgroup_root>/nexigen/<run_id>/<suite_id>/` for every suite
launch. Identifiers are validated as safe single path segments before any path
is created. Every application, including RootFG daemons, gets a unique leaf:
resource-group applications use
`<...>/groups/<group>/apps/<app>/<instance>`, and other applications use
`<...>/apps/<app>/<instance>`. Restarts in the same run reuse the same leaf.
The supervisor enables cgroup v2 controllers so each leaf exposes `cpu.stat`,
`memory.current`, `memory.stat`, `io.stat`, and available pressure files
without writing limits for unbudgeted groups.

Declared resource-group limits remain unchanged: `memory_limit_mb` maps to
`RLIMIT_AS`, `cpus` to affinity, `working_dir` to `chdir`, and
`cpu_quota_us`/`cpu_period_us` and `memory_max_mb` write `cpu.max`
(`"<quota> <period>"`) and `memory.max` (bytes) on the group cgroup. Failure to
create/write a declared limit or to join a budgeted child fails launch with
`SystemError` and starts no application. For accounting-only applications,
hierarchy/leaf/join failures degrade observability instead: the child still
starts where possible, `event=cgroup_accounting_degraded` is logged, and
`exec.cgroup_accounting_failures_total` advances. A failed accounting-only join
uses the child-setup code `13` handshake flag; budgeted join failure keeps code
`11` and is fatal.

Accounting readers in `exec/resource/cgroup_accounting.hpp` expose the leaf
CPU, memory, I/O, and PSI data with explicit availability flags; read-only
missing files are reported unavailable, never fabricated as zero. `cpu.max`
limits CFS bandwidth only: `SCHED_FIFO`/`SCHED_RR` tasks are not throttled, stay
accounted through `cpu.stat`/`/proc`, and are never presented as `cpu.max`
throttled; the execution-time monitor reads `cpu.stat` only for groups with a
declared `cpu_quota_us`. After all children are stopped and reaped, cleanup
removes only `<cgroup_root>/nexigen/<run_id>/<suite_id>/` deepest-first, never
the cgroup root or another run's tree; cleanup failure logs
`event=cgroup_cleanup_failed` and advances
`exec.cgroup_cleanup_failures_total` without changing suite outcomes.

---

## Integrity

Two integrity gates run before anything launches:

1. **Manifest verification** — the manifest can be loaded against a SHA-256
   digest, so a tampered or stale manifest fails with `SecurityError` and starts
   nothing.
2. **Settings digests** — each listed settings file is verified against its
   SHA-256 before any application starts, and an executable can carry a digest
   checked against a trusted-platform policy.

---

## Key invariants

- **Cold path only** — every `nexigen::exec` path is control-thread fork/wait/
  kill or JSON file I/O; none of it runs on an application tick, producer,
  snapshot, or sink callback.
- **Stateless across processes** — instances are addressed through their
  directory; the files are the source of truth.
- **Deterministic layout** — every instance, attempt, and metadata file has a
  fixed, documented path.
- **Atomic metadata** — `resource.json` and `exit.json` are written via
  temp-then-rename, so readers never see a torn document.
- **PID-recycling defense** — `proc_start_ticks` distinguishes "the process I
  launched" from "a process that reused the pid".

---

## Code map

| Concern | Header / source |
|---|---|
| Supervisor control surface | `include/nexigen/exec/control/execution_manager.hpp`, `src/exec/control/execution_manager.cpp` |
| Suite supervisor loop | `include/nexigen/exec/suite/detail/suite_supervisor.hpp`, `src/exec/suite/suite_supervisor.cpp` |
| Manifest + per-app spec | `include/nexigen/exec/suite/suite_manifest.hpp`, `include/nexigen/exec/instance/app_spec.hpp` |
| Process termination model | `include/nexigen/exec/process/process_type.hpp` |
| Instance layout + metadata | `include/nexigen/exec/instance/instance_layout.hpp`, `resource_metadata.hpp`, `exit_metadata.hpp` |
| State receiver | `include/nexigen/exec/state/state_client.hpp` |
| Function-group mapping | `include/nexigen/exec/control/function_group_registry.hpp` |
| PHM lifecycle events | `include/nexigen/exec/process/process_lifecycle.hpp` |
| Run identity | `include/nexigen/app/run_identity.hpp` |
| Platform controls | `include/nexigen/exec/control/platform_controls.hpp`, `cgroup_budget.hpp`, `resource_metadata.hpp` |
