# Design

## Context

See `proposal.md` for motivation and the capability specs for the normative contract. Today `chronod` has `main_thread` and hard-codes `mlockall`, `sm` and `phmd` hard-code FIFO priorities (85 and 80) and their `ThreadSpec` application ignores `ThreadApplyReport`, `recd` has no placement fields, and `sm.audit_thread`/`phm.fault_storage_thread` are the only background specs. The execution manager already resolves a per-application background pool (`resolved_background_cpus`) and writes it to `application.json` for non-RootFG apps, but RootFG daemons receive no snapshot and therefore never see that pool.

This change builds on `platform-daemon-observability` (telemetry, spool, log/metric catalogues and startup ordering), and deliberately leaves status snapshots, application phase, health listeners and accounting cgroups to `platform-status-snapshots`, channel names to `run-scoped-platform-channels`, and the observer/probe to the future `nexigen-observe` work. All new operations are cold-path startup work; no hot path is modified.

## Goals / Non-Goals

**Goals:**
- One `ThreadSpec`-based configuration vocabulary (`main_thread`, `bg_thread`, `lock_memory`) for `chronod`, `recd`, `sm`, and `phmd` with backward-compatible defaults and strict validation.
- A uniform startup sequence: validate, start background/telemetry/spool/workers, apply `main_thread`, attempt memory locking, publish readiness, enter the main loop.
- Visible, structured outcomes from `ThreadApplyReport` and `mlockall`, with `required`/`best_effort` semantics and no silent partial failure.
- Consistent worker placement via `bg_thread`/named overrides and `NEXIGEN_BACKGROUND_CPUS` propagated by the execution manager to RootFG children.
- Reference suite/daemon configuration demonstrating all four daemons uniformly within the existing resource envelope.

**Non-Goals:**
- New status snapshot wire types, `ApplicationPhase`, PHM health listeners, `SessionTail`, or accounting cgroups (owned by `platform-status-snapshots`).
- Changing channel names to run-scoped form (owned by `run-scoped-platform-channels`).
- Changing telemetry spool/replay formats, log/metric catalogues, `EventProducer`/`SecurityEvent`, or `RecorderStatus` layout (`platform-daemon-observability`).
- New resource-limit mechanisms or changing `exec/resource-groups`/`exec/process-supervision` semantics; accounting cgroup ownership is out of scope.
- `nexigen-observe`/`nexigen-probe` specs or implementations.
- Adding RT scheduling to background workers beyond explicit `ThreadSpec` configuration.

## Decisions

### D1. Configuration vocabulary and defaults

Reuse existing `nexigen::runtime::ThreadSpec` and `CpuSet`; do not add new public types, enums, or modules. Add fields to the four cold-path config structs and their JSON/diagnostic implementations:

| Daemon | Config | Existing | Added | `main_thread` default | `bg_thread` default | `lock_memory` default |
|---|---|---|---|---|---|---|
| `chronod` | `TimeBaseDaemonConfig` (`--settings`) | `main_thread` | `bg_thread`, `lock_memory` | empty/inherit | empty/inherit | `true` |
| `recd` | `RecorderDaemonConfig` (`--config`) | none | `main_thread`, `bg_thread`, `lock_memory` | empty/inherit | empty/inherit | `false` |
| `sm` | `SmManifest` (`--config`) | `bg_thread`, `audit_thread` | `main_thread`, `lock_memory` | `name=sm-arbitration`, `fifo`, priority 85, `best_effort` | empty/inherit | `true` |
| `phmd` | `PhmManifest` (`--manifest`) | `bg_thread`, `fault_storage_thread` | `main_thread`, `lock_memory` | `name=phm-monitor`, `fifo`, priority 80, `best_effort` | empty/inherit | `false` |

- `main_thread`, `bg_thread`, and named worker specs (`sm.audit_thread`, `phm.fault_storage_thread`) are parsed with the existing `ThreadSpec` field rules: `name` ≤ 15 bytes without NUL; `cpus` as a `CpuSet` JSON array up to CPU 1023; `policy` `other`/`fifo`/`rr`; `priority` 0 for `other`, 1..99 for `fifo`/`rr`; `mode` `best_effort`/`required`.
- `sm` and `phmd` initialize `main_thread` to their current default spec in the struct, so an omitted field or partial JSON object keeps the existing default (absent fields do not erase defaults). `chronod` and `recd` default to an empty spec (inheritance).
- `lock_memory` is a plain `bool` in each config; omitted JSON keeps the struct default. `to_string()` and `std::format` include `main_thread`/`bg_thread`/`lock_memory` (and named worker specs where already present); JSON writers emit the fields and `from_json` remains tolerant, non-throwing, and all-or-nothing for a malformed spec.
- Strict config loaders (cold path) validate the raw thread-spec fields before creating runtime state using `parse_thread_spec_json` on a staging `ThreadSpec` seeded with the config's default/previous field value (same field-merge semantics as `from_json`), committing only on success; invalid fields such as priority 200 fail with `InvalidArgument` and the executable exits 1. `sm`/`phmd` validation functions also validate the final `main_thread`, `bg_thread`, and named worker specs so programmatic manifests cannot carry invalid values. Existing tolerant `from_json` tests continue to verify non-throwing behavior under `JSON_NOEXCEPTION=1`.
- Named workers resolve via `effective_thread_spec(named_worker, resolved_bg_thread)`: the named spec wins when `has_requests()` is true, otherwise the resolved background fallback applies; each worker applies the resulting spec on its own thread through existing `WorkerThread`/`ThreadApplyReport` mechanics.

Alternatives considered: a new shared placement config struct per process (duplicates four already-existing config surfaces and breaks per-daemon JSON paths); changing `ThreadSpec` defaults to FIFO (would change `core/thread-management` semantics and unrelated subsystems); YAML-only config (not supported; project uses JSON). Rejected.

### D2. Startup order, report handling, and exposed outcomes

Implement one cold-path sequence in each daemon (no new shared thread/queue/type):

1. Load and strictly validate the daemon config, including thread specs and `lock_memory` type.
2. Resolve the background fallback spec and worker affinity (D4). Start telemetry, spool, schema/audit/storage workers, and any heap-owning writers that must be covered by memory locking, with background placement applied before the main thread is moved. For `phmd`, create the fault-storage worker before main-thread placement (today it is created after `configure_realtime`); for `sm`, keep telemetry and audit before `configure_realtime`; for `chronod`, keep telemetry/spool/history/device setup before placement; `recd` has no auxiliary workers today, so its background step only resolves/validates.
3. Apply `main_thread` with `runtime::apply_thread_spec_self` into an `alignas(64)` on-stack `ThreadApplyReport`.
   - `required`: on any returned error, log a structured error (logger if already active, otherwise `OBS-BOOT` stderr), stop/close already-started bootstrap resources, and return exit 1 before readiness and before opening the daemon's main-loop control/state/recovery/watchdog channels, creating the recorder session, or publishing a time-base block.
   - `best_effort`: continue, but inspect the report. Any requested attribute present in `report.failed()` (for example scheduler `EPERM` while affinity applied) produces `event=thread_spec_warning thread=main requested=<mask> applied=<mask> failed=<mask> rollback_failed=<mask> first_error=<error> rt_sched_applied=<bool> rt_sched_failed=<bool>` through the daemon logging contour (or `OBS-BOOT` stderr before the contour exists). `rt_sched_applied` is true only when a scheduler was requested and did not fail; `rt_sched_failed` is true when a requested scheduler failed.
4. Attempt memory locking when `lock_memory` is true (D3). A failure logs `event=mlockall_failed` and leaves `mlock_applied=false`; it never aborts startup.
5. Log/record the runtime-placement summary (`rt_sched_applied`, `rt_sched_failed`, `mlock_applied`), then publish readiness/status and enter the main loop. `chronod` maps the observed report to existing `ServiceFlag::RtSchedApplied`/`ServiceFlag::MlockApplied` through `runtime_service_flags`; no new status snapshot fields are introduced here, so `sm`/`phmd`/`recd` expose the same field names in structured startup logs/self-log until `platform-status-snapshots` owns snapshot surfaces. Do not modify `RecorderStatus`.
6. Preserve the `platform-daemon-observability` ordering rule that telemetry and worker creation precede main RT placement. Bootstrap heap-owning objects that exist before placement (`chronod` history/device/telemetry allocations, `sm`/`phmd` telemetry/storage/audit workers) are constructed before the `mlockall` attempt so `MCL_CURRENT` covers them. For `recd`, required `main_thread` placement and optional `lock_memory` are applied after bootstrap validation and before session creation, so a required failure creates no session; the session writer and later allocations are covered by `MCL_FUTURE`. In every daemon the lock attempt still occurs before readiness and the main loop.

Per-daemon notes:
- `chronod`: keep `apply_daemon_runtime`/`runtime_service_flags` contract but pass `lock_memory` from config instead of hard-coded `true`; check `DaemonRuntimeReport::thread` after best-effort application. Create the shared-memory segment only after required placement succeeds, so required failure publishes no block.
- `sm`: remove the hard-coded `mlockall`/pin/FIFO assembly from `configure_realtime`; use `manifest.main_thread` (with legacy overrides) and `manifest.lock_memory`; open main node/state/control channels after placement succeeds; preserve 200 ms Waitset and audit thread order.
- `phmd`: replace `configure_realtime` pin+FIFO assembly with `manifest.main_thread` and `manifest.lock_memory`; move fault-storage worker startup ahead of main placement; keep `--verify-fault-log` telemetry/placement-free.
- `recd`: add placement application (including optional `lock_memory`) before session creation; required placement failure aborts before any session directory or readiness; log pre-session warnings/errors to stderr, then record the runtime summary into the self-log after the session exists; preserve config→CLI precedence. Later session objects are covered by `MCL_FUTURE`.

### D3. `lock_memory`

Use one uniform best-effort helper per daemon (or a small private cold-path function calling `::mlockall(MCL_CURRENT | MCL_FUTURE)` on Linux) gated strictly on the resolved `lock_memory` boolean. Defaults preserve current behavior: `chronod`/`sm` call it, `phmd`/`recd` skip it. A failed call logs `event=mlockall_failed` at warning level, sets `mlock_applied=false`, and continues; success sets `mlock_applied=true`. Place the attempt after required `main_thread` validation, after bootstrap allocations that should be locked, and before readiness; for `recd` this is before session creation (task 2.4), and the `MCL_FUTURE` flag covers the later session writer and recorder allocations. The main loop remains allocation-free on its hot path. `chronod` continues to map the result to `ServiceFlag::MlockApplied`.

### D4. Background CPU propagation and worker affinity

**Encoding (`NEXIGEN_BACKGROUND_CPUS`):** a compact JSON array of unsigned CPU ids, sorted ascending, emitted by existing `to_json(CpuSet)` (for example `[0,2,3]`; CPUs above 63 included unchanged up to 1023). No new encoding/parser type is required: daemons parse the environment string with `nlohmann::json::parse(text, nullptr, false)` and existing `parse_cpu_set_json` under `JSON_NOEXCEPTION=1`. Unset or empty string means "no exported pool"; malformed JSON, non-array, duplicate ids, or ids above 1023 log structured `event=background_cpus_invalid` warning and are ignored (fall through to baseline), never throwing.

**Execution manager export:** `resolve_suite_launch` already computes `options.background_cpus = resolved_background_cpus(manifest, spec)` (application `background_cpu_affinity`, else suite field). In child setup, after applying manifest `env` and before/with reserved identity variables, if the child is RootFG (`is_root_function_group(options.function_group)`):
- non-empty resolved pool: set `NEXIGEN_BACKGROUND_CPUS` to the canonical JSON array string, overriding inherited and manifest env values;
- empty resolved pool: `unsetenv("NEXIGEN_BACKGROUND_CPUS")` so a stale parent value cannot leak.
Non-RootFG launch behavior remains unchanged (`application.json` snapshot carries `background_cpus`). Existing manifest validation (`resolved background pool` subset of effective app/`resource_group` CPUs) is reused for RootFG entries.

**Daemon resolution order:** for each daemon, resolve the effective background fallback before starting workers:
1. non-empty `bg_thread.cpus()` (or a named worker's own CPU set when `effective_thread_spec` selects that worker);
2. valid non-empty `NEXIGEN_BACKGROUND_CPUS`;
3. inherited process baseline (`AppSpec.cpus` or `resource_group.cpus` applied by EM), with `main_thread.cpus` removed when no explicit pool exists and `main_thread.cpus` is non-empty (preserves current `sm`/`phmd` exclusion of the RT core).
If the difference in step 3 is empty, request no explicit pinning. Fold a resolved environment/baseline pool into a copy of `bg_thread` only when `bg_thread.cpus()` is empty, so named worker `effective_thread_spec` fallback retains configured name/policy and gains the resolved CPUs. Start all workers before applying `main_thread` affinity; workers thereby never inherit the main RT core, even when their own spec requests no affinity. Telemetry workers that accept a `background_cpus` parameter receive the resolved pool; typed `ThreadSpec` workers receive the effective spec.

### D5. Legacy overrides and validation

`nexigen-sm` and `nexigen-phmd` parse legacy numeric flags into `std::optional` values so presence is distinguishable from defaults. After config load and before startup validation:
- `sm`: explicit `--rt-core <mask>` sets `main_thread.cpus` from `CpuSet::from_core_mask(mask)`; otherwise valid `EASY_SM_RT_CPU_MASK` sets it. An explicit mask `0` produces an empty set (clears configured affinity). Explicit `--priority <n>` sets priority while preserving the configured policy (default FIFO 85); absent flags keep config/default. Priority applied to policy `other` yields invalid pair and exit 1.
- `phmd`: explicit `--core <mask>` and `--priority <n>` set only those `main_thread` fields; name/policy/mode stay config/default.
- Malformed numeric mask or invalid priority (for example 200) fails validation and exits 1 before readiness, with the existing invalid-scheduler diagnostic where applicable. Help/missing-value/unknown-flag usage still exits 2.
- `chronod` and `recd` have no legacy placement overrides; their placement comes only from JSON config (chronod CLI `--settings` remains).

### D6. Resource envelope and reference configuration

RootFG daemons are ordinary manifest apps, so existing `exec/resource-groups` and `exec/process-supervision` behavior applies unchanged: `AppSpec.cpus`/`resource_group.cpus` → pre-exec affinity; `resource_group.memory_limit_mb` → `RLIMIT_AS`; `cpu_quota_us`/`cpu_period_us` → cgroup v2 `cpu.max`; `memory_max_mb` → `memory.max`; `working_dir` → child `chdir`; `allow_rt_priority: true` preserves `CAP_SYS_NICE` (incompatible with non-root `uid`). A root EM launching RT RootFG daemons must set `allow_rt_priority: true`; for non-root EM runs or systems without CAP_SYS_NICE, operators grant RT via `RLIMIT_RTPRIO`, file capabilities, or systemd `LimitRTPRIO` instead (the existing child credential path skips the root capability drop for non-root executors). Without a grant, RT scheduling fails and follows `required`/`best_effort`. `cpu.max` is a CFS bandwidth control and does not throttle SCHED_FIFO/SCHED_RR. Accounting cgroups and snapshot ownership stay with `platform-status-snapshots`; no duplicate accounting spec or code is added.

Add a reference fixture at `examples/rootfg-runtime/` containing `suite.json`, `chronod.json`, `recd.json`, `sm.json`, `phm.json`: all four RootFG entries declare `main_thread`, `bg_thread`, `lock_memory`, `mode: required`, a non-empty suite `background_cpu_affinity`, explicit `cpus` and `resource_group` budgets/working dir, and `allow_rt_priority: true` without non-root `uid`; daemon configs set disjoint RT main cores, background pools via `bg_thread`, priorities preserving SM 85 / PHM 80, and lock defaults (`chronod`/`sm` true, `phmd`/`recd` false). Validate it through the existing manifest loader and config loaders.

### D7. Memory layout and concurrency

No new concurrent or atomic component is introduced. Existing cold-path layouts are reused unchanged:
- `CpuSet`: 128 B, `alignas(64)`, 16 × 64-bit words (CPUs 0..1023).
- `ThreadSpec`: 192 B, `alignas(64)`.
- `ThreadApplyReport`: 64 B, `alignas(64)`; populated once on the startup stack and immediately inspected/logged.
- Config structs remain cold-path value aggregates with no fixed wire layout; adding fields changes only their C++ size/offset and their JSON keys.

No new `std::atomic`, shard, ring, or `std::memory_order` operation is added by this change. Existing worker startup publication (`WorkerThread` report/ready flags using release/acquire) and telemetry spool atomics remain untouched, so sanitizer and allocation-trap behavior is unchanged. Startup reads `NEXIGEN_BACKGROUND_CPUS` and performs all parsing/validation/attribute syscalls before the main loop; no thread-spec or JSON work occurs in runtime loops.

## Risks / Trade-offs

- **Strict invalid-spec rejection can fail previously tolerated configs** → documented `InvalidArgument`/exit 1 behavior; tests cover raw JSON validation and unchanged tolerant ADL parsing; reference configs updated.
- **`mlockall` failure under low `RLIMIT_MEMLOCK`** → remains best-effort with `event=mlockall_failed` and `mlock_applied=false`; defaults preserve current daemons that already call it.
- **Environment leak of stale `NEXIGEN_BACKGROUND_CPUS`** → EM unsets the variable for empty pools; daemons ignore malformed values with a warning; reference tests cover inherited env override.
- **Worker placement ambiguity with named spec requesting only a name** → `effective_thread_spec` semantics remain authoritative (named spec wins if it requests anything); reference configs specify CPUs on both `bg_thread` and named workers where needed, and workers start before main RT affinity so they cannot inherit the RT core.
- **RT failure under a root EM without capability opt-in** → reference config sets `allow_rt_priority: true`; `required` fails visibly, `best_effort` logs structured warnings and continues.
- **Status surfaces differ across daemons** → only existing structured logs and `chronod` service flags are extended here; status snapshot fields remain for `platform-status-snapshots`, avoiding conflicting wire changes.
