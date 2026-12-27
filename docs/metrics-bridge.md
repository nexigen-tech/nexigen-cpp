# Metrics bridge (`nexigen-metrics-bridge`)

`nexigen-metrics-bridge` is the suite-managed, unprivileged process that
converts bounded host L1 facts (`/proc`/`/sys`) and optional probe L2 batches
into typed `nexigen::metrics` frames on the run-scoped
`Nexigen/<run_id>/Metrics` service. It is the sole unprivileged client of the
probe protocol and never spawns or elevates `nexigen-probe`.

## Build and privilege boundary

- Build option `NEXIGEN_BUILD_BRIDGE` defaults to `ON` on Linux with COM and
  tools enabled; COM-free/non-Linux/tools-off trees force it `OFF`.
- The executable is built from `tools/nexigen-metrics-bridge/`; it installs no
  headers, links only downward public modules plus `nexigen_probe_protocol`,
  and builds with `NEXIGEN_BUILD_PROBE=OFF`.
- Host reads are read-only under injectable `/proc` and `/sys` roots; the
  bridge makes no capability requests, writes no cgroup files, and never opens
  a private metrics/log file. L1 parsing lives in the shared build-tree-only
  `tools/host-facts/` layer (`nexigen_host_facts`, ADR 0106); `L1Collector` is
  a thin adapter that preserves the 37 metric names/kinds/units/labels, detail
  caps, ordering and availability/missing/malformed masks unchanged. The probe socket/token are only used when
  `probe_socket` is configured, and token paths are redacted in diagnostics.

## Suite manifest and generated config

An optional `metrics_bridge` section in `SuiteManifest` enables the bridge:

```json
"metrics_bridge": {
  "process": "metrics_bridge",
  "probe_socket": "/run/nexigen-probe/probe.sock",
  "probe_token_file": "/etc/nexigen/probe.token",
  "max_series": 128,
  "sample_interval_ms": 1000,
  "publish_interval_ms": 5000,
  "detail": false,
  "lifetime_stats": false,
  "threads": {
    "collector": {"name": "bridge-col", "cpus": [2], "mode": "best_effort"},
    "logger": {"name": "bridge-log", "mode": "best_effort"},
    "spool": {"name": "bridge-spool", "mode": "best_effort"}
  }
}
```

`process` must name a RootFG `apps[]` entry; dependency edges to or from the
bridge are rejected before launch. `max_series` is bounded to 1–1024,
`sample_interval_ms` to 100–2000 and `publish_interval_ms` to 1000–60000.
Per-role `ThreadSpec`s validate through `runtime::ThreadSpec::validate()`;
explicit role CPUs must be subsets of the bridge application's allowed CPUs,
`FIFO`/`RR` requires `allow_rt_priority: true` without a non-zero resource-group
`cpu_quota_us`, and `logger`/`spool` roles without explicit CPUs inherit the
resolved `background_cpu_affinity`/`NEXIGEN_BACKGROUND_CPUS` pool. The bridge
process inherits all existing `AppSpec`/`ResourceGroupConfig` limits; the
bridge never writes cgroups.

EM writes `<instance_dir>/settings/metrics_bridge.json` before launch with
run-scoped `metrics_service`/`log_service`, `run_id`/`app_name`/`app_id`,
`em_state_service` (`Nexigen/<run_id>/EM/State/<app_name>`),
`phm_checkpoint_service` (`Nexigen/<run_id>/PHM/<app_id>`),
`phm_health_service` (`<phm_checkpoint_service>/health`), probe settings,
cadence, `max_series`, profile flags, `<instance_dir>/telemetry-spool` and its
16 MiB budget, resolved effective `threads`, `background_cpus`, `cpus`,
`resource_group`, `allow_rt_priority`, mirrored limits (`cpu_quota_us`,
`cpu_period_us`, `memory_limit_mb`, `memory_max_mb`, `working_dir`), the
resolved `time_base_segment` (empty when no time base process exists), and the
suite telemetry profile directory (`logging.json`/`metrics.json`). The bridge
argv receives `--app-id`, `--telemetry-settings <profile-dir>` and
`--config <instance_dir>/settings/metrics_bridge.json` while preserving
manifest arguments.

## Recorder gating and non-gating supervision

The EM tracks the bridge as an optional, non-gating RootFG process and starts
it only after a fresh `RecorderStatus::Recording` heartbeat (2 s TTL). Until
then it stays unstarted with `event=metrics_bridge_awaiting_recorder` and
`StateClient::awaiting_recorder() == true`, while mandatory processes and
`RootFG:Startup`/`Run` confirmation proceed normally. After launch, a bridge
failure, restart or degradation never fails RootFG. If the bridge exits while
RootFG is active, `StateClient` mirrors the optional recorder retry: a fresh
recorder heartbeat schedules a bounded bridge retry at `restart_delay_s`
(`event=metrics_bridge_retry_scheduled`), while a stale heartbeat leaves it
awaiting the recorder again; exhausted retries log
`event=metrics_bridge_degraded reason=retry_exhausted` without gating RootFG.
Recorder loss after startup leaves the bridge running and buffers its frames
in the shared telemetry spool.

## Typed catalog, L1 and L2

The authoritative registry of host metric names, kinds, units, label schemas,
status and owners is [quality/host-metrics.tsv](../quality/host-metrics.tsv)
(ADR 0105, platform contract `host-metric-catalog`), enforced by
`cmake/check_host_metrics_catalog.py` against the emitted bridge/probe
descriptors.

- The fixed catalog uses meter `host`/`1` for L1/L2 series and the validated
  config `bridge_meter`/`bridge_meter_version` (`bridge`/`1`) for self-metrics;
  self-series names derive from the validated `bridge_self_series_prefix`
  (`bridge.`). Labels are `source`, `entity`, `cgroup`, `device`; entity `host`
  and labels are bounded by `MetricLabels`.
- Base L1 families are `cpu`, `memory`, `disk`, `net`, `thermal`, `power`;
  gauge-like values use `DescriptiveStatistics<SingleThreaded, Readable,
  ResetOnRead>` (current value in `last_value`, min/max/mean/stddev/count over
  the publish window), monotonic values use `ObservableCounter<uint64_t>` or
  `ObservableCounter<double>`, and opt-in `lifetime_stats` adds `.lifetime`
  `Cumulative` summaries.
- `detail: true` admits bounded per-CPU/IRQ/device/interface/sensor families
  under fixed `DetailFamilyCaps`: 64 per-CPU entries (`cpu.usage_percent`,
  `cpu.user_percent`, `cpu.system_percent`, `cpu.iowait_percent`,
  `cpu.steal_percent`, `cpu.time_seconds`), IRQ/softirq totals
  (`irq.interrupts_total`, `softirq.count_total`), 16 disks (`disk.read_bytes`,
  `disk.write_bytes`, `disk.io_millis`), 16 network interfaces
  (`net.{rx,tx}_{bytes,errors,dropped}`), 16 thermal zones, and 16 power
  sensors (shared between battery/hwmon/RAPL detail; RAPL zones emit
  `power.rapl_energy_uj` from `/sys/class/powercap/intel-rapl*/energy_uj`), plus
  fixed inventory-derived gauges `inventory.cpu_count`, `inventory.disk_count`,
  `inventory.net_interface_count`, `inventory.thermal_zone_count`, and
  `inventory.power_sensor_count` derived from the capped inventory. Base
  disk/net/thermal aggregates cover all parsed entries while power sensor
  iteration is bounded to the same cap. The fixed batch holds 768 samples so
  every capped detail family fits without dropping later sources. L1 sources report
  availability and errors; missing, malformed or partial files degrade their
  source visibly without zero-filling samples.
- Probe L2 maps PMU/resctrl/eBPF/NVMe/GPU series by source, records every
  finite point into the window statistics, coalesces to the latest value per
  publish tick, and counts coalesced/dropped points. Probe health maps to
  `StateGauge` (`probe.lifecycle`, `probe.source.state`). Unknown metrics are
  dropped and counted, never auto-created.
- Probe gaps map `ProbeGapReason` to `MetricGapReason` and publish explicit
  gap frames (`validity=Gap`, `gap_reason`, `gap_start_ns`, `gap_end_ns`,
  `lost_count`) through `publish_frame`/`publish_batch`. Invalid/out-of-order
  bounds become a bounded `SourceUnavailable`/`InvalidSample` gap.

## Fixed inventory capacities and memory plan

One constexpr inventory `F_kind` drives registration and provider capacities:

| Field | Value |
|---|---:|
| `meters` | 2 |
| `counters` (six logger counters) | 6 |
| `gauges` | 0 |
| `statistics` | 0 |
| `observable_counters` | 19 |
| `states` | 1 |

A `ValidatedMetricProviderConfig` is derived through its nested `Builder` with
grouped `MetricCapacityConfig capacity()` as `collect_interval() = 0`,
`publish_unchanged() = true`, `capacity().max_meters = 2`,
`capacity().max_counters = F_counter` (or 0 without logger counters),
`capacity().max_gauges = F_gauge`,
`capacity().max_statistics = max_series + F_statistics`,
`capacity().max_observable_counters = max_series + F_observable_counters`,
`capacity().max_states = max_series + F_states`, and zero explicit/exponential
histograms; `BridgeSession` builds the derived config through the nested
builder (or validated JSON/settings factory) before constructing the provider.
The `bridge.*` self-series live outside the user `max_series`
budget. Any per-kind capacity exhaustion in the user budget is reported via
`bridge.series.overflow_total` and rejects the offending series without
evicting existing ones.

The startup memory plan (`startup_memory_plan_bytes`) adds the provider
registry block (`provider_memory_plan_bytes`, exact
`metrics::detail::registry_block_bytes`) plus the shared spool shard buffers
when `spool_path` is set. The provider registry block is about **4.18 MiB** at
`max_series=128` (starting plan about **5.19 MiB** including the ~1 MiB spool
shard buffers) and about **31.79 MiB** at `max_series=1024` (starting plan
about **32.79 MiB** including spool). `validate()` rejects a
`memory_limit_mb` below this plan before launch; startup also checks inherited
`RLIMIT_AS` and `/sys/fs/cgroup/memory.max` read-only and exits non-zero with a
structured `startup_failed` diagnostic before creating sinks or publishing
frames.

## Metrics, logging and time infrastructure

- `com::Node`, `Iceoryx2MetricSink` (`ValidatedIceoryx2MetricSinkConfig` with app
  id, run-scoped Metrics service and metrics profile buffer depth, built through
  its nested `Builder`) and
  `MetricProvider` start in order before logger/workers; startup preconditions
  validate the derived provider config, full config and memory plan before
  creating the node, EM reporter, PHM, spool, recorder subscription or any
  other transport, so an invalid config fails with `provider_config_invalid`/
  `invalid_config` and no partial publication path. Windows publish
  with `collect_now()` and explicit gaps share the collector thread (no
  provider harvester thread). Sink/provider errors are counted in
  `bridge.publish.dropped_total` and logged.
- `logging.json`/`metrics.json` load through `logging::load_logging_settings`
  and `metrics::load_metrics_settings`; `Iceoryx2Logger` uses the profile
  level/throttle/spam with run-scoped `Log`, app id, the validated bridge
  self-meter (or no meter when `logger_counters: false`, matching zero
  provider counter capacity), effective logger worker spec and optional spool.
  Runtime logs go only through `LogFrame`; no `metrics_bridge.jsonl` or private
  file is created.
- `TelemetrySpool` opens before sink/logger from a
  `ValidatedTelemetrySpoolConfig` built through its nested `Builder` (or validated
  `from_json`) with `path`, `max_bytes` and effective `worker_thread` (ADR 0118)
  and is passed to both.
  When `RecorderStatus::Recording` is fresh, frames publish live; when it is
  stale or absent, frames and logs buffer within budget and replay when
  Recording returns. Spool open or worker failures degrade visibility via
  `bridge.spool.errors_total`/`bridge.thread_spec_failed_total` while live
  publication continues.
- `metrics_bridge.json` carries `time_base_segment` from the suite time-base
  binding. A non-empty segment attaches `chrono::TimeBaseClock` at startup; on
  `NotFound`/`CorruptData`/`SystemError` the bridge warns once on the
  transition, increments `bridge.time_base_errors_total` per attempt, stays
  monotonic-only (`utc_resolved=false`) and retries at most once per second on
  cold collector ticks until the first success. An empty segment does nothing
  (no retry/warning/attachment). It never detaches/re-attaches while
  attached-but-unresolved and detaches only if attached at shutdown.
  `MetricBatchSnapshot.stamp`/`MetricFrame.timestamp_ns` use
  `chrono::Timestamp`/`StampSource` (CLOCK_MONOTONIC_RAW); probe `t_mono_ns`
  and gap bounds are preserved, while probe `t_utc_ns`/`utc_valid_bits` are
  ignored in v1. UTC comes only from `TimeBaseClock::utc_from_canonical`.
- Thread placement applies `threads.main` before setup, starts `collector`
  through `runtime::WorkerThread` (applying its spec before the loop) and
  reuses the extended `worker_thread` fields of `ValidatedIceoryx2LoggerConfig`
  and `ValidatedTelemetrySpoolConfig` through their builders. `Required` failures abort startup with a non-zero
  exit and `Failed` phase; `BestEffort` failures log `event=thread_spec_warning`
  and increment `bridge.thread_spec_failed_total`. No extra background threads
  are created: the collector `WaitSet` timer drives L1 sampling, probe events,
  1 Hz checkpoints/time-base retries and publish ticks.

## EM lifecycle phases

After creating the `com::Node`, the bridge creates
`app::ApplicationLifecycleReporter` for generated `run_id`/`app_id`/`app_name`
and publishes explicit phases on `Nexigen/<run_id>/EM/State/<app_name>`:
`Created` (construction), `Initializing` before placement/profile/time-base/
PHM/spool/sink setup, `Initialized` after required setup, `Running` when the
collector loop is active, `Terminating` at shutdown, best-effort `Terminated`
after flush/quiesce/close and `Failed` with bounded reason on fatal failure.
No periodic phase heartbeat is emitted. EM drains the existing per-application
subscriber into `SuiteStatusSnapshot.phase`/`phase_reported` and `app_phase`
log events without gating RootFG. Reporter failures are counted in
`bridge.em_report_failures_total` and logged, but never block startup,
publication, shutdown or EM lifecycle ownership.

## PHM health and checkpoints

The bridge opens `phm::SupervisedEntity` on generated
`phm_checkpoint_service` (`Nexigen/<run_id>/PHM/<app_id>`) and
`phm_health_service` (`<checkpoint>/health`) after node creation and before
spool/sink/workers; failure aborts startup with `Failed`/non-zero and no
partial publication. No default `ClaimConfig` is passed, so no claim channel
is opened and group-state reads/triggers are unused. Health mapping in v1:

- `Ok`: nominal operation, including no configured time base;
- `Warning`: live-but-degraded time base attach/UTC, configured probe L2
  unavailable/disconnected/degraded, L1 partial/read errors, configured spool
  unavailable/worker failure/currently degraded, `BestEffort` placement
  failure, EM report failures or publish drops. Cumulative counters such as
  `bridge.spool.errors_total` or PHM send-failure counts do not latch health:
  once live inputs recover the next report returns `Ok`;
- `Error`: fatal required placement/provider/sink failure after channels open
  (deliberate shutdown does not escalate);
- `Critical` is never emitted (bridge is not safety-critical).

Health is published at startup and on transitions, then refreshed each publish
tick. Checkpoint id `1` is emitted from the fixed 1 Hz collector timer
independent of `publish_interval_ms` so PHM alive supervision does not expire
under slow publish periods. Report failures are logged/counted
(`bridge.phm.health_report_errors_total`,
`bridge.phm.checkpoint_errors_total`) and retried on the next corresponding
tick without blocking publication; a failed report does not update the
last-successfully-reported state, so the next tick retries it. Deliberate stop suspends supervision via
the EM `ProcessLifecycleEvent` `Terminating`/`Terminated` path. Health is
informational only and never triggers recovery.

An explicit non-privileged `PhmManifest` entry example (checkpoint `1`,
explicit `RestartProcess`, no `expected_uid`, `safety_critical: false`):

```json
{
  "processes": [
    {
      "name": "metrics_bridge",
      "service_name": "Nexigen/<run_id>/PHM/BRIDGE",
      "health_service": "Nexigen/<run_id>/PHM/BRIDGE/health",
      "checkpoints": [1],
      "alive_min_margin_ms": 0,
      "alive_expected_indications": 1,
      "safety_critical": false,
      "recovery_rules": [
        {"action": "RestartProcess", "function_group": ""}
      ]
    }
  ]
}
```

No `expected_uid` field is used because the bridge opens no claim channel;
`RestartProcess` is explicit because an empty rule set escalates to the state
manager and watchdog/SafeState escalation is inappropriate for optional
telemetry.

## Self-observability and budget

Always-admitted `bridge.*` series include `bridge.up`,
`bridge.l1.errors_total`, `bridge.l1.series_dropped_total`,
`bridge.series.overflow_total`, `bridge.l2.connected`, `bridge.l2.gaps_total`,
`bridge.l2.unknown_series_total`, `bridge.publish.coalesced_total`,
`bridge.publish.dropped_total`, `bridge.thread_spec_failed_total`,
`bridge.time_base_attached`, `bridge.time_base_errors_total`,
`bridge.spool.errors_total`, `bridge.spool.appended_total`,
`bridge.spool.replayed_total`, `bridge.spool.dropped_total`,
`bridge.em_report_failures_total`, `bridge.phm.health_report_errors_total`,
`bridge.phm.checkpoint_errors_total`, plus the
`bridge.phm.health_state` StateGauge. At default `max_series=128` and 5 s
publish the worst-case `.nxrec` volume is approximately 520 MB/h; tune
`max_series` and recorder retention/history quotas for long sessions.

Observer coordination: `nexigen-observe` consumes L1/L2/probe health only
through read-only `Metrics`/`MetricsEvent`, never links
`nexigen_probe_protocol`, and computes bridge freshness TTL as
`max(3 × suite.json metrics_bridge.publish_interval_ms, 5 s)` (15 s fallback).
Shared spool payload layout/version follows the current metrics format 4 /
spool version 2 contract; the bridge adds no private spool format.
