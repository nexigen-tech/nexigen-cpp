# Spec Delta

## Purpose

Defines `nexigen-metrics-bridge`, the unprivileged suite-managed host-metrics bridge that converts L1 `/proc`/`/sys` metrics and probe L2 batches into typed, labelled `nexigen::metrics` frames on the run-scoped `Metrics` service, with bounded cardinality, explicit gaps, COM self-observability, and shared spool/replay.

## ADDED Requirements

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

The bridge SHALL be configured by an optional `metrics_bridge` section in `SuiteManifest` with `process`, `probe_socket`, `probe_token_file`, `max_series`, `sample_interval_ms`, `publish_interval_ms`, `detail`, and `lifetime_stats`. EM SHALL validate bounds and RootFG reference, generate `metrics_bridge.json`, and launch the process only after fresh `RecorderStatus::Recording`; the bridge SHALL be non-gating for RootFG readiness and failures SHALL remain visible without failing RootFG.

#### Scenario: Missing section disables bridge

- **WHEN** a suite manifest omits `metrics_bridge`
- **THEN** no bridge config is generated and no bridge process starts

#### Scenario: Bridge waits for recorder readiness

- **WHEN** `metrics_bridge.process` is configured but `recd` has not reported a fresh `Recording` state
- **THEN** the bridge is not launched, RootFG startup is not blocked, and the awaiting state is visible

#### Scenario: Bridge receives run-scoped config and survives recorder loss

- **WHEN** `recd` reports Recording and launches the bridge
- **THEN** its argv/config carry run-scoped Log/Metrics services, app_id, probe settings, intervals and spool path; later recorder loss buffers frames through the shared spool and replay without failing RootFG

### Requirement: COM-only self-observability and shared spool

The bridge SHALL publish its self-logs only through `Iceoryx2Logger`/`LogFrame` on the run-scoped `Log` service and its fixed `bridge.*` self-metrics through its `Metrics` provider on the run-scoped `Metrics` service; it SHALL NOT create a private persistent self-log file. Both sinks SHALL use the shared `TelemetrySpool`/replay when recorder heartbeat is stale, and startup/runtime failures SHALL degrade visibly with redacted credentials.

#### Scenario: Recorder persists bridge logs and self-metrics

- **WHEN** the bridge starts and runs while `recd` is recording
- **THEN** bridge lifecycle logs arrive as `LogFrame`s and `bridge.*` self-metrics arrive as `MetricFrame`s in the session, and no metrics_bridge.jsonl file exists

#### Scenario: Recorder outage buffers then replays

- **WHEN** recorder heartbeat becomes stale after the bridge started
- **THEN** bridge logs and metrics are spooled within the configured budget and replayed in sequence after Recording returns, with dropped/replayed counters visible
