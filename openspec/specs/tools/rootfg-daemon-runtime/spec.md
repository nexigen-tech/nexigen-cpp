# tools/rootfg-daemon-runtime Specification

## Purpose

Defines the uniform runtime placement contract for the four RootFG infrastructure daemons (`chronod`, `recd`, `sm`, `phmd`): common thread and memory-lock configuration, defaults, startup application order, failure reporting, background CPU selection, legacy override precedence, and resource-envelope integration.

## Requirements

### Requirement: Uniform RootFG runtime configuration

Every RootFG daemon (`chronod`, `recd`, `sm`, `phmd`) SHALL expose `main_thread`, `bg_thread` (`nexigen::runtime::ThreadSpec`), and `lock_memory` in its JSON configuration. `ThreadSpec` SHALL accept `name`, `cpus` (`CpuSet` up to CPU 1023), `policy` (`other`/`fifo`/`rr`), `priority` (0 for `other`; 1..99 for FIFO/RR), and `mode` (`best_effort`/`required`). Invalid specs such as priority 200 SHALL fail validation and startup with exit 1.

#### Scenario: Thread specs round-trip and render

- **WHEN** `chronod`, `recd`, `sm`, and `phmd` configs carry valid `main_thread`/`bg_thread` fields including CPU 1023, `rr`, priority 99, and `required`
- **THEN** every field survives JSON round-trip without exceptions, `to_string()` names the fields, and `std::format` equals `to_string()`

#### Scenario: Documented defaults preserve behavior

- **WHEN** a daemon config omits `main_thread`, `bg_thread`, and `lock_memory`
- **THEN** `sm` resolves `sm-arbitration` FIFO priority 85 best-effort with memory locking enabled, `phmd` resolves `phm-monitor` FIFO priority 80 best-effort with locking disabled, `chronod` inherits an empty main spec with locking enabled, and `recd` inherits empty main/background specs with locking disabled

#### Scenario: Invalid thread priority is rejected

- **WHEN** a config declares `main_thread` or `bg_thread` with priority 200, FIFO priority 0, or an unknown policy
- **THEN** loading or validation fails with `InvalidArgument`, startup exits 1, and no readiness is published

#### Scenario: Hostile thread JSON leaves values unchanged

- **WHEN** non-throwing JSON parsing receives a non-object, wrong-typed `cpus`, or an invalid policy/priority under `JSON_NOEXCEPTION=1`
- **THEN** the destination keeps its previous values and no exception escapes

### Requirement: Named workers inherit the background fallback

`bg_thread` SHALL be the fallback specification for every background, telemetry, schema, audit, storage, and spool worker. `sm.audit_thread` and `phm.fault_storage_thread` SHALL override it through `effective_thread_spec(worker, bg_thread)`, selecting the worker spec when it requests any attribute and `bg_thread` otherwise. Empty specs SHALL preserve inherited attributes, and each named worker SHALL apply its effective spec on its own thread before work.

#### Scenario: Audit spec overrides the background fallback

- **WHEN** `sm.audit_thread` names one CPU and `bg_thread` names another
- **THEN** the audit worker runs on the `audit_thread` CPU

#### Scenario: Empty worker spec inherits background placement

- **WHEN** `sm.audit_thread` or `phm.fault_storage_thread` is empty and `bg_thread` requests CPUs or scheduler attributes
- **THEN** the worker applies the effective `bg_thread` specification before its first work

#### Scenario: Empty specs preserve inherited placement

- **WHEN** both the named worker spec and `bg_thread` are empty
- **THEN** the worker applies no attributes and keeps its inherited placement

### Requirement: RootFG daemon startup placement order

Each RootFG daemon SHALL validate config, start telemetry, spool, and workers with `bg_thread` or resolved background affinity before real-time main-thread placement, then apply `main_thread`, attempt `lock_memory`, publish readiness/status, and enter its main loop. A `required` failure SHALL abort with exit 1 after stopping bootstrap resources and before readiness or main-loop services; a `best_effort` failure SHALL continue only after inspecting `ThreadApplyReport`.

#### Scenario: Workers start before RT placement and readiness follows it

- **WHEN** a RootFG daemon starts successfully with both background and main-thread placement configured
- **THEN** telemetry, spool, and worker threads are created with background placement before `main_thread` is applied, and readiness/status publication and the main loop happen only after `main_thread` succeeds

#### Scenario: Required failure aborts before readiness and main services

- **WHEN** `main_thread` has `mode: required` and a requested name, affinity, or scheduler attribute cannot be applied
- **THEN** the daemon stops bootstrap workers, exits 1, publishes no readiness, opens no main-loop control/state services, and publishes no time-base block

#### Scenario: Best-effort failure is inspected and visible

- **WHEN** `main_thread` has `mode: best_effort` and a requested attribute such as FIFO scheduling fails while affinity succeeds
- **THEN** the daemon continues running, inspects `ThreadApplyReport`, logs `event=thread_spec_warning thread=main ...`, and exposes the failed scheduler state

#### Scenario: Invalid configuration exits before startup work

- **WHEN** a daemon configuration fails validation, including an invalid thread spec
- **THEN** the daemon exits 1 before starting telemetry, spool, workers, or services

### Requirement: Runtime placement reporting and status flags

Each daemon SHALL inspect `ThreadApplyReport` for every `main_thread` application instead of discarding it. Best-effort partial failures SHALL log structured `event=thread_spec_warning thread=main` with requested/applied/failed/rollback-failed masks and first error. Daemons SHALL expose `rt_sched_applied` (true only when a requested scheduler applied), failure state, and `mlock_applied` in status/logs; `chronod` SHALL set `ServiceFlag::RtSchedApplied` and `ServiceFlag::MlockApplied`.

#### Scenario: SM best-effort FIFO failure is reported

- **WHEN** `nexigen-sm` has a best-effort FIFO `main_thread`, affinity succeeds, and scheduler application returns `EPERM`
- **THEN** it emits `event=thread_spec_warning thread=main` with the report masks and first error, reports `rt_sched_applied=false` and the scheduler failure, and continues to readiness

#### Scenario: PHM best-effort partial failure is reported

- **WHEN** `nexigen-phmd` receives a partial best-effort `main_thread` result
- **THEN** the report is inspected, the warning event names `thread=main`, and the failure is visible in status or structured logs instead of being ignored

#### Scenario: Chronod publishes applied runtime flags

- **WHEN** `nexigen-chronod` applies a requested `main_thread` scheduler and memory lock
- **THEN** its service flags carry `rt_sched_applied` and `mlock_applied` matching the observed report

#### Scenario: Required failure is logged as an error

- **WHEN** a required `main_thread` attribute fails
- **THEN** the daemon logs a structured error naming `thread=main` and exits 1 before readiness

### Requirement: Optional memory locking behavior

Each RootFG daemon SHALL call `mlockall(MCL_CURRENT | MCL_FUTURE)` only when `lock_memory` is true, and SHALL treat failure as non-fatal: it SHALL emit `event=mlockall_failed` and report `mlock_applied=false`. Defaults SHALL preserve current behavior (`chronod` and `sm` true; `phmd` and `recd` false). Setting `lock_memory` false SHALL skip the call and report `mlock_applied=false`.

#### Scenario: Enabled memory lock failure is non-fatal

- **WHEN** `chronod` or `sm` starts with `lock_memory: true` and `mlockall` fails
- **THEN** it logs `event=mlockall_failed`, reports `mlock_applied=false`, and continues startup and readiness

#### Scenario: Disabled memory lock skips mlockall

- **WHEN** `phmd` or `recd` omits `lock_memory` or explicitly sets it to false
- **THEN** no `mlockall` call is made and `mlock_applied` is false

#### Scenario: Successful memory lock is reported

- **WHEN** a daemon with `lock_memory: true` successfully locks its pages
- **THEN** its status or startup log reports `mlock_applied=true` and `chronod` sets the matching service flag

### Requirement: Legacy RootFG placement overrides

`nexigen-sm` SHALL map explicit `--rt-core` and `--priority` arguments and `EASY_SM_RT_CPU_MASK` onto `SmManifest::main_thread`; `nexigen-phmd` SHALL map explicit `--core` and `--priority` arguments onto `PhmManifest::main_thread`. Precedence SHALL be explicit CLI, then environment override, then config, then defaults, applied field by field; other `main_thread` fields (`name`, `policy`, `mode`) SHALL keep their config/default values. Invalid resulting priorities SHALL exit 1 before readiness.

#### Scenario: SM CLI overrides config fields

- **WHEN** `sm.json` configures `main_thread` with a name, policy, CPUs, and priority and the CLI supplies `--rt-core` and `--priority`
- **THEN** the CLI CPU set and priority override only those `main_thread` fields while the configured name, policy, and mode remain

#### Scenario: SM environment mask fills the absent CLI mask

- **WHEN** `EASY_SM_RT_CPU_MASK` is set and `--rt-core` is not supplied
- **THEN** the environment mask overrides the configured `main_thread.cpus`, and an explicit `--rt-core` overrides the environment mask

#### Scenario: PHM legacy flags override config fields

- **WHEN** `nexigen-phmd` starts with `--core` or `--priority` and a manifest carrying `main_thread`
- **THEN** the supplied fields override the manifest `main_thread` field by field and the remaining fields stay configured

#### Scenario: Legacy invalid priority remains fatal

- **WHEN** `sm` or `phmd` receives legacy priority 200
- **THEN** startup exits 1 with an invalid scheduler diagnostic before readiness

### Requirement: Background CPU resolution in RootFG daemons

RootFG daemons SHALL resolve worker affinity in precedence order: non-empty `bg_thread.cpus`, then `NEXIGEN_BACKGROUND_CPUS`, then the inherited process baseline (`AppSpec.cpus` or `resource_group.cpus`). `NEXIGEN_BACKGROUND_CPUS` SHALL use `CpuSet` JSON array encoding; malformed values SHALL be ignored with a warning. When no explicit pool exists and `main_thread.cpus` is non-empty, the worker baseline SHALL exclude `main_thread.cpus`.

#### Scenario: Background thread spec wins over environment pool

- **WHEN** `bg_thread.cpus` names CPUs and `NEXIGEN_BACKGROUND_CPUS` names a different valid pool
- **THEN** all background, telemetry, schema, audit, storage, and spool workers use `bg_thread.cpus`

#### Scenario: Exported environment pool applies to workers

- **WHEN** `bg_thread.cpus` is empty and `NEXIGEN_BACKGROUND_CPUS="[0,2,4]"` is present
- **THEN** workers resolve CPUs 0, 2, and 4 from the environment without throwing

#### Scenario: Malformed environment pool is ignored visibly

- **WHEN** `NEXIGEN_BACKGROUND_CPUS` contains a duplicate CPU, an ID above 1023, or non-array JSON
- **THEN** the daemon emits a structured warning, treats the pool as absent, and falls back to the inherited baseline

#### Scenario: RT core is excluded from implicit worker placement

- **WHEN** neither `bg_thread.cpus` nor `NEXIGEN_BACKGROUND_CPUS` supplies a pool and `main_thread.cpus` is non-empty
- **THEN** workers resolve the inherited process baseline minus `main_thread.cpus` and are started before `main_thread` affinity is applied

#### Scenario: Inherited baseline is the final fallback

- **WHEN** no background spec, environment pool, or main-thread CPU set is supplied
- **THEN** workers keep the process's inherited affinity from the suite launch envelope

### Requirement: RootFG resource envelope and reference configuration

RootFG daemons SHALL launch as ordinary manifest applications under the existing suite resource envelope: effective `cpus`, `memory_limit_mb` as `RLIMIT_AS`, `cpu_quota_us`/`cpu_period_us` as cgroup v2 `cpu.max`, `memory_max_mb` as `memory.max`, `working_dir`, and `allow_rt_priority`. RT daemons under a root EM SHALL set `allow_rt_priority: true`; non-root `uid` remains incompatible. `cpu.max` does not throttle RT. The reference suite SHALL configure all four daemons uniformly.

#### Scenario: Reference suite configures all four daemons

- **WHEN** the reference suite manifest and daemon configs are validated
- **THEN** `chronod`, `recd`, `sm`, and `phmd` each declare `main_thread`, `bg_thread`, `lock_memory`, `mode: required`, background pool/resource-group limits, and the RT daemons declare `allow_rt_priority: true` without a non-root `uid`

#### Scenario: RootFG daemon receives suite limits before exec

- **WHEN** a RootFG daemon entry joins a resource group with CPUs, memory limit, working folder, and cgroup budgets
- **THEN** the child gets the restricted affinity, `RLIMIT_AS`, working directory, `cpu.max`, and `memory.max` before `exec`

#### Scenario: RT daemon capability is opt-in

- **WHEN** a RootFG daemon requests an RT `main_thread` policy under a privileged EM without `allow_rt_priority: true`
- **THEN** `CAP_SYS_NICE` is dropped and startup follows the configured `required`/`best_effort` failure semantics

#### Scenario: CPU quota does not throttle RT placement

- **WHEN** a RootFG daemon runs SCHED_FIFO under a configured `cpu_quota_us`/`cpu_period_us` budget
- **THEN** cgroup `cpu.max` applies to CFS bandwidth only and does not replace or throttle its RT scheduling policy

#### Scenario: Non-root deployment grants RT through OS facilities

- **WHEN** the execution manager runs without root or the deployment grants RT through `RLIMIT_RTPRIO`, capabilities, or systemd
- **THEN** RT RootFG daemons rely on those operating-system grants and follow their configured `required`/`best_effort` semantics without requiring root `allow_rt_priority`
