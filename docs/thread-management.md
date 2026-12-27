# Thread management and CPU placement

`nexigen::runtime` owns the cold-path vocabulary for describing and applying
background-thread attributes: thread name, CPU affinity, and scheduling policy.
It is shared by the logging, metrics, tracing, chrono, and exec modules, so a
worker is configured the same way everywhere. The types are declared in
`nexigen::runtime` and live under `nexigen/runtime/` (ADR 0026).

The authoritative behaviour contract is the `core/thread-management` capability
under `openspec/specs/`. This page is the practical guide.

Hot paths never read these types. `CpuSet`, `ThreadSpec`, and
`ThreadApplyReport` are initialization-time values; applying a spec happens once,
on the calling thread, before its loop starts.

## Quick start

```cpp
#include <nexigen/runtime/thread_management.hpp>

namespace runtime = nexigen::runtime;
namespace core = nexigen::core;   // Status/ErrorCode vocabulary

runtime::ThreadSpec spec{};
spec.set_name("hil-worker");                 // optional, <= 15 bytes

runtime::CpuSet cpus{};
cpus.add(2);
cpus.add(64);                                // CPUs above 63 are supported
spec.set_cpus(cpus);                         // empty set = inherit affinity

spec.set_scheduler(runtime::SchedulingPolicy::FIFO, 40); // optional; Other,0 = reset
spec.set_apply_mode(runtime::ThreadApplyMode::BestEffort);

runtime::ThreadApplyReport report{};
const core::Status applied = runtime::apply_thread_spec_self(spec, report);

// BestEffort: a failure is visible in `report` and supervision may continue.
// Required:   `applied` is an error, applied attributes were rolled back,
//             and the caller must abort initialization.
if (!applied && spec.apply_mode() == runtime::ThreadApplyMode::Required) {
    return applied;
}
```

The default-constructed `ThreadSpec` requests nothing: inherited name, affinity,
and scheduling are preserved and no syscall is issued.

## Types

| Type | Purpose | Layout |
|---|---|---|
| `runtime::CpuSet` | Fixed set of CPU ids `0..1023` | 128 bytes, `alignas(64)`, inline |
| `runtime::ThreadSpec` | Name, CPU set, scheduler, and apply mode | 192 bytes, `alignas(64)`, inline |
| `runtime::ThreadApplyReport` | Per-attribute outcome of one application | 64 bytes, `alignas(64)` |

All three are trivially copyable, equal-comparable value types. They have the
usual cold-path serialization surface (`to_string`, `to_json`/`from_json`,
`std::formatter`) and no heap storage.

### `CpuSet`

- `add(cpu)` rejects negative ids, ids above 1023, and duplicates.
- `from_cpus(span)` / `from_core_mask(uint64)` are all-or-nothing conversions.
- `to_string()` renders compact ascending ranges, e.g. `0,2-4,70`; empty is `[]`.
- A zero legacy mask is a valid empty set here. The legacy
  `runtime::affinity::pin_self(0)` error is a separate API.

### `ThreadSpec`

| Attribute | Setter | Empty/default | Validation |
|---|---|---|---|
| Name | `set_name` | inherited name | at most 15 bytes, embedded NUL rejected |
| CPUs | `set_cpus` | inherited affinity | ids `0..1023`, no duplicates |
| Scheduler | `set_scheduler` | inherited scheduling | `Other` requires priority `0`; `FIFO`/`RR` use `1..99` |
| Apply mode | `set_apply_mode` | `BestEffort` | `BestEffort` or `Required` |

`clear_scheduler()` returns to inherited scheduling. Because a default spec
preserves inheritance, an explicit `Other, 0` reset is tracked separately by
`scheduler_configured()` and round-trips through JSON as an explicit request.

`validate()` checks the whole spec before any operating-system call.

### `ThreadApplyReport`

The report is a bitmask pair plus the first error:

| Accessor | Meaning |
|---|---|
| `requested()` | attributes the spec asked to change |
| `applied()` | attributes that succeeded during this attempt (even if later rolled back) |
| `failed()` | attributes the kernel rejected |
| `rollback_failed()` | applied attributes that could not be restored after a `Required` failure |
| `first_error()` | first error observed, `Ok` when nothing failed |
| `complete()` | no failed and no rollback-failed attributes |

Bits are `name_mask`, `affinity_mask`, and `scheduler_mask`. For operator-facing
text use `nexigen::exec::describe_thread_apply_report(report)`, which names the
attributes instead of printing raw masks.

## Application semantics

`apply_thread_spec_self(spec, report)` applies attributes in this order:

1. thread name (`pthread_setname_np`);
2. CPU affinity (`pthread_setaffinity_np`);
3. scheduling policy and priority (`sched_setscheduler`).

Before the first change it snapshots the current name, affinity, and scheduler.

- **`BestEffort`** attempts every requested attribute, records each failure, and
  returns success. Supervision continues with whatever was applied.
- **`Required`** stops at the first failure, restores already-applied attributes
  in reverse order, and returns `SystemError`. A failed rollback is itself
  recorded in `rollback_failed()`.
- **Validation** happens before any syscall. Invalid configuration reports the
  validation error without touching the thread.
- **Non-Linux** builds have no native application path: every requested
  attribute is reported failed, and `Required` returns an error.

Applying a spec only affects the **calling thread**. Forked children start with
the inherited affinity reset by the execution manager, and an application with
explicit `cpus` applies its own list afterwards.

## Module integration

The same spec type is accepted by every background worker:

| Module | Configuration point |
|---|---|
| logging | `ValidatedFileLoggerConfig::worker_thread()` (CPU-only spec from app `background_cpus` pool, set through the nested `Builder`; `ValidatedConsoleLoggerConfig`/`ValidatedIceoryx2LoggerConfig` use the same canonical accessor) |
| metrics | `ValidatedMetricProviderConfig::background_cpus()` (set through the nested `Builder` or validated JSON/settings factory) |
| tracing | `ValidatedTracerProviderConfig::background_cpus()` (set through the nested `Builder` or validated JSON/settings factory); daemon `ValidatedTraceDaemonConfig::bg_cpu_affinity()` |
| chrono | `ValidatedProviderConfig::worker_thread()` (set through the nested `Builder` or settings factory); daemon `ValidatedTimeBaseDaemonConfig::main_thread()`/`bg_thread()` |
| com | `ValidatedTelemetrySpoolConfig::worker_thread()` (set through the nested `Builder` or validated JSON) |
| exec | suite manifest `execution_manager_control_thread` / `background_cpu_affinity` (with legacy `execution_manager_logger_thread` record) |

Each provider exposes the resulting `ThreadApplyReport` (for example
`MetricProvider::worker_thread_report()`) so a host application can log the
per-attribute outcome without re-querying the kernel. A `Required` failure
prevents the provider's worker loop from starting.

The Execution Manager (`nexigen-exec`/suite supervisor) applies the control spec
with `apply_execution_manager_thread_spec` on the CLI/suite-supervisor calling
thread and takes the logger-worker placement from the suite background core
pool. See
[`exec-suite.md`](exec-suite.md#execution-manager-thread-affinity) for the
manifest fields and the best-effort warning contract.

### JSON manifest form

```json
{
  "execution_manager_control_thread": {
    "name": "suite-control",
    "cpus": [0, 1],
    "policy": "other",
    "priority": 0,
    "mode": "best_effort"
  },
  "execution_manager_logger_thread": {
    "name": "em-logger",
    "cpus": [2, 64],
    "policy": "rr",
    "priority": 40,
    "mode": "required"
  }
}
```

Omitting `policy` and `priority` preserves inherited scheduling. Omitting `cpus`
preserves inherited affinity. The legacy `execution_manager_control_cpus` and
`execution_manager_logger_cpus` arrays remain valid and normalize to best-effort
specs.

## WorkerThread

`nexigen::runtime::WorkerThread<Body>` is the one owner for a background thread.
It replaces the per-provider start/ready/rollback/join protocol; the module
supplies only the loop body.

```cpp
struct Body {
    core::Status on_start() noexcept;              // optional
    void run(std::stop_token stop) noexcept;       // required
};

runtime::WorkerThread<Body> worker;   // declare LAST in the owner
worker.start(spec, Body{this});
// ... ready()/start_code()/report()/mask() are published by the worker ...
worker.stop();                     // request_stop + join (destructor does this too)
```

Start sequence (always on the worker itself):

1. `apply_thread_spec_self(spec, report)`; a `Required` failure publishes the
   report/code and returns without calling `on_start` or `run`;
2. `on_start()` (if present); the first error wins and lands in `start_code`;
3. affinity snapshot and release publication of `ready`/`report`/`mask`;
4. `run(stop)`.

`start()` blocks for the readiness snapshot only in `Required` mode and returns
the attribute error (joining the worker). `BestEffort` returns after thread
creation and publishes a partial report. An `on_start` failure is recorded but
does not suppress `run`.

Stop is cooperative: `request_stop()` reaches the body through its stop token
(`condition_variable_any::wait_until(lock, stop, ...)` wakes without an external
notify), `join()` waits, and `stop()` does both. `request_stop`/`join` are safe
without a running thread. A second `start` while joinable returns `Conflict`.

The owner must outlive the worker, and the `WorkerThread` member must be
declared **last** so its destructor joins before the members captured by the
body are destroyed.

### Fallback selection (variant A)

`ThreadSpec::has_requests()` is true when a name, a CPU set, or an explicit
scheduler is requested (an explicit `Other,0` reset counts).
`effective_thread_spec(primary, fallback)` returns the primary when it requests
anything, otherwise the fallback — the building block for a daemon-level
`bg_thread` that every secondary thread inherits.

### Platform thread fields

Every project-owned long-lived thread now accepts a `ThreadSpec`. Empty specs
preserve inherited attributes; the daemon-level fallback (variant A) is applied
only where a background policy exists.

| Thread | Configuration | Fallback |
|---|---|---|
| PHM fault storage | `PhmManifest::fault_storage_thread` | `PhmManifest::bg_thread` |
| SM transition audit | `SmManifest::audit_thread` | `SmManifest::bg_thread` |
| app signal watcher | `app::Settings::background_cpus` | inherited |
| logd main | `ValidatedLogDaemonConfig::main_thread()` | inherited (legacy JSON `bg_cpu_affinity` maps into `main_thread`) |
| logging/tracing/metrics workers | `background_cpus` | inherited |
| chrono worker | `worker_thread` | inherited |

`logd` applies its canonical `main_thread` spec directly on the main thread;
legacy JSON `bg_cpu_affinity` maps into `main_thread` only when that spec requests
no CPUs, and explicit `main_thread` CPUs win. A `Required` application failure
fails the affected daemon start: `logd`, `phmd`, and `sm` return 1 before opening
their ports. `FaultStorage` and `TransitionAudit` expose `startup_status()`,
`thread_ready()`, `thread_report()`, and `thread_mask()` for diagnostics. Logger
configs compose `LoggerPolicyConfig`/`FileLogPolicy` in their owning headers and
use `worker_thread` (CPU-only specs express background pools); the removed
`background_cpus`/`bg_cpu_affinity` fields have no runtime fallback helpers.

`app::Settings::background_cpus` is populated from `application.json` by the
app settings loader and applied to the kernel's logger writer, metrics
harvester, tracing worker and signal watcher (the application run thread is not
pinned). `app::Settings::create(name)` is the named construction path for the
aggregate; the tracing settings are published through `set_tracing`.
`ValidatedLogDaemonConfig::main_thread()` is likewise the canonical placement
accessor. Validated logger/daemon configs (`Validated*Config`, ADR 0113/0120)
expose the same canonical `worker_thread()`/`main_thread()` accessors and are
built through their nested `Builder`s or validated JSON; `nexigen-logd` validates
its config into `ValidatedLogDaemonConfig` before applying `main_thread`.

`runtime::probe_thread_spec(spec)` runs the same self-application on a one-shot
thread and returns the status; the Execution Manager uses it to preflight its
control spec without touching its own thread.

### RootFG daemon placement contract

All four RootFG daemons share the same cold-path placement contract:

| Daemon | Config surface | `main_thread` default | `bg_thread` default | Named worker | `lock_memory` default |
|---|---|---|---|---|---|
| `chronod` | `ValidatedTimeBaseDaemonConfig` (`--settings`) | empty (inherit) | empty (inherit) | — | `true` |
| `recd` | `RecorderDaemonConfig` (`--config`) | empty (inherit) | empty (inherit) | — | `false` |
| `sm` | `SmManifest` (`--config`) | `sm-arbitration` FIFO/85 best-effort | empty (inherit) | `audit_thread` | `true` |
| `phmd` | `PhmManifest` (`--manifest`) | `phm-monitor` FIFO/80 best-effort | empty (inherit) | `fault_storage_thread` | `false` |

`sm.audit_thread` and `phm.fault_storage_thread` select
`effective_thread_spec(worker, bg_thread)`: a named spec that requests any
attribute wins, otherwise the background fallback applies. Startup order is
uniform: validate config, start telemetry/spool/workers with background
placement, apply `main_thread`, attempt optional `mlockall(MCL_CURRENT |
MCL_FUTURE)`, log the runtime summary, then publish readiness and enter the main
loop. A `required` main-thread failure aborts with exit 1 before readiness and
main-loop services; a `best_effort` partial failure is inspected and logged as
`event=thread_spec_warning thread=main requested=<mask> applied=<mask>
failed=<mask> rollback_failed=<mask> first_error=<error> rt_sched_applied=<bool>
rt_sched_failed=<bool>` (the summary is
`event=runtime_placement thread=main rt_sched_applied=... rt_sched_failed=...
mlock_applied=...`). A failed memory lock logs `event=mlockall_failed` and
continues with `mlock_applied=false`; `lock_memory: false` skips the call.

Worker affinity precedence is `bg_thread.cpus` > `NEXIGEN_BACKGROUND_CPUS` >
inherited process baseline. `NEXIGEN_BACKGROUND_CPUS` is a canonical `CpuSet`
JSON array (sorted CPU ids, for example `[0,2,3]`, up to CPU 1023); malformed
values log `event=background_cpus_invalid` and are ignored. The execution
manager exports the resolved `background_cpu_affinity` (application override,
else suite fallback) to RootFG children as this variable and unsets it when the
pool is empty. When no explicit pool exists and `main_thread.cpus` is non-empty,
the inherited baseline excludes `main_thread.cpus`; if the difference is empty
no explicit pinning is requested. Legacy overrides keep field-level precedence:
`nexigen-sm` accepts `--rt-core`/`--priority` and `EASY_SM_RT_CPU_MASK`,
`nexigen-phmd` accepts `--core`/`--priority`; explicit CLI > environment >
config > defaults, preserving the other `main_thread` fields and exiting 1 on
invalid priorities.

## Diagnostics


Best-effort warnings are rendered from the report, not from the requested spec.
A message therefore distinguishes:

- a scheduler-only rejection while name and affinity applied;
- a partial application (for example `applied=name,affinity`,
  `failed=scheduler`);
- a name or affinity failure that has nothing to do with an "invalid CPU" list.

In particular, a warning never claims the thread is unpinned when only a
non-CPU attribute failed. The execution manager CLI logs
`event=thread_spec_warning thread=control detail=<report>`; the suite supervisor,
which forks before the logger bridge exists, writes the same report-derived detail
to stderr.

## See also

- `openspec/specs/core/thread-management/spec.md` — normative requirements and
  scenarios.
- [`exec-suite.md`](exec-suite.md) — manifest fields, restarts, and execution-manager logging.
- [`architecture.md`](architecture.md) — hot/cold separation and module mandates.
