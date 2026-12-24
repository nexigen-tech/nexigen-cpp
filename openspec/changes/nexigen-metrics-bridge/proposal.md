# Proposal

## Why

`nexigen-probe` is an optional privileged L2 collector, while host L1 facts are read by `nexigen-observe` only for UI/diagnostics. Neither path makes host system metrics durable in `.nxrec`, available through `metricsd` history, or uniformly labelled for the platform observer. A suite-managed unprivileged bridge is needed to turn L1 `/proc`/`/sys` metrics and L2 `ProbeBatch` streams into typed `nexigen::metrics` records and publish them on the run-scoped `Metrics` channel.

The bridge is intentionally separate from `nexigen-probe` (privilege boundary), from `nexigen-observe` (read-only/no publisher), and from `nexigen-metricsd`/`nexigen-recd` (consumers). It is enabled by an optional `metrics_bridge` suite section and starts only after the recorder reports `Recording`; shared COM logging/metrics and the common spool/replay path keep its telemetry observable without a private log file.

Baseline on current working tree: 19 modules, 633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs, 385 archived changes. This change depends on `retire-prometheus-exposition`, `metrics-observable-labels`, `platform-daemon-observability`, and `nexigen-probe`.

## What Changes

- **New tool `nexigen-metrics-bridge`.** Add `tools/nexigen-metrics-bridge/` with tool-local libraries and executable, Linux/COM-only, buildable with `NEXIGEN_BUILD_PROBE=OFF` (it consumes the shared `nexigen_probe_protocol` client library when probe L2 is enabled). Unprivileged; no `include/nexigen/` headers installed; links only downward public modules and the tool-only probe protocol library.
- **L1/L2 conversion.** Collect base L1 metrics from `/proc` and `/sys` (sampling default 1000 ms, bounds 100–2000 ms; base CPU/memory/load/disk/network/thermal/power families; per-CPU/per-device/per-sensor/IRQ details opt-in) and consume probe L2 batches as the sole unprivileged probe client. Publish every 5000 ms by default (bounds 1000–60000 ms).
- **Typed metric catalog.** Fixed known catalog plus lazy series registration under a hard `max_series = 128` budget (configurable 1–1024): monotonic counters use `ObservableCounter<uint64_t/double>`, gauge-like values use `DescriptiveStatistics<SingleThreaded, Readable, ResetOnRead>` (with `last_value` as current value and window min/max/mean/stddev/count; opt-in `Cumulative` `.lifetime` summaries), and probe health uses `StateGauge` (`probe.lifecycle`, `probe.source.state`). Labels map `source/entity/cgroup/device`; meter is `host` version `1`; current metric names have no `.window` suffix.
- **ProbeBatch conversion.** Coalesce to the latest point per series per publish tick; record every received point into the window statistics before coalescing; count coalesced/dropped points; map probe gap reasons to `MetricGapReason`; publish gap/reset frames through the explicit `Iceoryx2MetricSink` API. Unknown metrics are dropped with a health counter, never auto-created.
- **Suite integration and lifecycle.** Add optional `MetricsBridgeConfig`/`metrics_bridge` section to `SuiteManifest` with minimal fields (`process`, `probe_socket`, `probe_token_file`, `max_series`, `sample_interval_ms`, `publish_interval_ms`, `detail`, `lifetime_stats`). EM generates `<instance_dir>/settings/metrics_bridge.json`, validates the RootFG process and bounds, and launches the bridge only after `RecorderStatus` reports fresh `Recording`; the bridge is non-gating and its failure never fails RootFG.
- **Self-observability.** Bridge logs through `Iceoryx2Logger`/`LogFrame` to `Nexigen/<run_id>/Log` and publishes fixed `bridge.*` self-metrics through its `Metrics` provider; both go to `recd` via COM. No private `metrics_bridge.jsonl`; shared `com::TelemetrySpool`/replay buffers when the recorder temporarily disappears.
- **Observer alignment.** Observer stops using a direct probe client; L1/L2 series and probe health arrive through the read-only `Metrics` subscription/`MetricsEvent` (separate active `nexigen-observe` update). No new Prometheus/OpenMetrics surface.

## Capabilities

### New Capabilities

- `tools/nexigen-metrics-bridge`: unprivileged suite-managed host-metrics bridge executable, catalog/type/profile mapping, L1/L2 ingestion, publish/lifecycle/spool behavior, self-observability, and security/read-only boundary.

### Modified Capabilities

- `exec/app-suite`: optional `metrics_bridge` manifest section, generated bridge config, validation, and launch gating on recorder readiness.
- `exec/root-function-group`: metrics bridge is a non-gating RootFG process launched only after recorder readiness.

## Impact

- **Code/tooling:** adds `tools/nexigen-metrics-bridge/` and tool-local CMake targets; adds public `include/nexigen/exec/suite/metrics_bridge_config.hpp` (and source) to the suite manifest surface; extends `exec` manifest parsing/launch/config generation and state tracking; adds no public headers in metrics (owned by the prerequisite change).
- **Performance/latency/allocation:** no code on application/daemon real-time hot paths. Bridge runs on its own non-RT background threads with preallocated catalog/registry/stats buffers; default L1 sampling 1 Hz and publish 0.2 Hz; no hot-path heap allocation; all `/proc`/`/sys` opens are read-only. Default `.nxrec` upper bound at `max_series=128` and 5 s publish is ~520 MB/h; operator can lower `max_series`/use recorder retention.
- **Security/operations:** bridge is unprivileged, never elevates or writes `/proc`/`/sys`, reads only configured probe socket/token, and is absent unless `metrics_bridge` is configured. Probe remains the only privileged L2 process; observer never publishes or connects to probe for series.
- **Tests/docs:** tool-local unit/integration/fixture tests for config, catalog, L1/L2 conversion, labels/validity, max_series overflow, cadence bounds, suite launch gating, COM log/metric spool; scenario bindings, architecture Mermaid/tool table, `docs/metrics-bridge.md`, GLOSSARY terms, generated facts and ADR for the new public manifest header.
