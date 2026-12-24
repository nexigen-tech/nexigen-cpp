# Design

## Context

See `proposal.md` — Why and `docs/platform-ideas/platform-hw-apps-observability/explorations/12-metrics-bridge-and-observable-labels.md`. The bridge consumes:

- `metrics-observable-labels`: `MetricLabels`, `ObservableCounter`, `DescriptiveStatistics::last_value`, gap/validity metadata, expanded `MetricFrame`, explicit sink publication API, format version 4/spool version 2.
- `nexigen-probe`: `tools/probe-protocol/`/`nexigen_probe_protocol` L2 client codec/session helpers.
- `platform-daemon-observability`: run-scoped `Log`/`Metrics` channels, `TelemetrySpool` tap/replay, suite telemetry profile.
- `retire-prometheus-exposition`: `metricsd` history-only and observer native visualization.

## Goals / Non-Goals

**Goals:**
- Suite-managed unprivileged bridge producing typed, labelled, validity-aware `MetricFrame`s from L1 and probe L2.
- Fixed typed catalog + lazy registration with hard `max_series`, base+opt-in detail and deterministic metric/type profiles.
- Recorder-ready launch gating, non-gating failure, COM-only self-observability, shared spool/replay.
- Bounded storage defaults and no duplicate observer/probe paths.

**Non-Goals:**
- No privileged syscalls, no eBPF/perf/NVMe/GPU collection in the bridge (delegated to probe), no writes to `/proc`/`/sys`/target devices.
- No own persistent metrics/log database, no self-log file, no Prometheus/OpenMetrics endpoint, no new library module/rank, no observer UI/HTTP implementation here.
- No unbounded labels/series, no dynamic counter deltas from absolute probe values, no full per-CPU/IRQ default explosion.

## Decisions

### D1. Tool packaging, targets, and privileges

`tools/nexigen-metrics-bridge/` owns headers, sources, config/catalog units, tests, and docs. Option `NEXIGEN_BUILD_BRIDGE` (default `ON`, Linux-only, requires `NEXIGEN_ENABLE_COM=ON`) builds tool-local static libraries (model/config/catalog, L1 collector, probe client/converter, publisher/self-observability) and executable `nexigen-metrics-bridge`; COM-free builds omit it. It links only downward public modules (`nexigen_metrics_com`, `nexigen_com`, `nexigen_metrics`, `nexigen_logging`, `nexigen_chrono`, `nexigen_core`, `nexigen_runtime`) and the tool-only `nexigen_probe_protocol` library; `tools/probe-protocol/` is configured before it and builds with `NEXIGEN_BUILD_PROBE=OFF`. No headers are installed; no `hub` dependency; all syscalls for host inspection use read-only opens under injectable `/proc`/`/sys` roots. The change also extends existing public config headers `com::TelemetrySpoolConfig` (`telemetry_spool_config.hpp`) and `logging::Iceoryx2LoggerConfig` (`iceoryx2_logger_config.hpp`) with an optional `runtime::ThreadSpec worker_thread`; `logging` already includes `runtime` and `com` rank 2 may include rank 1 `runtime`, so no new module/rank is added, but header-closure/build-budget measurements and ADR 0102 are refreshed.

### D2. `metrics_bridge` suite section and generated config

Add optional `MetricsBridgeConfig` (`include/nexigen/exec/suite/metrics_bridge_config.hpp`, source under `src/exec/suite/`) to `SuiteManifest` with:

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
    "main": { "name": "bridge-main", "cpus": [2], "policy": "other", "priority": 0, "mode": "best_effort" },
    "collector": { "name": "bridge-collector", "cpus": [2], "policy": "other", "priority": 0, "mode": "best_effort" },
    "logger": { "name": "bridge-logger", "cpus": [3], "policy": "other", "priority": 0, "mode": "best_effort" },
    "spool": { "name": "bridge-spool", "policy": "other", "priority": 0, "mode": "best_effort" }
  }
}
```

- Absent section disables the bridge; when present `process` SHALL name a RootFG `apps[]` entry and obey existing identifier uniqueness; empty `probe_socket` disables L2 (L1-only); `max_series` 1–1024; `sample_interval_ms` 100–2000; `publish_interval_ms` 1000–60000; paths validated as absolute/bounded; `probe_token_file` optional and redacted from diagnostics.
- `threads` (`MetricsBridgeThreadsConfig`): optional `main`, `collector`, `logger`, and `spool` `runtime::ThreadSpec` values; empty/omitted roles inherit placement/scheduling from the process baseline (`SCHED_OTHER`/0 from EM launch). Each role validates through `ThreadSpec::validate()` (name ≤15, CPU ids 0–1023, policy `other|fifo|rr`, priority rules, mode `best_effort|required`). Explicit role CPU sets SHALL be subsets of the bridge app's effective CPUs (`AppSpec.cpus` or joined `resource_group.cpus`). For `logger`/`spool`, a missing CPU set falls back to the resolved suite/app `background_cpu_affinity` pool (`NEXIGEN_BACKGROUND_CPUS`); explicit role CPUs override the pool. Process `cpus`, `background_cpu_affinity`, `allow_rt_priority`, and resource-group limits come from standard `SuiteManifest`/`AppSpec` fields, never duplicated in `metrics_bridge`.
- EM generates `<instance_dir>/settings/metrics_bridge.json` before launch containing: run-scoped `metrics_service`/`log_service`, resolved `app_id`, probe endpoint/token file, intervals, `max_series`, catalog profile flags/default families, spool path/size (`<instance_dir>/telemetry-spool`, default 16 MiB), bridge meter/self-series settings, resolved effective `threads` (with logger/spool background-pool fallback applied), resolved `background_cpus`, process `cpus`, `resource_group` name, `allow_rt_priority`, read-only mirrored resource limits (`cpu_quota_us`, `cpu_period_us`, `memory_limit_mb`, `memory_max_mb`, `working_dir`), resolved `time_base_segment` from `SuiteManifest.time_base_segment` (empty when no time-base process), and `telemetry_settings_path` (the generated `--telemetry-settings` profile directory containing `logging.json`/`metrics.json`). The app's argv receives `--app-id`, `--telemetry-settings` (shared profile for logging/metrics defaults), and `--config <path>`; existing `startup_configs[].args` remain accepted. If both generated `background_cpus` and `NEXIGEN_BACKGROUND_CPUS` are present they SHALL match; mismatch rejects config before workers start.
- Validation completes before any process starts; dependency edges to/from the bridge process are rejected; any `metrics_bridge.threads` `FIFO`/`RR` role requires the bridge app's `allow_rt_priority: true` (existing non-root `uid` incompatibility applies) and rejects a non-zero resource-group `cpu_quota_us` because cgroup `cpu.max` throttles CFS only; unknown/invalid section fields fail with strict validation/`InvalidArgument`.

### D3. Recorder-gated start and lifecycle

`metrics_bridge.process` is tracked as an optional non-gating RootFG process (like `recd`) but with an additional launch gate: EM SHALL start it only after `RecorderStatus` reports a fresh `Recording` heartbeat. If the recorder never becomes ready, the bridge stays unstarted and visible as awaiting recorder; RootFG readiness and mandatory processes are unaffected. After starting, bridge failure/restart follows optional-process reporting and never fails RootFG. If the recorder later disappears/restarts, the bridge continues sampling and uses the shared `TelemetrySpool`/replay (same 500 ms/2 s heartbeat rule) and stops with the suite/RootFG shutdown.

### D4. L1 collection and typed catalog

Bridge thread model: one collector/publisher control thread with a `WaitSet`/timer for L1 sampling and probe event dispatch, and provider harvest driven synchronously (`collect_interval=0`) at publish ticks so frame publication and explicit gap frames serialize on one thread. L1 source reader is bounded/read-only with fixtureable roots and degrades per source without zero fill.

Base L1 catalog (all values double for gauge-like stats; integer counters as ObservableCounter<uint64_t> or double when scaled):

- `source=cpu`, `entity=host`: `cpu.usage_percent`, `cpu.load1`, `cpu.load5`, `cpu.load15`;
- `source=memory`, `entity=host`: `memory.total_bytes`, `memory.available_bytes`, `memory.used_bytes`, `memory.cached_bytes`, `memory.buffers_bytes`, `memory.swap_used_bytes`;
- `source=disk`, `entity=host`: aggregate `disk.read_bytes`, `disk.write_bytes` (per-device `device=<name>` opt-in);
- `source=net`, `entity=host`: aggregate `net.rx_bytes`, `net.tx_bytes`, `net.rx_errors`, `net.tx_errors`, `net.rx_dropped`, `net.tx_dropped` (per-interface `device=<iface>` opt-in);
- `source=thermal`/`power`, `entity=host`: `thermal.max_celsius`, `power.package_watts`, `power.battery_percent` where readable (per-sensor/zone opt-in);
- opt-in detail families: per-CPU utilization/time, per-IRQ/softirq, per-device/interface counters, per-sensor thermal/hwmon/RAPL/power, inventory-derived gauges, with per-family caps validated before registration.

Metric types by profile: all gauge-like values use `DescriptiveStatistics<SingleThreaded, Readable, ResetOnRead>` (double, with `last_value` as current value and min/max/mean/stddev/count over the publish window); monotonic cumulative counters use `ObservableCounter<std::uint64_t>` when exact or `ObservableCounter<double>` for scaled values; probe/source states use `StateGauge`; optional `lifetime_stats` creates a separate `DescriptiveStatistics<Cumulative>` metric named `<metric>.lifetime` (same labels/unit). No `.window` suffix is used for the primary gauge metric. Default `window_stats` is inherent to every gauge; no separate Gauge series is emitted for bridge gauges.

Meter identity: `meter_name = "host"`, `meter_version = "1"` for catalog series; `bridge.*` self-series use `meter_name = "bridge"`, `meter_version = "1"`; `metric_name`/`unit` from catalog/probe; labels canonical `source`, `entity`, `cgroup`, `device` (up to 4 of 8 slots). `app_id` is the bridge `AppSpec.app_id`.

### D4a. Thread placement, scheduling, and resource limits

**Thread inventory:** `main` (process lifecycle/shutdown), `collector` (single serialized L1 sampler + probe client dispatch/reconnect + publish-window loop; provider `collect_interval=0` means no separate harvester thread and `Iceoryx2MetricSink` publishes synchronously on this loop), `logger` (`Iceoryx2Logger` background worker), and `spool` (`TelemetrySpool` background writer). No other bridge-owned background threads exist; if implementation adds a thread, it needs an explicit role/config entry before merging.

**Application:** after config validation and before any worker thread starts, apply `threads.main` to the main thread, create `collector` with its `ThreadSpec` applied by `WorkerThread` before the loop body, and pass effective `threads.logger` into `Iceoryx2LoggerConfig.worker_thread` and effective `threads.spool` into `TelemetrySpoolConfig.worker_thread`. For `logger`/`spool`, a role spec with only scheduler/name/mode still receives the resolved background pool as its CPU set; if no role attributes and no background pool request exist, legacy behavior remains (logger `background_cpus` fallback; spool inherits creator affinity). Effective role specs are `runtime::ThreadSpec` applied in `name -> affinity -> scheduler` order with `BestEffort`/`Required` semantics: `Required` failure aborts startup cleanly before first publication (`Failed`/non-zero, no partial worker/endpoint), while `BestEffort` logs `event=thread_spec_warning role=...` (redacted), increments `bridge.thread_spec_failed_total`, and keeps the role's inherited attributes.

**Scheduling policy:** defaults inherit the process baseline (`SCHED_OTHER`/priority 0). `FIFO`/`RR` with priority 1–99 is allowed only when the bridge application has `allow_rt_priority: true` (existing `CAP_SYS_NICE` retention/root/non-root `uid` validation applies) and the joined resource group has `cpu_quota_us == 0`; otherwise validation fails before launch because `cpu.max` throttles only CFS tasks. `Other` requires priority 0.

**Process resource limits:** process-level affinity and limits come from existing `SuiteManifest`/`AppSpec`: `AppSpec.cpus`/`resource_group.cpus`, `background_cpu_affinity`/`NEXIGEN_BACKGROUND_CPUS`, and `ResourceGroupConfig` (`cpu_quota_us`/`cpu_period_us` → cgroup `cpu.max`, `memory_limit_mb` → `RLIMIT_AS`, `memory_max_mb` → `memory.max`, `working_dir`). EM validates and applies them at child launch (existing `exec/accounting-cgroups`/child setup); the unprivileged bridge never writes cgroup files or raises rlimits. It mirrors the resolved limits read-only in `metrics_bridge.json`, verifies at startup that its documented startup allocation plan (catalog/registry/queues/spool settings) fits inherited `RLIMIT_AS` derived from `memory_limit_mb` when set, and exits non-zero before publishing on overflow; inherited limits and failures are reported in logs and self-metrics.

### D4b. Metrics provider, sink, and meter wiring

The bridge SHALL build all metric publication on `nexigen::metrics` (never hand-roll `MetricFrame` headers/transport):

- **Meters and types:** meter `host`/`1` carries the L1/L2 catalog series (`source/entity/cgroup/device`, `MetricLabels`); meter `bridge`/`1` carries the fixed always-admitted `bridge.*` self-series (including `bridge.up`, `bridge.l1.errors_total`, `bridge.series.overflow_total`, `bridge.l2.*`, `bridge.publish.*`, `bridge.thread_spec_failed_total`, `bridge.time_base_attached`, `bridge.time_base_errors_total`, `bridge.spool.errors_total`) and receives `Iceoryx2Logger`'s optional producer counters (`accepted`, `dropped.*`). Self-series stay outside user `max_series`.
- **`MetricProviderConfig`:** `collect_interval = 0` (no provider harvester thread), `publish_unchanged = true` (every registered instrument is materialized every publish window), `background_cpus` resolved pool (retained for provider contract; no worker starts), and capacities derived from the fixed catalog + `max_series` + `bridge`/logger self-series: `max_meters >= 2`, `max_counters`, `max_gauges`, `max_statistics`, `max_observable_counters`, `max_states`, histogram capacities sized by profile. `MetricProviderConfig::validate()` runs before any transport open; any registration/capacity failure exits non-zero naming the capacity or instrument (`InvalidArgument`/`BufferFull`) before publication.
- **Startup order and lifetimes:** after config/placement/time-base/profile load, create `com::Node`; construct `Iceoryx2MetricSinkConfig{app_id = AppSpec.app_id, service_name = generated Nexigen/<run_id>/Metrics, subscriber_max_buffer_size from metrics profile/default}`, create `Iceoryx2MetricSink(config, &node, spool)` and call `start()` (failure aborts startup before provider/meters); construct `MetricProvider(provider_config, sink, diagnostics?)`, obtain `host`/`1` and `bridge`/`1` meters, register the fixed catalog/self instruments, then initialize `Iceoryx2Logger` with the `bridge` meter and optional spool. Provider is destroyed before sink; sink `stop()` flushes/stops after final collection; node outlives both.
- **Publication:** the collector thread calls `provider.collect_now()` each publish tick; the returned `MetricBatchSnapshot` carries the provider's monotonic window `stamp` and optional UTC (`utc_resolved`), and the bound sink publishes one `MetricFrame` per record with `app_id`/`pid` stamped. Explicit gap/unavailable frames are built with `MetricFrame{timestamp_ns, record}` where `timestamp_ns` is the canonical gap-end (or publish-tick) timestamp and record carries `validity`, `gap_reason`, `gap_start_ns`/`gap_end_ns`, `lost_count`; they are sent through `publish_frame`/`publish_batch` on the same collector thread as `collect_now()` (no concurrent sink calls). `collect_now()`/publish errors are logged and counted (`bridge.publish.dropped_total`), never silently dropped.
- **Failure behavior:** sink start/node failure, incompatible existing service shape, provider validation/registration failure, or sink publish failure before the first window yields `Failed`/non-zero with structured OBS-BOOT stderr and no partial series; runtime publish failures degrade visibly.
- **Shared spool lifecycle:** after config/placement/time-base/profile load and before sink/logger creation, open optional `com::TelemetrySpool` with `TelemetrySpoolConfig{path = configured <instance_dir>/telemetry-spool, max_bytes, worker_thread = effective threads.spool}`; failure to open/validate logs a warning and increments `bridge.spool.errors_total` while live publication continues without a spool. Pass the borrowed spool pointer into `Iceoryx2MetricSink` and `Iceoryx2Logger::initialize`; expose `appended()/replayed()/dropped()` transitions in `bridge.*`/logs; on shutdown flush/quiesce provider and logger, then close the spool.

### D4c. Logging profile and telemetry settings wiring

- **Settings loading:** `--telemetry-settings` names the EM-generated suite telemetry profile directory (with `logging.json` and `metrics.json`); bridge also carries its resolved `telemetry_settings_path` in `metrics_bridge.json`. At startup it calls `logging::load_logging_settings(path/logging.json, logging_settings)` and `metrics::load_metrics_settings(path/metrics.json, metrics_settings)`, forwarding loader diagnostics to structured stderr/logging. Loader diagnostics that leave a usable config are reported but do not crash; invalid final logger/sink/service configuration fails startup before workers publish.
- **Logger construction:** map `logging::Settings` to `Iceoryx2LoggerConfig` via `apply_to`/the config loader, then override with bridge identity and placement: `app_id` = `AppSpec.app_id`, `service_name` = generated `Nexigen/<run_id>/Log` (validated against `NEXIGEN_RUN_ID`/run scope), effective `threads.logger` into `worker_thread` (background-pool fallback when CPUs omitted and legacy `background_cpus`), and profile level/throttle/spam/`worker_poll_interval_us`. Initialize `Iceoryx2Logger` via `initialize(config, bridge_meter, spool)`; `logging::Settings` file-sink section is not used (no private file).
- **Runtime logs:** after initialization every lifecycle/degradation/reconnect/placement/time-base warning goes through `Iceoryx2Logger`/`LogFrame` methods (no direct `std::cerr` on the runtime path); pre-sink/OBS-BOOT startup failures use structured stderr; auth tokens/probe secrets are redacted from all log payloads. Shutdown flushes/quiesces the logger before closing the spool/provider/sink.

### D4d. Time-base attach and canonical timestamp contract

- **Time-base binding:** `SuiteManifest.time_base_segment` (resolved into `metrics_bridge.json`) is the canonical published segment; an empty segment means no time-base process. At startup, after config validation and before any worker samples/publishes, bridge calls `chrono::TimeBaseClock::attach(time_base_segment)` when non-empty; if the segment is missing/corrupt/uncalibrated it records a warning/`bridge.time_base_attached=0`/`bridge.time_base_errors_total`, continues with monotonic-only timestamps, and retries attach on cold collector ticks (bounded, no hot-path blocking). On stop it calls `chrono::TimeBaseClock::detach()` only if it attached.
- **Monotonic stamps:** all L1 sampling/gap/window timestamps use `nexigen::chrono::Timestamp` (CLOCK_MONOTONIC_RAW) or a preallocated calibrated `chrono::StampSource` owned by the collector thread; `MetricProvider::collect_now()` stamps `MetricBatchSnapshot.stamp` via `Timestamp::now()` and derives `utc_ns`/`utc_resolved` only via `TimeBaseClock::utc_from_canonical`. Bridge uses no `CLOCK_REALTIME`, `std::chrono::steady_clock`, `time()` or fabricated UTC.
- **UTC semantics:** when time base is attached and the canonical instant is within calibration, `utc_resolved=true` and UTC is available to providers/sinks that consume it; if absent/uncalibrated/out-of-range, `utc_resolved=false` and UTC is omitted (never zero-filled). Probe `t_mono_ns` remains the canonical timestamp for L2 samples/gap bounds; `utc_valid_bits`/`t_utc_ns` are not used to fabricate metric timestamps and never replace the monotonic domain.
- **Gap and frame timestamps:** `ProbeGapMarker.start_mono_ns`/`end_mono_ns`/`lost_count` map to `MetricRecord.gap_start_ns`/`gap_end_ns`/`lost_count`; if bounds are invalid/out of order, bridge emits a `SourceUnavailable`/`InvalidSample` gap bounded by the publish window rather than inventing wall time. Explicit gap `MetricFrame.timestamp_ns` is the gap end (or publish-tick canonical stamp when zero), and window frames use the provider's `MetricBatchSnapshot.stamp`; all are canonical monotonic nanoseconds.

### D5. Probe L2 conversion and gap semantics

Probe client (`nexigen_probe_protocol` client helpers): connect only if `probe_socket` configured, authenticate with `probe_token_file`, negotiate version, send `Subscribe` with catalog/source selectors, reconnect with bounded backoff on loss, never elevate/spawn probe. L2 source/entity/cgroup/device/metric/unit map as in probe protocol; `source` label value uses canonical lowercase probe source spelling (`pmu`, `resctrl`, `ebpf`, `nvme`, `gpu`).

Catalog classifies known probe metrics: cumulative PMU/resctrl/eBPF/NVMe counters map to `ObservableCounter<double>` (probe wire is double); instantaneous resctrl/NVMe/GPU values map to `DescriptiveStatistics<ResetOnRead>`; `ProbeHealthStatus`/`ProbeSourceHealth` map to `StateGauge` `probe.lifecycle` and `probe.source.state` (label `source`), with `ProbeUnavailable` reflected via bridge freshness/health. Unknown metrics are dropped and counted in `bridge.l2.unknown_series_total` (never auto-created).

For every received series envelope at a publish window: all finite values are recorded into the target statistics instrument (preserving window min/max/mean/stddev/count); the last point is used as the current `last_value`/observable counter value; coalesced/lost point counts increment health counters. Gap markers map `ProbeGapReason` → `MetricGapReason` (BufferOverflow, SourceUnavailable, CounterReset, Backpressure, Resync) and emit explicit gap `MetricFrame`s via the sink explicit API with affected identity/labels, `validity=Gap`, bounds, and `lost_count`; unavailable source loss emits `Unavailable`/`SourceUnavailable`; no fabricated zeros. Value updates after a gap resume normally on the next valid sample.

### D6. Catalog capacity and publication budget

Fixed catalog + lazy dynamic registration per `(source,entity,cgroup,device,metric)` under a hard `max_series` default 128 (configurable 1–1024), shared across host metrics and lifetime summary series. Overflow rejects new series, increments `bridge.series.overflow_total`, emits a bounded self/degradation signal, and never evicts an existing valid series silently. A fixed small set of `bridge.*` self-metrics (status, L1 read errors, series overflow, L2 gaps/unknown, coalesced points, spool/publish drops) is always registered outside the user series budget so degradation remains visible. No dynamic labels/cardinality: keys/values come from bounded catalog/probe labels; overlong/duplicate labels follow `MetricLabels` validation and are rejected with a diagnostic counter.

Cadence: L1 sampled at `sample_interval_ms` (default 1000, bounds 100–2000); publish at `publish_interval_ms` (default 5000, bounds 1000–60000). Probe batches are processed as received and coalesced to the next publish; all points within the window feed statistics. At `max_series=128` and 5 s publish the worst-case `.nxrec` volume is ≈ 520 MB/h; docs warn operators to tune `max_series`, recorder `max_segment_bytes`/`retention_bytes`, and metricsd history quota.

### D7. Self-observability, spool, and failure handling

No private self-log file. Bridge initializes `Iceoryx2Logger` (run-scoped `Log` service) for lifecycle/error records and the `MetricProvider`/`Iceoryx2MetricSink` for host and `bridge.*` metrics to run-scoped `Metrics`; both sinks share the optional `com::TelemetrySpool` (#4) tap so frames buffer when recorder heartbeat is stale and replay when `Recording` returns. Logs/metrics follow the platform-daemon-observability spool contract; `bridge.*` includes `bridge.up`, `bridge.l1.errors_total`, `bridge.l1.series_dropped_total`, `bridge.series.overflow_total`, `bridge.l2.connected`, `bridge.l2.gaps_total`, `bridge.l2.unknown_series_total`, `bridge.publish.coalesced_total`, `bridge.publish.dropped_total`, `bridge.thread_spec_failed_total`, `bridge.time_base_attached`, `bridge.time_base_errors_total`, and `bridge.spool.errors_total` (plus optional placement/resource warning counts). Exponential backoff/reconnect logged; token redacted; startup failures before sinks report structured stderr (OBS-BOOT) and exit non-zero; runtime failures/placement warnings degrade per source and remain visible in metrics/status logs.

### D8. Tests, docs, and budgets

Tool-local tests cover config validation/bounds/hostile JSON, per-role `ThreadSpec`/background-pool/resource-group/RT-quota validation and runtime application for `main`/`collector`/`logger`/`spool`, metrics provider capacity derivation/validation and sink/node/run-scoped service wiring, canonical `chrono::Timestamp`/`StampSource`/`TimeBaseClock` attach/detach and UTC-resolved/unresolved behavior, probe timestamp/gap mapping, `logging::Settings`/`metrics::Settings` profile loading and `Iceoryx2Logger` meter/spool initialization, `TelemetrySpool` open/lifecycle/counters, catalog typed mapping/labels, coalesce+window stats, gap frame validity/reason/bounds, max_series overflow, L1 proc/sys fixtures, probe mock batches/health/gaps/reconnect, suite manifest/generated config/launch gate, spool/log/metrics publish under recorder loss/replay, read-only/no-elevation/no-spawn scans, allocation traps, sanitizer runs and C++ formatting. Add `MetricsBridgeConfig` public header budget/ADR 0102 with exact measured `public_headers`/`header_ratio` and update closure/budget measurements for the modified `TelemetrySpoolConfig`/`Iceoryx2LoggerConfig` headers; update active architecture docs/GLOSSARY, scenario bindings, coverage/traceability ratchets (no floor lowering), and active `nexigen-probe`/`nexigen-observe` artifacts coordination.
