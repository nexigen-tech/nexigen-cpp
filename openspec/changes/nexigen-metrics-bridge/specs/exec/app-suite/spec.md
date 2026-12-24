# Spec Delta

## ADDED Requirements

### Requirement: Metrics bridge manifest section and generated config

`SuiteManifest` SHALL accept optional `metrics_bridge` with `process`, `probe_socket`, `probe_token_file`, `max_series` (128, 1–1024), `sample_interval_ms` (1000, 100–2000), `publish_interval_ms` (5000, 1000–60000), `detail`, `lifetime_stats`, and `threads` (`main`/`collector`/`logger`/`spool` `runtime::ThreadSpec`). When present `process` SHALL name a RootFG app; invalid bounds/dependencies reject. EM SHALL generate `metrics_bridge.json` with resolved placement/threads/limits and launch flags.

#### Scenario: Absent section leaves suite unchanged

- **WHEN** a valid manifest omits `metrics_bridge`
- **THEN** validation succeeds, no bridge config is generated, and no bridge process is launched

#### Scenario: Valid section generates config and launch args

- **WHEN** a manifest declares `metrics_bridge.process` naming a RootFG app with valid bounds and `threads`
- **THEN** `metrics_bridge.json` carries run-scoped service names, app_id, probe endpoint/token-file reference, intervals, max_series, profile flags, spool settings, resolved thread specifications, background pool, and resource limits, and the bridge launch command carries `--app-id`, `--telemetry-settings`, and `--config`

#### Scenario: Invalid section is rejected before launch

- **WHEN** `process` is missing/non-RootFG, `max_series`/intervals are out of range, a `threads` spec is invalid/non-subset, `FIFO`/`RR` lacks `allow_rt_priority` or has non-zero `cpu_quota_us`, or the bridge has dependency edges
- **THEN** validation fails with `InvalidArgument` and no process or supervisor starts

### Requirement: Metrics bridge placement and resource inheritance

`metrics_bridge.process` SHALL inherit existing `AppSpec`/`SuiteManifest` placement and limits: `cpus`/`resource_group.cpus`, `background_cpu_affinity`, and `resource_groups` (`cpu_quota_us`/`cpu_period_us`, `memory_limit_mb`, `memory_max_mb`, `working_dir`). EM SHALL reject non-subset bridge thread/background CPU sets, FIFO/RR roles without `allow_rt_priority` or with non-zero `cpu_quota_us`, and invalid `ThreadSpec` values before launch; generated config SHALL mirror resolved values.

#### Scenario: Bridge process inherits affinity and resource group

- **WHEN** the bridge app declares `cpus` or joins a resource group with CPU/memory budgets
- **THEN** launch applies child affinity, cgroup `cpu.max`/`memory.max`, `RLIMIT_AS`, and `working_dir`, and `metrics_bridge.json` mirrors those effective values read-only

#### Scenario: Bridge background pool and per-role CPU subsets are validated

- **WHEN** suite/app `background_cpu_affinity` or a `threads` role CPU set is declared
- **THEN** the resolved background pool and per-role CPU sets are subsets of the bridge app's allowed CPUs, exported as `NEXIGEN_BACKGROUND_CPUS` when applicable, and non-subsets reject with `InvalidArgument` before launch

#### Scenario: Per-role thread specs round-trip and reject invalid values

- **WHEN** a manifest declares valid `metrics_bridge.threads` specs and is serialized/parsed back, or declares an invalid name/CPU/policy/priority/mode
- **THEN** valid specs recover every field and invalid `ThreadSpec` values reject with `InvalidArgument` before launch

### Requirement: Metrics bridge infrastructure config

EM SHALL include resolved `time_base_segment` from `SuiteManifest.time_base_segment` and the generated suite telemetry profile path (`--telemetry-settings` directory containing `logging.json`/`metrics.json`) in `metrics_bridge.json`; absent time-base process/segment writes an empty segment treated as unattached. Generated config SHALL also carry resolved log/metrics service names and bridge profile flags; validation rejects inconsistent time-base binding per existing `SuiteManifest` rules.

#### Scenario: Time-base segment and telemetry profile are generated

- **WHEN** the suite binds `time_base.process` and a valid time-base segment
- **THEN** `metrics_bridge.json` contains the resolved `time_base_segment` and telemetry profile path, the profile directory contains `logging.json`/`metrics.json`, and bridge argv receives `--telemetry-settings`

#### Scenario: Absent time base produces empty segment

- **WHEN** the suite declares no `time_base.process`
- **THEN** `metrics_bridge.json` carries an empty `time_base_segment` and the bridge starts unattached to any time base without fabricating UTC

#### Scenario: Inconsistent time-base binding rejects before launch

- **WHEN** the manifest declares a segment without a named time-base process or names an unknown process
- **THEN** existing `SuiteManifest` validation fails with `InvalidArgument` before any bridge process starts
