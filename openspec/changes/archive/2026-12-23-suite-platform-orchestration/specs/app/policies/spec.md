# Spec Delta

## ADDED Requirements

### Requirement: Iceoryx2 policy consumes the nested iceoryx2 sink settings

`Iceoryx2Policy` SHALL read `sinks.iceoryx2` from each subsystem `Settings` and
apply its service/throttle/buffer fields to the corresponding config while
preserving runtime `app_id`. An absent section SHALL use defaults.

#### Scenario: Iceoryx2 logger receives sink settings

- **WHEN** logging settings configure `sinks.iceoryx2.service_name` and a throttle policy and the application uses `Iceoryx2Policy`
- **THEN** the initialized logger publishes to the configured service with the configured throttle and the runtime application id

#### Scenario: Iceoryx2 metric sink receives sink settings

- **WHEN** metrics settings configure `sinks.iceoryx2.service_name` and `subscriber_max_buffer_size`
- **THEN** the initialized metric sink publishes to the configured service with the configured buffer depth and the runtime application id

#### Scenario: Iceoryx2 trace sink receives sink settings

- **WHEN** tracing settings configure `sinks.iceoryx2.service_name` and `subscriber_max_buffer_depth`
- **THEN** the initialized trace sink publishes to the configured service with the configured buffer depth and the runtime application id

#### Scenario: Missing sink section uses defaults

- **WHEN** the subsystem settings contain no `sinks.iceoryx2` section
- **THEN** the policy uses the default run-scoped service name, default throttle/buffer values, and the runtime application id without error

### Requirement: Iceoryx2 policy uses recorder-compatible service names

When `sinks.iceoryx2.service_name` is absent, `Iceoryx2Policy` SHALL derive the
service names from `NEXIGEN_RUN_ID` using the recorder stream spelling:
`Nexigen/<run_id>/Log`, `Nexigen/<run_id>/Metrics`, and
`Nexigen/<run_id>/Tracing`. Without a run id it SHALL use the unscoped defaults
`Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, and
`Nexigen/Tracing/nexigen`. The policy SHALL NOT hardcode the legacy
`nexigen/metrics/stream` or `nexigen/trace/stream` names.

#### Scenario: Run-scoped policy names match the recorder

- **WHEN** `NEXIGEN_RUN_ID=run-1` and no service name is configured in the sink sections
- **THEN** the logger, metric sink, and trace sink publish on `Nexigen/run-1/Log`, `Nexigen/run-1/Metrics`, and `Nexigen/run-1/Tracing`

#### Scenario: Unscoped policy names match the recorder defaults

- **WHEN** `NEXIGEN_RUN_ID` is unset and no service name is configured in the sink sections
- **THEN** the logger, metric sink, and trace sink publish on `Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, and `Nexigen/Tracing/nexigen`

#### Scenario: Explicit sink service name overrides the default

- **WHEN** a subsystem settings file sets `sinks.iceoryx2.service_name` to `Nexigen/custom/Metrics`
- **THEN** that subsystem publishes on the configured service name instead of the derived default

## MODIFIED Requirements

### Requirement: File policy maps telemetry to configured JSONL files

`FilePolicy` SHALL provide `FileLogger`, `JsonFileMetricSink` and
`JsonFileTraceSink`. It SHALL map `logging.sinks.file.log_root_directory` to
the logger base directory, `logging.sinks.file.max_file_size_bytes` to the
logger size limit, `metrics.sinks.file` to the metric sink, and
`tracing.sinks.file` to the trace sink, and SHALL inject the application name.
It SHALL return `InvalidArgument` when a required path is empty or the logger
capacity is exceeded. `FilePolicy` is optional and is not required by the
typical iceoryx2 suite profile.

#### Scenario: Valid paths produce three JSONL streams

- **WHEN** initialization receives a configured `sinks.file` for logging, metrics, and tracing
- **THEN** log, metric and trace records are written to their configured files and carry the application name

#### Scenario: Missing metric or trace path is rejected

- **WHEN** `metrics.sinks.file.path` or `tracing.sinks.file.path` is empty
- **THEN** initialization fails with `InvalidArgument` before the application enters its run loop

#### Scenario: Logger capacity is checked

- **WHEN** configured ring, message or thread capacities exceed the `FileLogger<>` limits
- **THEN** initialization fails with `InvalidArgument`

#### Scenario: File policy does not read iceoryx2 sink fields

- **WHEN** only `sinks.iceoryx2` is configured and `sinks.file` is absent
- **THEN** `FilePolicy` reports missing required file paths rather than silently writing to defaults

### Requirement: Iceoryx2 policy publishes all telemetry as fixed frames

`Iceoryx2Policy<A,B,C,D,NodeProvider>` provides `Iceoryx2Logger`,
`Iceoryx2MetricSink`, and `Iceoryx2TraceSink`; it publishes logs, metrics, and
traces to the configured `sinks.iceoryx2` service names, or to the run-scoped
recorder-compatible defaults when no service name is configured. It SHALL stamp
the 16-byte runtime application id into every frame; four template characters
are fallback only when unset. Metric/trace sinks SHALL borrow
`NodeProvider::get()`; `SharedNodeProvider` returns one process-wide node; null
nodes SHALL fail initialization with `SystemError`.

#### Scenario: Logs become LogFrames

- **WHEN** an application initialized with `Iceoryx2Policy<'W','A','I','T'>` supplies the runtime
  identifier `CN_LOOP_1` and writes a log record
- **THEN** the record is published as a `LogFrame` on the configured log service with `app_id`
  `CN_LOOP_1`, not `WAIT`

#### Scenario: Metrics and spans become MetricFrame and SpanFrame

- **WHEN** the application creates a counter and starts a span with runtime identifier `CN_LOOP_1`
- **THEN** the metric batch and span are published on the configured metric and trace services with `app_id` `CN_LOOP_1`

#### Scenario: Template tag is the standalone fallback

- **WHEN** an application initialized with `Iceoryx2Policy<'W','A','I','T'>` supplies no runtime
  identifier and writes a log record
- **THEN** the published `LogFrame` carries `WAIT`

#### Scenario: Full-width identifiers travel unchanged

- **WHEN** the runtime identifier is a valid 16-byte value
- **THEN** the log, metric, and trace frames carry all 16 bytes without truncation

#### Scenario: Shared node failure is a status

- **WHEN** `NodeProvider::get()` returns `nullptr`
- **THEN** initialization fails with `SystemError` and no metric or trace sink is started

#### Scenario: Iceoryx2 policy is COM-gated

- **WHEN** the build has `NEXIGEN_ENABLE_COM=OFF`
- **THEN** `Iceoryx2Policy` is not available, while `ConsolePolicy`, `FilePolicy` and `NullPolicy`
  remain available
