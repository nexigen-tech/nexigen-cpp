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

`tools/nexigen-metrics-bridge/` owns headers, sources, config/catalog units, tests, and docs. Option `NEXIGEN_BUILD_BRIDGE` (default `ON`, Linux-only, requires `NEXIGEN_ENABLE_COM=ON`) builds tool-local static libraries (model/config/catalog, L1 collector, probe client/converter, publisher/self-observability) and executable `nexigen-metrics-bridge`; COM-free builds omit it. It links only downward public modules (`nexigen_metrics_com`, `nexigen_com`, `nexigen_metrics`, `nexigen_logging`, `nexigen_chrono`, `nexigen_core`, `nexigen_runtime`) and the tool-only `nexigen_probe_protocol` library; `tools/probe-protocol/` is configured before it and builds with `NEXIGEN_BUILD_PROBE=OFF`. No headers are installed; no `hub` dependency; all syscalls for host inspection use read-only opens under injectable `/proc`/`/sys` roots.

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
  "lifetime_stats": false
}
```

- Absent section disables the bridge; when present `process` SHALL name a RootFG `apps[]` entry and obey existing identifier uniqueness; empty `probe_socket` disables L2 (L1-only); `max_series` 1–1024; `sample_interval_ms` 100–2000; `publish_interval_ms` 1000–60000; paths validated as absolute/bounded; `probe_token_file` optional and redacted from diagnostics.
- EM generates `<instance_dir>/settings/metrics_bridge.json` before launch containing: run-scoped `metrics_service`/`log_service`, resolved `app_id`, probe endpoint/token file, intervals, `max_series`, catalog profile flags/default families, spool path/size (`<instance_dir>/telemetry-spool`, default 16 MiB), and bridge meter/self-series settings. The app's argv receives `--app-id`, `--telemetry-settings` (shared profile for logging/metrics defaults), and `--config <path>`; existing `startup_configs[].args` remain accepted.
- Validation completes before any process starts; dependency edges to/from the bridge process are rejected; unknown/invalid section fields follow strict validation and fail with `InvalidArgument`.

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

Meter identity: `meter_name = "host"`, `meter_version = "1"`; `metric_name`/`unit` from catalog/probe; labels canonical `source`, `entity`, `cgroup`, `device` (up to 4 of 8 slots). `app_id` is the bridge `AppSpec.app_id`.

### D5. Probe L2 conversion and gap semantics

Probe client (`nexigen_probe_protocol` client helpers): connect only if `probe_socket` configured, authenticate with `probe_token_file`, negotiate version, send `Subscribe` with catalog/source selectors, reconnect with bounded backoff on loss, never elevate/spawn probe. L2 source/entity/cgroup/device/metric/unit map as in probe protocol; `source` label value uses canonical lowercase probe source spelling (`pmu`, `resctrl`, `ebpf`, `nvme`, `gpu`).

Catalog classifies known probe metrics: cumulative PMU/resctrl/eBPF/NVMe counters map to `ObservableCounter<double>` (probe wire is double); instantaneous resctrl/NVMe/GPU values map to `DescriptiveStatistics<ResetOnRead>`; `ProbeHealthStatus`/`ProbeSourceHealth` map to `StateGauge` `probe.lifecycle` and `probe.source.state` (label `source`), with `ProbeUnavailable` reflected via bridge freshness/health. Unknown metrics are dropped and counted in `bridge.l2.unknown_series_total` (never auto-created).

For every received series envelope at a publish window: all finite values are recorded into the target statistics instrument (preserving window min/max/mean/stddev/count); the last point is used as the current `last_value`/observable counter value; coalesced/lost point counts increment health counters. Gap markers map `ProbeGapReason` → `MetricGapReason` (BufferOverflow, SourceUnavailable, CounterReset, Backpressure, Resync) and emit explicit gap `MetricFrame`s via the sink explicit API with affected identity/labels, `validity=Gap`, bounds, and `lost_count`; unavailable source loss emits `Unavailable`/`SourceUnavailable`; no fabricated zeros. Value updates after a gap resume normally on the next valid sample.

### D6. Catalog capacity and publication budget

Fixed catalog + lazy dynamic registration per `(source,entity,cgroup,device,metric)` under a hard `max_series` default 128 (configurable 1–1024), shared across host metrics and lifetime summary series. Overflow rejects new series, increments `bridge.series.overflow_total`, emits a bounded self/degradation signal, and never evicts an existing valid series silently. A fixed small set of `bridge.*` self-metrics (status, L1 read errors, series overflow, L2 gaps/unknown, coalesced points, spool/publish drops) is always registered outside the user series budget so degradation remains visible. No dynamic labels/cardinality: keys/values come from bounded catalog/probe labels; overlong/duplicate labels follow `MetricLabels` validation and are rejected with a diagnostic counter.

Cadence: L1 sampled at `sample_interval_ms` (default 1000, bounds 100–2000); publish at `publish_interval_ms` (default 5000, bounds 1000–60000). Probe batches are processed as received and coalesced to the next publish; all points within the window feed statistics. At `max_series=128` and 5 s publish the worst-case `.nxrec` volume is ≈ 520 MB/h; docs warn operators to tune `max_series`, recorder `max_segment_bytes`/`retention_bytes`, and metricsd history quota.

### D7. Self-observability, spool, and failure handling

No private self-log file. Bridge initializes `Iceoryx2Logger` (run-scoped `Log` service) for lifecycle/error records and the `MetricProvider`/`Iceoryx2MetricSink` for host and `bridge.*` metrics to run-scoped `Metrics`; both sinks share the optional `com::TelemetrySpool` (#4) tap so frames buffer when recorder heartbeat is stale and replay when `Recording` returns. Logs/metrics follow the platform-daemon-observability spool contract; `bridge.*` includes `bridge.up`, `bridge.l1.errors_total`, `bridge.l1.series_dropped_total`, `bridge.series.overflow_total`, `bridge.l2.connected`, `bridge.l2.gaps_total`, `bridge.l2.unknown_series_total`, `bridge.publish.coalesced_total`, `bridge.publish.dropped_total`. Exponential backoff/reconnect logged; token redacted; startup failures before sinks report structured stderr (OBS-BOOT) and exit non-zero; runtime failures degrade per source and remain visible in metrics/status.

### D8. Tests, docs, and budgets

Tool-local tests cover config validation/bounds/hostile JSON, catalog typed mapping/labels, coalesce+window stats, gap frame validity/reason/bounds, max_series overflow, L1 proc/sys fixtures, probe mock batches/health/gaps/reconnect, suite manifest/generated config/launch gate, spool/log/metrics publish under recorder loss/replay, read-only/no-elevation/no-spawn scans, allocation traps, sanitizer runs and C++ formatting. Add `MetricsBridgeConfig` public header budget/ADR 0102 with exact measured `public_headers`/`header_ratio`; update active architecture docs/GLOSSARY, scenario bindings, coverage/traceability ratchets (no floor lowering), and active `nexigen-probe`/`nexigen-observe` artifacts coordination.
