# Spec Delta

## MODIFIED Requirements

### Requirement: Iceoryx2 policy publishes all telemetry as fixed frames

`Iceoryx2Policy<A,B,C,D,NodeProvider>` provides `Iceoryx2Logger`, `Iceoryx2MetricSink`,
`Iceoryx2TraceSink`, use `Nexigen/Log/nexigen`, `nexigen/metrics/stream`,
`nexigen/trace/stream`, and stamp the 16-byte application id into every frame. It SHALL
come from runtime settings; four template characters are fallback only when unset.
Metric/trace sinks SHALL borrow `NodeProvider::get()`; `SharedNodeProvider` returns one
process-wide node; null nodes SHALL fail initialization with `SystemError`.

#### Scenario: Logs become LogFrames

- **WHEN** an application initialized with `Iceoryx2Policy<'W','A','I','T'>` supplies the runtime
  identifier `CN_LOOP_1` and writes a log record
- **THEN** the record is published as a `LogFrame` on `Nexigen/Log/nexigen` with `app_id`
  `CN_LOOP_1`, not `WAIT`

#### Scenario: Metrics and spans become MetricFrame and SpanFrame

- **WHEN** the application creates a counter and starts a span with runtime identifier `CN_LOOP_1`
- **THEN** the metric batch and span are published on `nexigen/metrics/stream` and
  `nexigen/trace/stream` with `app_id` `CN_LOOP_1`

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

### Requirement: Policies are stateless and satisfy the infrastructure policy contract

`ConsolePolicy`, `FilePolicy`, `NullPolicy` and `Iceoryx2Policy<...>` SHALL satisfy
`TelemetryCorePolicy` at compile time, hold no runtime state, and act only during
`TelemetryCore::initialize`. The logger type SHALL expose `bind_meter(metrics::Meter*)
-> core::Status`, which `TelemetryCore` SHALL call with the borrowed meter so the logger
publishes self-metrics; file/console/iceoryx2 loggers implement it, null is a no-op. A
policy whose logger lacks the hook SHALL NOT satisfy the contract.

#### Scenario: Invalid policy is rejected at compile time

- **WHEN** a policy lacks a component type, an emplacement hook, or a logger
  `bind_meter` hook
- **THEN** `TelemetryCore` does not instantiate

#### Scenario: Hooks run only on the cold path

- **WHEN** the application enters its tick loop
- **THEN** no policy hook runs and the policy introduces no allocation on the
  tick path

#### Scenario: Logger policy binds the infrastructure meter

- **WHEN** `TelemetryCore` obtains the `logging`/`1` meter and calls the
  policy logger's binding hook
- **THEN** the file, console, and iceoryx2 policies bind that meter to their
  logger, while the null policy returns success without creating counters
