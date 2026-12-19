# Spec Delta

## MODIFIED Requirements

### Requirement: Console policy maps all telemetry to the console

`ConsolePolicy` SHALL provide `ConsoleLogger`, `ConsoleMetricSink` and `ConsoleTraceSink` and initialize them from the supplied `TelemetryCore` settings. The logger SHALL use the settings' level, worker spec and poll interval; the metric and trace sinks SHALL use their console defaults.

#### Scenario: Logs go through the console logger

- **WHEN** a `TelemetryCore` initialized with `ConsolePolicy` writes a log record
- **THEN** the record is rendered by `ConsoleLogger`

#### Scenario: Metrics and spans use console sinks

- **WHEN** the application creates a counter and a span through the `TelemetryCore`
- **THEN** the metric batch and span are delivered to the console metric and trace sinks

### Requirement: Policies are stateless and satisfy the infrastructure policy contract

`ConsolePolicy`, `FilePolicy`, `NullPolicy` and `Iceoryx2Policy<...>` SHALL
satisfy `TelemetryCorePolicy` at compile time, hold no runtime state, and
perform their work only during `TelemetryCore::initialize`. The policy's
logger type SHALL expose `bind_meter(metrics::Meter*) -> core::Status`, and
`TelemetryCore` SHALL call that hook with the borrowed meter so the logger can
publish self-metrics. The file, console, and iceoryx2 logger types implement the
hook; the null policy's logger accepts the meter as a no-op. A policy whose
logger lacks the binding hook SHALL NOT satisfy the contract.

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
