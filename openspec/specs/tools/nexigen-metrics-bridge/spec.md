# tools/nexigen-metrics-bridge Specification

## Purpose
Defines `nexigen-metrics-bridge`, the unprivileged suite-managed host-metrics bridge that converts L1 `/proc`/`/sys` metrics and probe L2 batches into typed, labelled `nexigen::metrics` frames on the run-scoped `Metrics` service, with bounded cardinality, explicit gaps, COM self-observability, and shared spool/replay.

## Requirements

### Requirement: Tool packaging, build, and privilege boundary

`nexigen-metrics-bridge` SHALL build from `tools/nexigen-metrics-bridge/` with tool-local libraries and no installed headers, Linux and COM-only behind `NEXIGEN_BUILD_BRIDGE`, and SHALL link only downward public modules plus the shared `nexigen_probe_protocol` client library. It SHALL run unprivileged, perform only read-only host inspection, never spawn or elevate `nexigen-probe`, and require the probe only when L2 is configured.

#### Scenario: COM build includes bridge without probe server binary

- **WHEN** a Linux COM build configures with bridge enabled and `NEXIGEN_BUILD_PROBE=OFF`
- **THEN** `nexigen-metrics-bridge` builds from its tool directory with the shared probe protocol library and probe binary targets are absent

#### Scenario: COM-free and unprivileged boundary

- **WHEN** a COM-free build configures, or the bridge collects host metrics
- **THEN** the bridge target is omitted from COM-free builds and runtime uses only read-only opens, no capability elevation, and no probe spawn

### Requirement: Typed bounded catalog and publish conversion

The bridge SHALL use a fixed typed catalog and lazy registration under `max_series` (default 128, bounds 1–1024), meter `host` version `1`, labels `source/entity/cgroup/device`, `DescriptiveStatistics<ResetOnRead>` gauges with `last_value` + window stats, `ObservableCounter<uint64_t/double>` counters, `StateGauge` probe health, and opt-in `.lifetime` summaries. L1 samples 100–2000 ms and publishes 1000–60000 ms; probe batches coalesce latest while recording all points and emit explicit gaps.

#### Scenario: Gauge metric carries current value and window statistics

- **WHEN** the bridge samples an L1 gauge five times between publish ticks
- **THEN** one `DescriptiveStatistics` frame is published with `last_value` equal to the last sample and min/max/mean/stddev/count over the five samples

#### Scenario: Probe batch gaps and unknown metrics are explicit

- **WHEN** a probe batch contains a gap marker or a metric absent from the catalog
- **THEN** the gap is published as a gap frame with reason/bounds/lost count and the unknown metric increments the health counter without creating a series

#### Scenario: Series budget overflow is bounded

- **WHEN** a new series would exceed `max_series`
- **THEN** it is rejected, existing series remain intact, and the always-admitted `bridge.series.overflow_total` self-metric increases

### Requirement: Suite-managed configuration and recorder-gated launch

The bridge SHALL be configured by optional `metrics_bridge` in `SuiteManifest` with `process`, `probe_socket`, `probe_token_file`, `max_series`, `sample_interval_ms`, `publish_interval_ms`, `detail`, `lifetime_stats`, and per-role `threads`. EM SHALL validate bounds/placement/RootFG reference, generate resolved `metrics_bridge.json`, and launch only after fresh `RecorderStatus::Recording`; the bridge SHALL be non-gating and failures visible without failing RootFG.

#### Scenario: Missing section disables bridge

- **WHEN** a suite manifest omits `metrics_bridge`
- **THEN** no bridge config is generated and no bridge process starts

#### Scenario: Bridge waits for recorder readiness

- **WHEN** `metrics_bridge.process` is configured but `recd` has not reported a fresh `Recording` state
- **THEN** the bridge is not launched, RootFG startup is not blocked, and the awaiting state is visible

#### Scenario: Bridge receives run-scoped config and survives recorder loss

- **WHEN** `recd` reports Recording and launches the bridge
- **THEN** its argv/config carry run-scoped Log/Metrics services, `run_id`/`app_name`/`app_id`, generated EM state and PHM checkpoint/health services, probe settings, intervals, resolved thread placement/background pool/resource limits and spool path; later recorder loss buffers frames through the shared spool and replay without failing RootFG

### Requirement: Bridge reports lifecycle phases to the EM

Bridge SHALL create `app::ApplicationLifecycleReporter` on `com::Node` with generated `run_id`/`app_id`/`app_name`/`em_state_service`, publishing `Created`/`Initializing` before init, `Initialized` after required setup, `Running` when the collector loop is active, `Terminating`/best-effort `Terminated` on shutdown, and `Failed` with bounded reason on fatal failure; no periodic heartbeat. Reporter failures are counted/logged and never block startup, publish, shutdown, or EM lifecycle/restart.

#### Scenario: Bridge phases reach EM snapshot and log

- **WHEN** the bridge starts normally and reports `Created`, `Initializing`, `Initialized`, and `Running`
- **THEN** EM drains run-scoped `Nexigen/<run_id>/EM/State/<app>`, updates `SuiteStatusSnapshot` phase/`phase_reported` and `app_phase` logs, and sees no periodic duplicate phase event

#### Scenario: Shutdown and fatal failures report terminal phases

- **WHEN** the bridge stops normally or fails before readiness
- **THEN** normal shutdown reports `Terminating` then `Terminated`, fatal failure reports `Failed` with bounded detail, and EM retains process lifecycle/exit/restart ownership without gating RootFG

#### Scenario: Phase reporter failures stay bounded

- **WHEN** reporter creation or a phase publication fails
- **THEN** the failure is logged and counted in `bridge.em_report_failures_total`, startup/telemetry/shutdown continue, and no channel outside the configured run scope is opened

### Requirement: Bridge reports PHM health and checkpoints

Bridge SHALL open PHM supervision on generated `phm_checkpoint_service`/`phm_health_service` before spool/sinks/workers and fail startup if open fails. It SHALL report `HealthState` on transitions and publish ticks, plus checkpoint id `1` at fixed 1 Hz independent of sample/publish intervals: `Ok`, `Warning` live degradation, `Error` fatal failure after open, no `Critical` v1. Send failures are logged/counted and retried next tick; no default claim or group actuation opens.

#### Scenario: Health service and checkpoints reach PHM

- **WHEN** the bridge starts with valid generated services and runs at a 1 Hz checkpoint timer while publish is slower
- **THEN** PHM's listener on `Nexigen/<run_id>/PHM/<app_id>/health` receives a `HealthState` and its checkpoint listener on `Nexigen/<run_id>/PHM/<app_id>` receives checkpoint id `1` at 1 Hz; a manifest entry with checkpoint `1`, explicit `RestartProcess` and no `expected_uid` observes it without claims or SafeState escalation

#### Scenario: Degradation and recovery map to health states

- **WHEN** a configured time base is unavailable, probe L2 is unavailable, spool/read errors occur, `BestEffort` placement fails, or publish drops occur, then clear
- **THEN** the bridge reports `Warning` while degraded and `Ok` after recovery, refreshing the current state on each publish tick

#### Scenario: Fatal failure after open reports Error

- **WHEN** a required placement, provider/sink initialization, or fatal collect/publish failure occurs after the PHM channel opens
- **THEN** the bridge reports `Error` with bounded detail before non-zero exit, emits no `Critical`, and deliberate shutdown reports no error state

#### Scenario: PHM report failures are isolated

- **WHEN** health or checkpoint publication fails after the channels open
- **THEN** the failure is logged and counted in `bridge.phm.health_report_errors_total`/`bridge.phm.checkpoint_errors_total`, publication continues, and the next health or checkpoint tick retries

### Requirement: Bridge thread placement and background pool

`metrics_bridge.threads` SHALL configure per-role `runtime::ThreadSpec` (`main`, `collector`, `logger`, `spool`), defaulting to inherited placement/scheduling. Each started bridge worker SHALL apply its spec before its body; missing `logger`/`spool` CPUs SHALL fall back to resolved `background_cpu_affinity`/`NEXIGEN_BACKGROUND_CPUS`. `Required` failures SHALL abort startup; `BestEffort` failures SHALL log `event=thread_spec_warning`, increment `bridge.thread_spec_failed_total`, and continue.

#### Scenario: Default and per-role placement inherit and apply

- **WHEN** a config omits `threads` or sets per-role `cpus`/name/mode
- **THEN** omitted roles inherit process placement and explicit role specs are applied to each thread before its body, with `Required` failure aborting startup and `BestEffort` failure visible in logs and `bridge.thread_spec_failed_total`

#### Scenario: Background pool feeds logger and spool workers

- **WHEN** suite/app `background_cpu_affinity` or `NEXIGEN_BACKGROUND_CPUS` resolves a pool and `threads.logger`/`threads.spool` omit `cpus`
- **THEN** those workers receive the resolved pool as affinity via their extended configs, while explicit role CPUs override the pool

#### Scenario: Invalid placement fails before launch

- **WHEN** a role spec has an unknown role, invalid CPU id, invalid policy/priority/name/mode, or CPUs outside the bridge application's allowed CPU set
- **THEN** validation fails with `InvalidArgument` before any bridge process starts

### Requirement: Bridge scheduling and resource limits

`metrics_bridge.process` SHALL inherit `AppSpec`/`SuiteManifest` limits: `cpus`/`resource_group.cpus`, `background_cpu_affinity`, `allow_rt_priority`, and `resource_groups` (`cpu_quota_us`/`cpu_period_us` to `cpu.max`, `memory_limit_mb` to `RLIMIT_AS`, `memory_max_mb` to `memory.max`, `working_dir`); bridge SHALL not write cgroups. `FIFO`/`RR` threads require `allow_rt_priority` and non-zero quota SHALL reject; invalid CPU subsets/limits fail before launch.

#### Scenario: Resource group limits apply to the bridge process

- **WHEN** the bridge app joins a valid resource group with CPU quota, memory limits, and CPUs
- **THEN** EM applies cgroup `cpu.max`/`memory.max`, `RLIMIT_AS`, affinity, and working directory at launch, and generated bridge config mirrors the resolved limits without cgroup writes

#### Scenario: Memory limit below startup plan fails before publish

- **WHEN** the joined resource group sets `memory_limit_mb` below the documented startup allocation plan (including the capacity-derived registry block, ≈5 MiB at 128 and ≈32–34 MiB at 1024, plus spool and other allocations)
- **THEN** bridge startup exits non-zero with a structured stderr diagnostic before creating sinks or publishing frames

#### Scenario: RT scheduling requires opt-in and no CPU quota

- **WHEN** any bridge role requests `fifo`/`rr` with or without `allow_rt_priority` or with non-zero `cpu_quota_us`
- **THEN** a valid opt-in without CPU quota may launch, while missing `allow_rt_priority` or non-zero quota is rejected with `InvalidArgument` before launch

### Requirement: Bridge metrics provider and sink wiring

`nexigen-metrics-bridge` SHALL create `com::Node`, build a `ValidatedIceoryx2MetricSinkConfig` through its `Builder` (`app_id`, run-scoped `Nexigen/<run_id>/Metrics`, buffer), create `Iceoryx2MetricSink` and call `start()`. It SHALL bind `MetricProvider` from a validated provider config with `collect_interval=0`/`publish_unchanged=true`, create `host`/`1` and `bridge`/`1` meters, and publish window batches with `collect_now()` plus gap/unavailable frames on the collector thread.

#### Scenario: Provider and sink initialize in order before publication

- **WHEN** the bridge starts with a valid config, app_id, run-scoped Metrics service, and reachable transport
- **THEN** it creates the node, starts `Iceoryx2MetricSink` with a builder-produced `ValidatedIceoryx2MetricSinkConfig`, binds `MetricProvider` from a validated config with `collect_interval=0` and `publish_unchanged=true`, creates `host`/`1` and `bridge`/`1` meters, and registers catalog/self instruments before the first publish

#### Scenario: Window and gap frames publish on the collector thread

- **WHEN** the publish tick calls `MetricProvider::collect_now()` or a probe/L1 gap is converted
- **THEN** batch records publish through the sink as `MetricFrame`s with app_id, pid, and monotonic stamp, explicit gap/unavailable records use `publish_frame`/`publish_batch`, and no separate provider harvester thread is started

#### Scenario: Sink or provider failures fail startup before publication

- **WHEN** node creation, sink `start()`, existing service shape validation, or provider construction fails
- **THEN** startup reports `Failed`/non-zero with a structured OBS-BOOT diagnostic and publishes no frames or partially registered series

### Requirement: Bridge metric provider capacities and failure handling

Bridge `ValidatedMetricProviderConfig` capacities SHALL use fixed inventory `F_kind`: `max_meters=2`, `max_counters=F_counter` (six logger counters), `max_gauges=F_gauge`, `max_statistics=max_series+F_statistics`, `max_observable_counters=max_series+F_observable`, `max_states=max_series+F_states`, zero histograms. Builder validation or pre-registration failure exits with `InvalidArgument`/`BufferFull` before sink start; `bridge.*` stays outside `max_series`; publish errors are recorded.

#### Scenario: Derived capacities admit catalog and self-series

- **WHEN** the bridge builds its provider configuration for a valid `max_series`
- **THEN** capacities match `F_kind` plus `max_series` headroom for statistics/observable counters/states, zero histograms and two meters, `validate()` succeeds, all fixed/self instruments register, and the startup memory plan fits the derived block

#### Scenario: Exhausted capacity or invalid provider config fails fast

- **WHEN** derived capacities fail validation or pre-registration exhausts a meter/instrument kind
- **THEN** startup fails with `InvalidArgument`/`BufferFull` naming the capacity or instrument, opens no partial publication path, and keeps `bridge.*` outside the user `max_series` budget

#### Scenario: Harvest or frame publication failure stays visible

- **WHEN** `collect_now()` or `publish_frame`/`publish_batch` returns an error
- **THEN** the bridge logs the failure and increments the corresponding `bridge.publish.dropped_total`/self counter instead of silently losing the window

### Requirement: Bridge logging and telemetry profile integration

`nexigen-metrics-bridge` SHALL load `logging.json`/`metrics.json` via `logging::load_logging_settings` and `metrics::load_metrics_settings` from `--telemetry-settings`, apply profile level/throttle/spam/sink settings, override run-scoped services/app_id/worker specs, build `ValidatedIceoryx2LoggerConfig` via builder, and initialize `Iceoryx2Logger` with the `bridge` meter and optional spool. Logs use only `nexigen::logging`; invalid config fails before publishing with OBS-BOOT stderr.

#### Scenario: Logging profile feeds Iceoryx2Logger configuration

- **WHEN** the bridge starts with a generated suite telemetry profile
- **THEN** it loads `logging.json`/`metrics.json` through the Nexigen settings loaders, applies profile level/throttle/spam and sink settings, overrides run-scoped `Nexigen/<run_id>/Log`/`Metrics`, app_id, and effective worker specs, and initializes `Iceoryx2Logger` with the `bridge` meter and optional spool

#### Scenario: Invalid profile or logger config fails before publishing

- **WHEN** profile diagnostics cannot be resolved or the resulting service/config is invalid, or an existing log service has an incompatible shape
- **THEN** startup reports `Failed`/non-zero with a structured OBS-BOOT stderr diagnostic and starts no publication worker

#### Scenario: Runtime logs use only the Nexigen logging infrastructure

- **WHEN** lifecycle, degradation, reconnect, or placement warnings are emitted after initialization
- **THEN** they are emitted through `Iceoryx2Logger`/`LogFrame` on the run-scoped Log service, no private log file is created, and no direct `std::cerr` runtime path is used

### Requirement: Bridge telemetry spool lifecycle

`TelemetrySpool` optional shared spool SHALL build a `ValidatedTelemetrySpoolConfig` (`path`, `max_bytes`, effective `worker_thread`) through its nested `Builder`/validated JSON and open it before sink/logger initialization, feeding both; open failure reports a warning/self-metric and continues live; shutdown flushes/quiesces sinks and closes the spool; appended/replayed/dropped counters feed `bridge.*` and logs.

#### Scenario: Shared spool opens before sinks and feeds both

- **WHEN** spool settings are configured and the path is writable
- **THEN** the bridge opens `TelemetrySpool` with worker placement before starting metric sink/logger, passes the borrowed spool to both, and buffers/replays frames when recorder heartbeat is stale

#### Scenario: Spool open failure degrades without stopping live publication

- **WHEN** the configured spool path cannot be opened or validated
- **THEN** the bridge reports a warning/self-metric and continues live publication without the spool, and shutdown still stops cleanly

#### Scenario: Spool counters and shutdown are observable

- **WHEN** the spool appends, replays, or drops records and the bridge shuts down
- **THEN** appended/replayed/dropped counters feed `bridge.*`/logs, sinks flush/quiesce, and the spool closes in order

### Requirement: Bridge time-base and timestamp contract

`nexigen-metrics-bridge` SHALL use `nexigen::chrono` only. Non-empty `time_base_segment` attaches at startup and retries at most 1 Hz on cold collector ticks until success; empty segment does nothing. Failures use monotonic time with `utc_resolved=false`, warn on transition, and count `bridge.time_base_errors_total` per attempt; detach at stop only if attached. `t_mono_ns`/gap bounds are canonical; probe `t_utc_ns`/`utc_valid_bits` are ignored; no wall-clock or fabricated UTC.

#### Scenario: Time base attaches and resolves UTC when available

- **WHEN** `metrics_bridge.json` carries a non-empty segment and the published time base becomes available and calibrated
- **THEN** the bridge attaches `chrono::TimeBaseClock` before sampling (retrying at most 1 Hz if late), `MetricBatchSnapshot.utc_resolved` is true where canonical time is covered, it stops retrying after success, and detaches on shutdown

#### Scenario: Missing or corrupt time base stays monotonic-only

- **WHEN** the segment is empty, or a non-empty segment is missing, corrupt, or uncalibrated
- **THEN** empty skips attach/retry/warnings; a non-empty failure continues monotonic timestamps with `utc_resolved=false`, warns on transition, counts each failed attach, retries at most once per second until first success, fabricates no UTC, opens no wall-clock fallback, and does not detach/reattach while attached-but-unresolved

#### Scenario: L1 and probe timestamps preserve the canonical domain

- **WHEN** L1 samples, probe batches, or probe gap markers arrive with `t_mono_ns`/gap bounds and optional `t_utc_ns`/`utc_valid_bits`
- **THEN** timestamps use `chrono::StampSource`/`chrono::Timestamp` (CLOCK_MONOTONIC_RAW), probe `t_mono_ns` and gap start/end/lost_count map to metric records without wall-clock substitution, `t_utc_ns`/`utc_valid_bits` are ignored in v1, and out-of-order/invalid bounds produce a gap/drop

#### Scenario: Provider window stamps use the same time contract

- **WHEN** `collect_now()` produces a `MetricBatchSnapshot`
- **THEN** its `stamp` and optional `utc_ns` come from `chrono::Timestamp`/`TimeBaseClock`, and the metric sink carries that monotonic stamp into `MetricFrame.timestamp_ns`

### Requirement: COM-only self-observability and shared spool

The bridge SHALL publish its self-logs only through `Iceoryx2Logger`/`LogFrame` on the run-scoped `Log` service and its fixed `bridge.*` self-metrics through its `Metrics` provider on the run-scoped `Metrics` service; it SHALL NOT create a private persistent self-log file. Both sinks SHALL use the shared `TelemetrySpool`/replay when recorder heartbeat is stale, and startup/runtime failures SHALL degrade visibly with redacted credentials.

#### Scenario: Recorder persists bridge logs and self-metrics

- **WHEN** the bridge starts and runs while `recd` is recording
- **THEN** bridge lifecycle logs arrive as `LogFrame`s and `bridge.*` self-metrics arrive as `MetricFrame`s in the session, and no metrics_bridge.jsonl file exists

#### Scenario: Recorder outage buffers then replays

- **WHEN** recorder heartbeat becomes stale after the bridge started
- **THEN** bridge logs and metrics are spooled within the configured budget and replayed in sequence after Recording returns, with dropped/replayed counters visible
