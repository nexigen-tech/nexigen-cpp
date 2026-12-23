# Proposal

## Why

The four RootFG infrastructure daemons (`chronod`, `recd`, `sm`, `phmd`) do not share one runtime placement contract: `chronod` has `main_thread` but no background fallback or configurable memory lock, `sm` and `phmd` hard-code their main-thread placement and silently ignore `ThreadApplyReport`, and `recd` has no placement fields at all. The execution manager's resolved background CPU pool is not exported to RootFG daemons, so workers can end up on the wrong cores or share the real-time main core, and misconfigured placement is not consistently visible or fatal according to `best_effort`/`required` mode.

## What Changes

- Add the same `main_thread`, `bg_thread` (`nexigen::runtime::ThreadSpec`), and `lock_memory` configuration fields to all four RootFG daemon configs (`TimeBaseDaemonConfig`, `RecorderDaemonConfig`, `SmManifest`, `PhmManifest`). `bg_thread` becomes the fallback for all background, telemetry, schema, audit, storage, and spool workers; `sm.audit_thread` and `phm.fault_storage_thread` override it via `effective_thread_spec(worker, bg_thread)`.
- Preserve defaults (`sm`: `sm-arbitration` FIFO/85 best-effort, lock enabled; `phmd`: `phm-monitor` FIFO/80 best-effort, lock disabled; `chronod`/`recd`: empty main spec, lock enabled/disabled respectively). Reference production configs set `mode: required`; all policies `other`/`fifo`/`rr` and priorities `0` or `1..99` are supported, and invalid specs such as priority 200 fail validation with exit 1.
- Apply the uniform startup order: validate config, start telemetry/spool/workers with background placement, apply `main_thread`, attempt optional `mlockall`, then publish readiness/status and enter the main loop. `required` failures abort before readiness and main-loop services; `best_effort` failures inspect `ThreadApplyReport` and log `event=thread_spec_warning thread=main ...`, exposing `rt_sched_applied`/failure and `mlock_applied` in status/log instead of silently ignoring partial failures.
- Keep legacy placement overrides for `sm` (`--rt-core`, `--priority`, `EASY_SM_RT_CPU_MASK`) and `phmd` (`--core`, `--priority`) mapped field-by-field to `main_thread` with explicit CLI > environment > config > defaults precedence.
- Resolve worker affinity in daemons as `bg_thread.cpus` > exported `NEXIGEN_BACKGROUND_CPUS` > inherited process baseline (excluding `main_thread.cpus` when no explicit pool exists); the execution manager computes the resolved background pool from `AppSpec.background_cpu_affinity` (fallback `SuiteManifest.background_cpu_affinity`) and exports it to every RootFG application as a canonical `CpuSet` JSON array environment value.
- Wire RootFG daemons into the existing suite manifest resource envelope (`cpus`, `resource_group` memory/CPU/cgroup budgets, `working_dir`, `allow_rt_priority`) and provide a reference suite configuration that sets all four daemons uniformly; accounting cgroup ownership stays with `platform-status-snapshots`.
- Update modified specs: SM/PHM lifecycle and supervision placement requirements now follow `main_thread`; SM/PHM/chrono/recorder manifest specs add the new config fields with serialization, validation, and diagnostics scenarios; `exec/app-suite` adds RootFG `NEXIGEN_BACKGROUND_CPUS` export and precedence.

## Capabilities

### New Capabilities

- `tools/rootfg-daemon-runtime`: uniform runtime placement contract for the four RootFG daemons: common `ThreadSpec`/memory-lock config, defaults, startup ordering and report handling, background CPU selection, legacy override precedence, and resource-envelope integration.

### Modified Capabilities

- `sm/lifecycle`: arbitration-thread affinity and scheduler priorities follow configured `main_thread`; flusher and audit/background workers follow the effective background placement.
- `phm/supervision`: monitoring-thread pinning and priority follow configured `main_thread` with default FIFO priority 80.
- `sm/manifest`: `main_thread` and `lock_memory` fields, defaults, validation, and diagnostics.
- `phm/manifest`: `main_thread` and `lock_memory` fields, defaults, validation, and diagnostics.
- `chrono/time-base`: `bg_thread` and `lock_memory` fields alongside existing `main_thread`, with validation and diagnostics.
- `recorder/telemetry-capture`: `RecorderDaemonConfig` gains `main_thread`, `bg_thread`, and `lock_memory` with validation and diagnostics.
- `exec/app-suite`: the execution manager exports resolved `background_cpus` to RootFG applications via `NEXIGEN_BACKGROUND_CPUS` with validation and precedence.

## Impact

- **Modules/executables:** `runtime` vocabulary is reused without new public types; `chrono`, `recorder`, `sm`, and `phm` config headers/serializers/validators gain fields; `tools/nexigen-chronod`, `nexigen-recd`, `nexigen-sm`, `nexigen-phmd` startup code uses the common placement order; `exec` launch/child-setup code exports `NEXIGEN_BACKGROUND_CPUS`; reference suite/daemon config fixtures and docs change. No telemetry channel names, status snapshot layouts, or wire contracts are changed by this change (owned by `run-scoped-platform-channels`, `platform-status-snapshots`, and `platform-daemon-observability`).
- **Performance/latency/allocation:** Cold-path startup only. The change adds configuration parsing/validation, one `ThreadApplyReport` inspection, one optional `mlockall`, and environment parsing before readiness; no hot-path branches, per-record work, new threads, queues, locks, or atomics are introduced, so latency impact is 0 ns per hot-path operation. `nlohmann::json`, `std::string`, and diagnostics remain initialization-only and allocation-free hot paths stay unchanged.
