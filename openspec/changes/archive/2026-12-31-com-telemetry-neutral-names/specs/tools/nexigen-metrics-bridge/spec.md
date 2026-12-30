# Spec Delta

## MODIFIED Requirements

### Requirement: Bridge metrics provider and sink wiring

`nexigen-metrics-bridge` SHALL create `com::Node`, build a `ValidatedComMetricSinkConfig` through its `Builder` (`app_id`, run-scoped `Nexigen/<run_id>/Metrics`, buffer), create `ComMetricSink` and call `start()`. It SHALL bind `MetricProvider` from a validated provider config with `collect_interval=0`/`publish_unchanged=true`, create `host`/`1` and `bridge`/`1` meters, and publish window batches with `collect_now()` plus gap/unavailable frames on the collector thread.

#### Scenario: Provider and sink initialize in order before publication

- **WHEN** the bridge starts with a valid config, app_id, run-scoped Metrics service, and reachable transport
- **THEN** it creates the node, starts `ComMetricSink` with a builder-produced `ValidatedComMetricSinkConfig`, binds `MetricProvider` from a validated config with `collect_interval=0` and `publish_unchanged=true`, creates `host`/`1` and `bridge`/`1` meters, and registers catalog/self instruments before the first publish

#### Scenario: Window and gap frames publish on the collector thread

- **WHEN** the publish tick calls `MetricProvider::collect_now()` or a probe/L1 gap is converted
- **THEN** batch records publish through the sink as `MetricFrame`s with app_id, pid, and monotonic stamp, explicit gap/unavailable records use `publish_frame`/`publish_batch`, and no separate provider harvester thread is started

#### Scenario: Sink or provider failures fail startup before publication

- **WHEN** node creation, sink `start()`, existing service shape validation, or provider construction fails
- **THEN** startup reports `Failed`/non-zero with a structured OBS-BOOT diagnostic and publishes no frames or partially registered series

### Requirement: Bridge logging and telemetry profile integration

`nexigen-metrics-bridge` SHALL load `logging.json`/`metrics.json` via `logging::load_logging_settings` and `metrics::load_metrics_settings` from `--telemetry-settings`, apply profile level/throttle/spam/sink settings, override run-scoped services/app_id/worker specs, build `ValidatedComLoggerConfig` via builder, and initialize `ComLogger` with the `bridge` meter and optional spool. Logs use only `nexigen::logging`; invalid config fails before publishing with OBS-BOOT stderr.

#### Scenario: Logging profile feeds Iceoryx2Logger configuration

- **WHEN** the bridge starts with a generated suite telemetry profile
- **THEN** it loads `logging.json`/`metrics.json` through the Nexigen settings loaders, applies profile level/throttle/spam and sink settings, overrides run-scoped `Nexigen/<run_id>/Log`/`Metrics`, app_id, and effective worker specs, and initializes `ComLogger` with the `bridge` meter and optional spool

#### Scenario: Invalid profile or logger config fails before publishing

- **WHEN** profile diagnostics cannot be resolved or the resulting service/config is invalid, or an existing log service has an incompatible shape
- **THEN** startup reports `Failed`/non-zero with a structured OBS-BOOT stderr diagnostic and starts no publication worker

#### Scenario: Runtime logs use only the Nexigen logging infrastructure

- **WHEN** lifecycle, degradation, reconnect, or placement warnings are emitted after initialization
- **THEN** they are emitted through `ComLogger`/`LogFrame` on the run-scoped Log service, no private log file is created, and no direct `std::cerr` runtime path is used

### Requirement: COM-only self-observability and shared spool

The bridge SHALL publish its self-logs only through `ComLogger`/`LogFrame` on the run-scoped `Log` service and its fixed `bridge.*` self-metrics through its `Metrics` provider on the run-scoped `Metrics` service; it SHALL NOT create a private persistent self-log file. Both sinks SHALL use the shared `TelemetrySpool`/replay when recorder heartbeat is stale, and startup/runtime failures SHALL degrade visibly with redacted credentials.

#### Scenario: Recorder persists bridge logs and self-metrics

- **WHEN** the bridge starts and runs while `recd` is recording
- **THEN** bridge lifecycle logs arrive as `LogFrame`s and `bridge.*` self-metrics arrive as `MetricFrame`s in the session, and no metrics_bridge.jsonl file exists

#### Scenario: Recorder outage buffers then replays

- **WHEN** recorder heartbeat becomes stale after the bridge started
- **THEN** bridge logs and metrics are spooled within the configured budget and replayed in sequence after Recording returns, with dropped/replayed counters visible
