# Design

## Context

An application currently starts three to four background threads, each self-configured from its own settings source:

- logger writer — `LoggerOptions::worker_thread` (`logging.json`)
- metrics harvester — `MetricProviderConfig::worker_thread` (`metrics.json`), only when `collect_interval > 0`
- tracing worker — `TracerProviderConfig::worker_thread` (`tracing.json`)
- signal watcher — `app::Settings::signal_thread` (serialized, but never loaded)

Each is a full `core::ThreadSpec`; each subsystem applies its own spec via `core::WorkerThread::start` → `apply_thread_spec_self`. There is no suite-level notion of a shared background core pool. The Execution Manager already resolves and writes the merged `logging.json`/`metrics.json`/`tracing.json` into the instance directory (`write_suite_settings`, `execution_manager.cpp`).

See `proposal.md` for motivation.

## Goals / Non-Goals

**Goals:**

- One suite-wide background core pool, declared in the manifest, resolved by the EM, delivered to every application, and applied uniformly to its background threads.
- Background placement is affinity-only (`SCHED_OTHER`); no policy/priority for background threads.
- Remove the duplicated per-subsystem `worker_thread` placement surface.

**Non-Goals:**

- Hot-thread policy/priority remains application-owned (unchanged; `allow_rt_priority` + `apply_thread_spec_self`).
- `SCHED_DEADLINE` support in `core::ThreadSpec` (deferred to a separate change).
- The `chrono` subsystem's optional `ChronoWorker` thread: it keeps its own `worker_thread` placement and is not folded into this pool in this change.
- No consolidation of the four background threads into one thread: the four threads keep their separate lifetime, backpressure, and failure domains.

## Decisions

### D1 — `background_cpu_affinity` is a `CpuSet`, suite-level with a per-app override

`SuiteManifest` gains `core::CpuSet background_cpu_affinity` (suite pool) and `AppSpec` gains an optional per-app override (empty = inherit the suite pool). Affinity only — background threads stay on `SCHED_OTHER`.

*Rationale*: affinity is the EM's resource domain (mirroring the existing `AppSpec::cpus`), while scheduler policy/priority stays the application's domain (spec `exec/process-supervision` "SHALL NOT select a scheduling policy or priority"). A `CpuSet` is the smallest type that expresses the intent; a full `ThreadSpec` would invite per-thread policy that contradicts the strict-pool decision.
*Alternatives*: a full `ThreadSpec` (rejected — reintroduces policy for background); a scalar `uint64` mask (rejected — loses the `CpuSet` validation and 1024-bit range).

### D2 — Delivery via a new `application.json` settings file

The EM writes the resolved background pool into a new per-instance `application.json`; `app::Settings` reads it through a new `AppSettingsPaths::application` path. `load_app_settings` gains a loader for it.

*Rationale*: the value is a structured `CpuSet`, and the settings-file generation pipeline (`write_suite_settings`) already exists and is the established, auditable channel for per-instance configuration. The generated file is an artifact the operator can inspect, and it survives relaunch.
*Alternatives*: environment variables (rejected — stringly, and the existing `read_env_core_mask` only carries a legacy `uint64` mask, not the full set semantics); three duplicated `worker_thread` injections (rejected — the whole point is one field); argv (rejected — identity only).

### D3 — `app::Settings::background_cpus` replaces `signal_thread`

`app::Settings::signal_thread` (`ThreadSpec`) is replaced by `background_cpus` (`core::CpuSet`). `TelemetryCore::initialize` resolves it once and passes it to the logger, metrics, tracing, and signal-watcher starts. Each background worker still applies the affinity on its own thread (`WorkerThread::start`), so the threads and their isolation are unchanged; only the value source is centralized.

*Rationale*: the signal watcher is one of the four background threads, and a `CpuSet` is the correct shape. Centralizing the *value* (one field, read once, dispatched to four starts) does not centralize the *threads*.
*Alternatives*: keep four per-subsystem fields but add a shared default (rejected — still four sources to reconcile, contradicting the strict pool).

### D4 — Remove per-subsystem `worker_thread` for background placement

`LoggerOptions::worker_thread`, `MetricProviderConfig::worker_thread`, `TracerProviderConfig::worker_thread`, and the associated `worker_thread_set`/`worker_cpus_set` merge flags are removed. Background affinity comes only from `background_cpus`.

*Rationale*: the strict-pool decision ("убираем") makes a single source of truth. Retaining per-subsystem fields would allow an app to diverge from the pool.
*Alternatives*: keep `worker_thread` as a per-subsystem fallback (rejected — weakens the strict pool and was explicitly declined). Note the EM's logger-thread override (`execution_manager_logging`) also drops its `worker_thread` override in favor of the shared pool.

### D5 — Validation: the pool is a subset of the application's CPUs

The EM validates `background_cpu_affinity ⊆ AppSpec::cpus` (or the resource-group `cpus` when the app joins one). A violation is `InvalidArgument` and starts nothing. This mirrors the existing "CPU index outside the online set is rejected" scenario.

*Rationale*: the child's whole-process affinity (`sched_setaffinity` pre-exec) is the upper bound; a background CPU outside it would make the child's `sched_setaffinity` fail at runtime (`EINVAL`). Failing at manifest load is deterministic.
*Alternatives*: runtime tolerance (rejected — silent `EINVAL` in the child).

### D6 — `WorkerThread` gains a configurable stack size

`core::WorkerThread` accepts an optional stack size (bytes) used for
`pthread_attr_setstacksize`; background workers default to a small stack (256 KiB) rather than the 8 MiB default.

*Rationale*: with many applications the background pool's per-thread stack is the one place thread count is a real cost (when prefaulted). Small stacks remove it without collapsing threads.

*Foreign-runtime exception*: sinks whose start/event path enters the iceoryx2
Rust FFI (the iceoryx2 logger, and the metrics/tracing providers which may host
iceoryx2 sinks) explicitly request a 1 MiB stack. The default remains 256 KiB for
the pure C++ workers; the provider-level override is documented beside each
constant.
*Alternatives*: collapsing to one thread (rejected — loses isolation); leaving 8 MiB stacks (rejected — the concern that motivated the budget work).

### D7 — No new concurrent/atomic component

This change touches cold-path configuration and startup placement only. No new `alignas(64)` cell, shard, or `std::memory_order` choice is introduced; `background_cpus` is a plain value carried through `SuiteManifest`/`StartOptions`/`Settings`. Existing worker start/rollback semantics are unchanged.

## Risks / Trade-offs

- **[Breaking settings schema]** Removing `worker_thread` invalidates existing `logging.json`/`metrics.json`/`tracing.json` files that carry it. → Document as a breaking change; `from_json` ignores unknown keys, so old files degrade to the default (empty pool) rather than hard-failing, but operators must move the affinity to the manifest.
- **[Precedence ambiguity]** If an app's local settings also tried to place background threads, the pool wins by construction (the per-subsystem field no longer exists). → No ambiguity remains; documented in the spec.
- **[Lost per-thread tuning]** Removing `worker_thread` drops the ability to name or prioritize an individual background thread via settings. → Accepted: background threads are affinity-only by design; hot threads still tune themselves.
- **[Chrono worker divergence]** `ChronoWorker` keeps its own placement, so an application with an embedded time base has a fifth placement source. → Explicitly out of scope; noted in the spec's affected list so it can be folded in later.

## Migration Plan

1. Land the manifest field and the `application.json` generation behind the new optional field (additive, no behavior change when absent).
2. Add `background_cpus` to `app::Settings` and apply it to the four background threads.
3. Remove the per-subsystem `worker_thread` fields and flags in the same change (breaking), so there is no release where two placement sources coexist.
4. Operators move background affinity from the three settings files into the manifest's `background_cpu_affinity`.

## Open Questions

_(none — all decisions that affect specs, approach, or task breakdown are resolved above.)_
