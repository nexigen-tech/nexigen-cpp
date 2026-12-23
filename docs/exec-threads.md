# CPU binding, schedulers, and thread priorities in nexigen::exec

`nexigen::exec` pins background threads to CPU cores, selects Linux scheduling
policies, and sets real-time priorities through one value type — `runtime::ThreadSpec`
— and applies it through a small set of POSIX syscalls. This article covers the
vocabulary, the validation rules, the exact apply sequence, and how the suite
manifest maps each piece onto the Execution Manager's own threads and onto the
supervised child processes, with manifest examples.

---

## The vocabulary

### `CpuSet` — a 1024-bit affinity mask

```cpp
// include/nexigen/runtime/thread_management.hpp
class alignas(64) CpuSet {  // 128 bytes, cache-line aligned
    static constexpr CpuSet from_core_mask(std::uint64_t mask) noexcept; // bits 0..63
    static constexpr Result<CpuSet> from_cpus(std::span<const std::uint32_t>) noexcept;
    std::string to_string() const;  // "0,2-4,70", or "[]" when empty
};
```

The set holds up to CPU 1023. `from_core_mask` maps the legacy 64-bit mask,
`from_cpus` accepts an id list and rejects duplicates and out-of-range ids, and
`to_string` renders a compact ascending form. In JSON a `CpuSet` is an array of
CPU ids, e.g. `"cpus": [0, 1, 2, 3]`.

### `SchedulingPolicy` and `ThreadApplyMode`

```cpp
// include/nexigen/runtime/thread_management.hpp
enum class SchedulingPolicy : std::uint8_t {
    Other, // "other" -> SCHED_OTHER (time-sharing)
    FIFO,  // "fifo"  -> SCHED_FIFO  (fixed-priority real-time)
    RR     // "rr"    -> SCHED_RR    (round-robin real-time)
};
enum class ThreadApplyMode : std::uint8_t {
    BestEffort, // "best_effort" — try every attribute, report failures, keep running
    Required    // "required"    — abort and roll back on any failure
};
```

### `ThreadSpec` — the fixed request

```cpp
// include/nexigen/runtime/thread_management.hpp
class alignas(64) ThreadSpec {
    void set_cpus(const CpuSet&) noexcept;                       // empty = inherit affinity
    Status set_name(std::string_view) noexcept;                  // <= 15 bytes, no NUL
    constexpr Status set_scheduler(SchedulingPolicy, std::int32_t priority) noexcept;
    void set_apply_mode(ThreadApplyMode) noexcept;
    Status validate() const noexcept;
};
```

The default `ThreadSpec` requests **no syscall**: an empty name and CPU set skip
those operations, and the scheduler is unconfigured until `set_scheduler` is
called. A separate presence bit lets an explicit `Other, 0` reset the scheduler
while the default still preserves the inherited policy.

---

## Validation

`validate_scheduler` enforces the Linux portable real-time range:

```cpp
// include/nexigen/runtime/thread_management.hpp
static constexpr Status validate_scheduler(SchedulingPolicy policy, std::int32_t priority) noexcept {
    if (policy == SchedulingPolicy::Other) {
        return priority == 0 ? Status{} : Status{std::unexpected(ErrorCode::InvalidArgument)};
    }
    if (policy == SchedulingPolicy::FIFO || policy == SchedulingPolicy::RR) {
        return priority >= 1 && priority <= 99
                   ? Status{}
                   : Status{std::unexpected(ErrorCode::InvalidArgument)};
    }
    return std::unexpected(ErrorCode::InvalidArgument);
}
```

`Other` requires priority 0; `FIFO`/`RR` require 1..99. An invalid pair is a
`InvalidArgument` before any syscall runs.

---

## The apply sequence

`apply_thread_spec_self` is the one entry point:

```cpp
// include/nexigen/runtime/thread_management.hpp
[[nodiscard]] inline Status apply_thread_spec_self(const ThreadSpec& spec,
                                                   ThreadApplyReport& report) noexcept {
    report = ThreadApplyReport{};
    const Status valid = spec.validate();
    if (!valid) { report.first_error_ = valid.error(); return valid; }

    report.requested_ = compute_requested_mask(spec);
    if (report.requested_ == 0U) return {};   // nothing requested: no syscall

    ThreadStateSnapshot snapshot{};
    snapshot_current(snapshot);               // capture before, for rollback

    const bool required = spec.apply_mode() == ThreadApplyMode::Required;
    if (requested & name_mask)      apply_name(spec, report);
    if (requested & affinity_mask)  apply_affinity(spec, report);
    if (requested & scheduler_mask) apply_scheduler(spec, report);

    if (required && report.failed_ != 0U) {
        rollback_applied_attributes(snapshot, report.applied_, report);
        return std::unexpected(ErrorCode::SystemError);
    }
    return {};
}
```

Attributes apply in the order **name → affinity → scheduler**, and rollback runs
in reverse (scheduler → affinity → name). Under the hood:

```cpp
// affinity
fill_native_cpu_set(spec.cpus(), native);
::pthread_setaffinity_np(::pthread_self(), sizeof(native), &native);  // worker thread

// scheduler
sched_param scheduler{};
scheduler.sched_priority = spec.priority();
::sched_setscheduler(0, native_policy(spec.policy()), &scheduler);
```

`native_policy` maps `Other`/`FIFO`/`RR` to `SCHED_OTHER`/`SCHED_FIFO`/`SCHED_RR`.

The semantics of the two apply modes:

- **`best_effort`** — attempts every attribute independently, records each
  success/failure in the `ThreadApplyReport`, and keeps running even on partial
  failure.
- **`required`** — on any failure, restores the captured snapshot (scheduler
  first, then affinity, then name) and returns `SystemError`.

---

## What nexigen::exec actually sets

The important distinction is *whose* attributes are being set.

### The EM's own threads

The Execution Manager has two background threads. The control thread keeps a
full `ThreadSpec`; the logger thread follows the suite background pool, the same
source every application uses:

```cpp
// include/nexigen/exec/suite/suite_manifest.hpp  (PhmManifest is analogous)
runtime::ThreadSpec execution_manager_control_thread{}; // EM control-thread placement
runtime::CpuSet background_cpu_affinity{};              // EM logger + app background pool
```

The control thread goes through `runtime::WorkerThread`, which calls
`apply_thread_spec_self` on the worker before running its body — so it gets the
full policy + priority + affinity treatment (with rollback in `required` mode).
`execution_manager_logger_thread` is retained for legacy manifests but no longer
selects the logger worker placement.

### The child processes

A supervised child does **not** get a scheduler policy or priority from the
manifest. `AppSpec` has no policy/priority fields. What `exec` sets for the child
is:

1. **CPU affinity** — from `AppSpec::cpus` (or the `ResourceGroupConfig::cpus`
   default), applied inside the child before `exec`:

```cpp
// src/exec/control/execution_manager.cpp  (apply_child_environment)
if (!context.options->cpus.empty()) {
    cpu_set_t mask;
    core::thread_management_detail::fill_native_cpu_set(context.options->cpus, mask);
    if (::sched_setaffinity(0, sizeof(mask), &mask) != 0) {
        child_fail_setup(setup_fd, 2);   // setup status 2 = affinity failure
    }
}
```

   `sched_setaffinity(0, ...)` pins the calling process, and because it runs
   before `execvp`, the exec'd image inherits the affinity.

2. **cgroup CPU budget** — `ResourceGroupConfig::cpu_quota_us` and
   `cpu_period_us` become the cgroup v2 `cpu.max` quota/period for the child.

3. **The RT-priority capability** — `AppSpec::allow_rt_priority` decides whether
   `CAP_SYS_NICE` stays in the child's capability bounding set. By default the
   child drops `CAP_SYS_NICE`, so it cannot raise its own scheduler to a
   real-time policy; `allow_rt_priority: true` opts back in.

4. **The background core pool** — `background_cpu_affinity` (per suite, with an
   optional per-app override) is validated as a subset of the application's CPU
   set and written to `settings/application.json` as `background_cpus`. For
   RootFG children (`chronod`, `recd`, `sm`, `phmd`) the execution manager
   instead exports the same resolved pool as `NEXIGEN_BACKGROUND_CPUS`, a
   canonical sorted `CpuSet` JSON array (for example `[0,2,3]`), overriding
   inherited and manifest `env` entries and unsetting the variable for an empty
   pool. RootFG daemons pass the resolved affinity to telemetry, spool, schema,
   audit and storage workers and resolve it as `bg_thread.cpus` >
   `NEXIGEN_BACKGROUND_CPUS` > inherited process baseline (with
   `main_thread.cpus` removed from the implicit baseline). Ordinary applications
   apply the snapshot to their logger writer, metrics harvester, tracing worker,
   and signal watcher. The pool is affinity-only (`SCHED_OTHER`); it does not
   touch the run thread. Because those threads live in the same process and
   cgroup, `cpu_quota_us` still caps their combined CPU time.

Each RootFG daemon applies its configured `main_thread` only after telemetry,
spool, storage and named workers have started with background placement, then
attempts `mlockall` when `lock_memory` is enabled, and only then publishes
readiness. `chronod`/`sm` default `lock_memory: true`, `recd`/`phmd` default
`false`; `sm` defaults `main_thread` to FIFO/85 best-effort and `phmd` to
FIFO/80 best-effort. A required failure exits 1 before readiness; a best-effort
partial failure logs `event=thread_spec_warning thread=main ...` from the
`ThreadApplyReport`. `nexigen-sm` maps legacy `--rt-core`/`--priority` and
`EASY_SM_RT_CPU_MASK`, `nexigen-phmd` maps `--core`/`--priority`, field by field
with explicit CLI > environment > config > defaults precedence.

So the split is: the EM **threads** take a full `ThreadSpec` (policy, priority,
affinity, name, mode); the **children** take affinity + cgroup + the RT
capability, and manage their own scheduler policy internally if permitted.

---

## Manifest examples

### EM thread placement: control thread pinned and real-time

`execution_manager_control_thread` is a full `ThreadSpec`: CPU 0, `SCHED_FIFO`
priority 80, `required` mode (startup aborts if it cannot be applied).

```json
{
  "version": 1,
  "suite_id": "pinned",
  "run_dir": "/var/run/nexigen/pinned",
  "artifacts_path": "/var/log/nexigen/pinned",
  "execution_manager_control_thread": {
    "name": "em-control",
    "cpus": [0],
    "policy": "fifo",
    "priority": 80,
    "mode": "required"
  },
  "execution_manager_logger_thread": {
    "cpus": [1],
    "policy": "other",
    "priority": 0,
    "mode": "best_effort"
  },
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "worker",
      "instance": "1",
      "command": "/opt/nexigen/worker",
      "function_group": "app",
      "cpus": [2, 3, 4, 5],
      "startup_configs": [ { "state": "Running", "args": [] } ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

The child `worker` is pinned to CPUs 2–5; it inherits the time-sharing scheduler
and drops `CAP_SYS_NICE`.

### Child RT priority (opt-in)

`allow_rt_priority: true` keeps `CAP_SYS_NICE` so the child may call
`sched_setscheduler` on itself to a real-time policy. It cannot be combined with
a non-root `uid` (the credential drop clears the capability).

```json
{
  "version": 1,
  "suite_id": "rt-child",
  "run_dir": "/var/run/nexigen/rt-child",
  "artifacts_path": "/var/log/nexigen/rt-child",
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "control-loop",
      "instance": "1",
      "command": "/opt/nexigen/control-loop",
      "function_group": "app",
      "cpus": [0],
      "allow_rt_priority": true,
      "startup_configs": [ { "state": "Running", "args": [] } ],
      "impact_on_app_suite_operability": "failure"
    }
  ]
}
```

### Resource group: cgroup CPU budget + default affinity

`resource_groups` declares a named budget; an app joins it with
`resource_group`.

```json
{
  "version": 1,
  "suite_id": "bounded",
  "run_dir": "/var/run/nexigen/bounded",
  "artifacts_path": "/var/log/nexigen/bounded",
  "resource_groups": [
    {
      "name": "bounded",
      "cpus": [1, 2],
      "cpu_quota_us": 50000,
      "cpu_period_us": 100000,
      "memory_max_mb": 512
    }
  ],
  "function_groups": [
    { "name": "RootFG", "states": ["Off", "Startup", "Run"], "initial_state": "Startup" },
    { "name": "app", "states": ["Off", "Running"], "initial_state": "Running" }
  ],
  "apps": [
    {
      "app": "worker",
      "instance": "1",
      "command": "/opt/nexigen/worker",
      "function_group": "app",
      "resource_group": "bounded",
      "startup_configs": [ { "state": "Running", "args": [] } ],
      "impact_on_app_suite_operability": "degrade"
    }
  ]
}
```

`cpu_quota_us: 50000` with `cpu_period_us: 100000` means the child gets at most
50 ms of CPU per 100 ms period — a 0.5 CPU ceiling on top of the affinity pin.

---

## Key points

- `ThreadSpec` is the single request type; an empty spec performs **no syscall**.
- `SchedulingPolicy`: `other`/`fifo`/`rr` → `SCHED_OTHER`/`SCHED_FIFO`/`SCHED_RR`.
- Priority: `0` for `other`, `1..99` for `fifo`/`rr`; invalid pairs fail `validate`.
- Apply order is name → affinity → scheduler; `required` rolls back in reverse.
- **EM threads** get full `ThreadSpec` (policy + priority + affinity); **children**
  get affinity + cgroup + the RT capability, and manage their own scheduler.
- `allow_rt_priority` keeps `CAP_SYS_NICE`; a non-root `uid` clears it.

---

## Code map

| Concern | File |
|---|---|
| `CpuSet`, `ThreadSpec`, `SchedulingPolicy`, `ThreadApplyMode` | `include/nexigen/runtime/thread_management.hpp` |
| Apply + rollback (`apply_thread_spec_self`) | `include/nexigen/runtime/thread_management.hpp` |
| Worker thread applying a spec | `include/nexigen/runtime/worker_thread.hpp` |
| Child affinity and `NEXIGEN_BACKGROUND_CPUS` (`apply_child_environment`) | `src/exec/control/execution_manager_launch.cpp` |
| Child capabilities/credentials/cgroup | `src/exec/control/execution_manager.cpp` (`apply_child_capabilities`, `apply_child_credentials`, `apply_child_cgroup`) |
| Manifest thread fields | `include/nexigen/exec/suite/suite_manifest.hpp` |
