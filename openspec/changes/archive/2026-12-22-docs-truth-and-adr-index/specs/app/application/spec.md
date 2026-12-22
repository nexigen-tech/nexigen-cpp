# Spec Delta

## MODIFIED Requirements

### Requirement: Initialization follows a fixed order

`TelemetryCore::initialize(const Settings&)` SHALL claim signal ownership, block
`SIGINT`/`SIGTERM`, attach the time base (failing without a usable base), create/bind
the logger and its diagnostics adapter, construct the metric provider checking required
worker start, initialize tracing, bind providers to the adapter, and start the signal
watcher. Failure SHALL release ownership, tear down, restore the mask and return
`core::Status`; post-logger failures log once.

#### Scenario: Logger is ready before providers start

- **WHEN** initialization begins with valid logging, metrics, tracing, and chrono settings and a running daemon
- **THEN** the time base is attached first, the logger is configured before the metric or tracing worker threads start, and every later diagnostic can be logged

#### Scenario: Missing time base fails initialization

- **WHEN** initialization runs while the time-base daemon is absent or not usable
- **THEN** it returns a failure status before creating the logger, metric provider, or tracer provider

#### Scenario: Attach failure reaches the bootstrap channel

- **WHEN** initialization cannot attach to the time base
- **THEN** the bootstrap writer receives one `Degraded` event carrying the failure code before `initialize` returns

#### Scenario: Diagnostics are bound before providers start

- **WHEN** initialization succeeds
- **THEN** the time-base client, metric provider, and tracer provider are bound to the logger adapter before their workers are started or immediately after construction

#### Scenario: Provider startup failures are logged

- **WHEN** the metric or tracing provider fails its required startup check after the logger is ready
- **THEN** one error record naming the failing subsystem is logged before rollback

#### Scenario: Failure rolls back partial initialization

- **WHEN** the tracer provider fails to initialize after the logger and metric provider were constructed
- **THEN** `initialize` releases signal ownership, destroys the started components, restores the signal mask, and returns the failure status

#### Scenario: Required worker-attribute failure starts no non-RT fallback

- **WHEN** any logger/provider worker cannot apply a required FIFO/RR or affinity attribute after earlier components started
- **THEN** that worker does not enter its main loop, earlier components are stopped and destroyed in the existing rollback order, and initialization returns `SystemError`

#### Scenario: Best-effort partial application does not trigger rollback

- **WHEN** a worker explicitly uses `BestEffort` and one attribute is rejected
- **THEN** initialization continues with the partial state exposed in that worker's startup report

#### Scenario: Repeated initialization is idempotent

- **WHEN** `initialize` is called again on the same initialized `TelemetryCore`
- **THEN** it returns OK without recreating components or the signal watcher

### Requirement: Shutdown is idempotent and flushes in order

`TelemetryCore::shutdown()` stops/joins the signal watcher, log one final record with
the stop reason, quiesce tracing and metrics, flush/quiesce the logger, restore the
caller's signal mask and release process-global signal ownership. It SHALL NOT destroy
storage or sinks; only the destructor releases them. Quiescence failures SHALL log while
the logger is active, returning the first failure. The destructor SHALL call
`shutdown()` after successful init; repeats are no-ops.

#### Scenario: Every accepted record is flushed

- **WHEN** a telemetry core with queued log records, metrics, spans, and chrono snapshots shuts down
- **THEN** tracer, metrics, logger, and chrono flushes complete before `shutdown` returns, and their failures are surfaced

#### Scenario: Shutdown reason is logged once

- **WHEN** shutdown runs after any stop cause
- **THEN** the application logger contains exactly one final record naming the reason (`requested`, `sigint`, `sigterm`, `sighup`, or `time_base_lost`)

#### Scenario: Double shutdown is harmless

- **WHEN** `shutdown()` is called explicitly and then again by the destructor
- **THEN** the second call performs no work and returns normally

#### Scenario: Shutdown releases signal ownership

- **WHEN** `shutdown()` completes
- **THEN** another `TelemetryCore` can initialize and claim the signal ownership

#### Scenario: Telemetry storage survives shutdown

- **WHEN** `shutdown()` returns
- **THEN** the metric registry, tracer pool, logger rings, and their sinks are still alive, no sink receives another batch, and no memory is released

#### Scenario: Quiescence failures reach the log

- **WHEN** tracer or metric quiescence reports an error
- **THEN** a record describing that failure passes through the still-active logger before it is quiesced, and `shutdown()` returns the first failure

#### Scenario: Logger is quiesced last

- **WHEN** shutdown quiesces the telemetry components
- **THEN** tracing and metrics are quiesced before the logger, so their shutdown diagnostics are delivered, and the logger is the last telemetry component destroyed

### Requirement: TelemetryCore exposes logger, metric and tracer factories

`TelemetryCore` SHALL expose `logger()` and `metrics()` returning
`Result<Logger*>`/`Result<MetricProvider*>`, `meter(name, version)` returning
`Result<metrics::Meter*>`, `tracer()`/`tracer_for(scope)` returning
`Result<Tracer_type*>`, and `chrono()` returning the time-base handle. Every factory
except `chrono()` SHALL return `NotInitialized` before init and after shutdown. Issued
handles stay valid while the core lives; `chrono()` is valid only after initialization
and unusable at shutdown.

#### Scenario: Logger access is the application logging path

- **WHEN** application code calls `core.logger()` after initialization and writes through the returned handle
- **THEN** the record goes through the configured logger and is flushed on shutdown

#### Scenario: Metrics access exposes the provider

- **WHEN** application code calls `core.metrics()` after initialization
- **THEN** it returns the live `MetricProvider` and its control-plane calls operate on the telemetry core's provider

#### Scenario: Metric creation goes through the infrastructure

- **WHEN** application code calls `core.meter("sim", "1.0")` and creates a counter
- **THEN** the counter belongs to the telemetry core's `MetricProvider` and its value is visible in the provider snapshot

#### Scenario: Tracer creation goes through the infrastructure

- **WHEN** application code calls `core.tracer_for("sim.control")` and starts a span
- **THEN** the span is accepted and flushed on shutdown

#### Scenario: Chrono access exposes the clock service

- **WHEN** application code calls `core.chrono()` after initialization
- **THEN** it returns a handle reporting the current time-base status and the coefficient of each required domain, and the handle stops being usable at shutdown

#### Scenario: Factory access before initialization is rejected

- **WHEN** `logger()`, `metrics()`, `meter()`, or `tracer_for()` is called before successful initialization
- **THEN** it returns `ErrorCode::NotInitialized` without dereferencing an empty provider

#### Scenario: Chrono access requires successful initialization

- **WHEN** `chrono()` is called before successful initialization
- **THEN** the behavior is a documented lifetime violation (the accessor has no failure channel), and the handle is valid only after initialization and stops being usable at shutdown

#### Scenario: Control plane is closed after shutdown

- **WHEN** `logger()`, `metrics()`, `meter()`, `tracer_for()`, `get_meter`, `get_tracer`, `collect_now`, or `flush` is called after `shutdown()` has begun
- **THEN** each returns `ErrorCode::NotInitialized` and no new handle, meter, tracer, or instrument is created

#### Scenario: Issued handles survive shutdown

- **WHEN** a logger handle, metric provider handle, counter, gauge, statistics instrument, tracer, or metrics provider obtained before shutdown is used after `shutdown()` returns
- **THEN** no memory error or sanitizer diagnostic occurs: metric records are accepted and discarded, tracer span starts report `NotInitialized`, and log records are dropped without blocking

#### Scenario: Handles do not survive the infrastructure

- **WHEN** an issued handle is used after the `TelemetryCore` object has been destroyed
- **THEN** the behavior is a documented lifetime violation outside the supported lifecycle

### Requirement: Runnable command-line settings example

The project SHALL provide an `ex_app_cli_settings` executable that creates local
settings and output directories in the current working directory, writes settings
(`collect_interval_ns` one second for metrics and chrono), parses the standard
command-line options, initializes `TelemetryCore` via `initialize(options, loaded)`,
runs a paced fifteen-second workload with logs, metrics, several nested traces and
periodic chrono snapshots, and exits within one minute.

#### Scenario: Inputs are prepared before parsing

- **WHEN** the example starts in a clean directory
- **THEN** it creates `./nexigen-example-settings/` with `logging.json`, `metrics.json`, `tracing.json`, and `chrono.json`, and `./nexigen-example-output/` before parsing any arguments, with the global settings path left empty, and `metrics.json` and `chrono.json` set `collect_interval_ns` to `1000000000`

#### Scenario: Existing output directory is cleared

- **WHEN** `./nexigen-example-output/` already contains files from a previous run
- **THEN** the example removes the previous contents before writing new artifacts

#### Scenario: Command-line options drive initialization

- **WHEN** the example is run with `--local-settings <dir> --log-level debug`
- **THEN** parsing uses that local directory, supplies no global directory, and the CLI level overrides the level loaded from the settings files

#### Scenario: Help prints usage without initializing

- **WHEN** the example is run with `--help`
- **THEN** it prints the command-line usage and exits successfully without creating the telemetry core

#### Scenario: All four artifact kinds are written

- **WHEN** the example completes its workload and shuts down
- **THEN** `app.jsonl` contains several log records, `metrics.jsonl` contains updated counter and gauge values, `traces.jsonl` contains the recorded spans across several traces, and `chrono.jsonl` contains timestamp snapshots

#### Scenario: Periodic collection runs every second

- **WHEN** the example runs its fifteen-second workload with the generated settings
- **THEN** `metrics.jsonl` contains at least ten metric batches and `chrono.jsonl` contains at least ten timestamp snapshots produced by the background collection workers configured through the settings files

#### Scenario: Several traces with nested spans

- **WHEN** the example completes its workload and shuts down
- **THEN** `traces.jsonl` contains at least three distinct trace ids, and the recorded spans include parent-child edges, at least two different span kinds, and numeric or string attributes

#### Scenario: Trace shape is self-verified

- **WHEN** the run completes but the recorded spans contain no parent-child edge or fewer than two distinct span kinds
- **THEN** the example prints a diagnostic to stderr and exits with a non-zero status

#### Scenario: Run is bounded

- **WHEN** the example runs normally
- **THEN** its workload spans roughly fifteen seconds of wall time (no less than ten seconds) and the process exits with status 0 within 60 seconds

#### Scenario: Failures are reported

- **WHEN** directory setup, command-line parsing, settings loading, telemetry core initialization, or flushing fails
- **THEN** the example prints a diagnostic to stderr and exits with a non-zero status

#### Scenario: Failure demo exercises a real failure path

- **WHEN** the example is run with `--fail-demo`
- **THEN** it writes one malformed settings file before initialization, the settings load fails through the real loading path, a diagnostic is printed to stderr, and the process exits with a non-zero status without running the fifteen-second workload
