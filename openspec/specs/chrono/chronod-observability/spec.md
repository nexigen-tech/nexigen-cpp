# chrono/chronod-observability Specification

## Purpose
Defines how `nexigen-chronod` contributes to suite observability: its identity and telemetry profile, durable history versus the shared recorder session, log and metric catalogues, fail-open spool/replay, and explicit trace/event boundaries.

## Requirements

### Requirement: Chronod identity, profile, and spool configuration

`nexigen-chronod` SHALL be a COM-only executable accepting `--app-id <id>` and `--telemetry-settings <suite-profile>` in addition to its existing `--settings`, `--segment`, `--history`, and `--once` options. `ValidatedTimeBaseDaemonConfig` SHALL gain `telemetry_spool_path` (empty resolves to `<instance_dir>/telemetry-spool`) and `telemetry_spool_max_bytes` (default 16 MiB), participating in JSON round-trip and diagnostics.

#### Scenario: Daemon receives identity and profile

- **WHEN** the EM launches `chronod` as a RootFG application with `--app-id CHRN` and `--telemetry-settings /run/suite/telemetry`
- **THEN** the daemon's log and metric frames carry `CHRN` and use the suite logging/metrics profile

#### Scenario: Spool fields round-trip and render

- **WHEN** a `ValidatedTimeBaseDaemonConfig` with non-default spool path and budget passes through JSON, `to_string()`, and `std::format`
- **THEN** both fields are recovered and the diagnostic text names them

#### Scenario: Invalid spool budget is rejected

- **WHEN** the configuration sets `telemetry_spool_max_bytes` to zero or a negative value
- **THEN** configuration loading fails with `InvalidArgument` and the daemon publishes no time base

#### Scenario: Once mode uses no telemetry

- **WHEN** `nexigen-chronod --once` runs
- **THEN** it publishes one generation and writes `chrono.jsonl` without opening telemetry transports or spool files

### Requirement: Separate chronod recorder session is removed

`nexigen-chronod` SHALL NOT create a `SessionWriter` or `TimeBaseSessionBridge` session. `chrono.jsonl` SHALL remain its durable time-base history. `ValidatedTimeBaseDaemonConfig::record_session_path` SHALL be deprecated and ignored with a one-time warning when non-empty. The common `.nxrec` session SHALL be written by `recd` through late time-base binding.

#### Scenario: Deprecated record_session_path is ignored with warning

- **WHEN** a configuration still sets `record_session_path`
- **THEN** the daemon starts normally, emits one warning naming the deprecated field, and creates no `chronod` session

#### Scenario: History remains durable without a recorder

- **WHEN** `chronod` runs with no `recd` available
- **THEN** `chrono.jsonl` receives its history entries and no `.nxrec` session is created by `chronod`

### Requirement: Chronod log catalogue and telemetry initialization

`nexigen-chronod` SHALL write lifecycle, domain, history, runtime, and telemetry-degradation events through the suite logging profile with `app_id` `CHRN` and the common spool/replay contour; diagnostics before logger initialization SHALL go to `stderr` as `OBS-BOOT`. It SHALL initialize telemetry workers/spool before applying the RT main-thread spec or `mlockall`, or give those workers explicit background affinity; `mlockall` failure SHALL remain a non-fatal warning.

#### Scenario: Lifecycle and degradation events are logged

- **WHEN** the time base starts, degrades, recovers, stops, loses a declared domain, fails a history write, or encounters spool degradation
- **THEN** the logging contour records events naming `time_base_started`, `time_base_degraded`, `time_base_recovered`, `time_base_stopped`, `domain_bind_failed`, `history_write_failed`, or the corresponding telemetry degradation event

#### Scenario: Telemetry workers do not inherit RT placement

- **WHEN** `chronod` starts with an RT main-thread specification
- **THEN** logger, metric, and spool workers are created before RT placement or run with background affinity and are not pinned to the RT core

#### Scenario: mlockall failure stays non-fatal

- **WHEN** `mlockall` fails during startup
- **THEN** a warning is logged and the daemon continues publishing the time base

### Requirement: Chronod metric catalogue

`nexigen-chronod` SHALL publish low-cardinality metrics on meter `chronod`/`1.0.0` through the low-level metrics provider and sink from suite `metrics.json`: `chronod.publish_total`, `chronod.clock_read_failures_total`, `chronod.publish_latency_ns`, `chronod.time_base_status`, `chronod.sync_mode`, `chronod.domains_bound`, `chronod.domain_bind_failures_total`, `chronod.domain_uncertainty_ns`, `chronod.history_entries_total`, `chronod.history_write_failures_total`, and telemetry counters.

#### Scenario: Publication and clock failures are counted

- **WHEN** a generation is published successfully or a tick is skipped because the clock read fails
- **THEN** `chronod.publish_total` or `chronod.clock_read_failures_total` advances respectively and publication latency is recorded

#### Scenario: State gauges report status and sync mode

- **WHEN** the published time base is `Ready` in `Standalone` or `Degraded`/`Lost` in `Holdover`
- **THEN** `chronod.time_base_status` and `chronod.sync_mode` expose the canonical state values

#### Scenario: Domains and uncertainty are reported

- **WHEN** hardware domains are bound, absent, or carry uncertainty
- **THEN** `chronod.domains_bound`, `chronod.domain_bind_failures_total`, and `chronod.domain_uncertainty_ns` reflect the published block and history rows

#### Scenario: History counters track writer outcomes

- **WHEN** a history entry is appended successfully or a history write fails
- **THEN** `chronod.history_entries_total` or `chronod.history_write_failures_total` advances

#### Scenario: Telemetry counters report degradation

- **WHEN** the spool drops records, a mirror failure occurs, or replay drains records
- **THEN** `chronod.telemetry_spool_dropped_total`, `chronod.telemetry_mirror_failures_total`, and `chronod.telemetry_replay_records_total` advance respectively

### Requirement: Chronod spool and replay

`nexigen-chronod` SHALL buffer its log and metric frames through the common raw-frame spool when `recd` is unavailable, replay them in chunks on its publish tick after a fresh `RecorderStatus` heartbeat, append new frames during replay, and return to live publication after drain. Spool overflow and mirror failures SHALL be logged once per episode and counted.

#### Scenario: Recorder outage keeps time base publishing

- **WHEN** `recd` is absent or its heartbeat is stale
- **THEN** `chronod` keeps publishing the time base and buffers its telemetry frames without blocking the publish cadence

#### Scenario: Replay runs on the publish tick after readiness

- **WHEN** a fresh recorder heartbeat appears
- **THEN** buffered frames are replayed in bounded chunks on the publish tick until drained and live publication follows

#### Scenario: Spool degradation is visible

- **WHEN** the spool overflows or cannot be written
- **THEN** the daemon continues publishing the time base and emits a degradation log and counter

### Requirement: Chronod traces and events boundary

`nexigen-chronod` SHALL NOT emit spans in v1 and SHALL ignore `tracing.json` for its own telemetry. It SHALL NOT introduce an `Events` stream; time-base status and history remain in the shared-memory block and `chrono.jsonl`, while diagnostics use the logging contour.

#### Scenario: No spans or chronod events are produced

- **WHEN** `chronod` runs a normal publish cycle
- **THEN** no `SpanFrame` and no typed `Events` sample is published on behalf of `chronod`
