# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: Heap-only infrastructure factory`
- TO: `### Requirement: Heap-only telemetry core factory`

- FROM: `### Requirement: Stateless infrastructure policy`
- TO: `### Requirement: Stateless telemetry core policy`

- FROM: `### Requirement: Infrastructure exposes logger, metric and tracer factories`
- TO: `### Requirement: TelemetryCore exposes logger, metric and tracer factories`

- FROM: `### Requirement: Infrastructure stop reason is serializable`
- TO: `### Requirement: Stop reason is serializable`

- FROM: `### Requirement: Runnable minimal infrastructure example`
- TO: `### Requirement: Runnable minimal telemetry core example`

- FROM: `### Requirement: Command-line options initialize the infrastructure`
- TO: `### Requirement: Command-line options initialize the telemetry core`

## MODIFIED Requirements

### Requirement: Initialization follows a fixed order

`TelemetryCore::initialize(const Settings&)` SHALL claim the process-global signal ownership, block `SIGINT`/`SIGTERM`, construct a synchronous bootstrap diagnostics writer, attach to the time-base daemon (reporting an attach failure through that writer) and fail initialization when no usable base is published, create the logger, bind the time-base client to the logger diagnostics adapter, construct the metric provider and check its required worker-start result, construct and initialize the tracing provider, bind the metric and tracer providers to the same adapter, and start the signal watcher. A failure at any step, including a `Required` thread-attribute failure or an unusable time base, SHALL release ownership, tear down partial state in reverse dependency order, restore the signal mask, and return a `core::Status`. Failures of the metric or tracing provider after the logger is ready SHALL be logged once before rollback. The signal watcher SHALL retain its existing configuration; no separate app settings document is introduced.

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

### Requirement: Run loop observes the stop request

`TelemetryCore::run(Tick&&)` SHALL execute the caller's tick callback while no stop is requested and return the `StopReason`. A bool-returning tick SHALL request a host stop when it returns false; a void tick SHALL run until a signal or an explicit `request_stop` call. The loop SHALL perform no allocation and no lock.

#### Scenario: Signal stops the loop

- **WHEN** a SIGINT, SIGTERM, or SIGHUP is delivered while `run` is executing ticks
- **THEN** the loop finishes the current tick, exits without calling the tick again, and returns `Sigint`, `Sigterm`, or `Sighup` respectively

#### Scenario: Host can request a stop

- **WHEN** application code calls `request_stop(StopReason::Requested)` or a bool tick returns false
- **THEN** `run` exits at the next check and returns `Requested`

#### Scenario: First stop reason wins

- **WHEN** two stop causes occur before the loop exits
- **THEN** the reason recorded first is returned unchanged by later requests

### Requirement: Shutdown is idempotent and flushes in order

`TelemetryCore::shutdown()` SHALL stop and join the signal watcher, log exactly one final record carrying the stop reason, quiesce the tracer provider, quiesce the metric provider, flush the logger, and quiesce the logger, then restore the caller's previous signal mask and release process-global signal ownership. It SHALL NOT destroy component storage or sinks; those SHALL be released only by the destructor. Failures from tracer or metric quiescence SHALL be logged while the logger is still active, and the first failure SHALL be returned. The destructor SHALL call `shutdown()` when initialization succeeded; repeated calls SHALL be safe and do nothing after the first.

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

### Requirement: SIGINT and SIGTERM request a graceful stop

The system SHALL block `SIGINT` and `SIGTERM` before any logging, metrics, or tracing worker thread is created, watch them through a `signalfd` on a dedicated watcher thread, and translate them into `StopReason::Sigint`/`Sigterm`. The watcher SHALL NOT run application code beyond recording the reason and requesting the stop.

#### Scenario: Signals cannot terminate the process abruptly

- **WHEN** SIGINT or SIGTERM is delivered after initialization
- **THEN** the default process termination is suppressed, the watcher records the reason, and the application exits through `run` → `shutdown`

#### Scenario: Workers inherit the blocked mask

- **WHEN** logging, metric, or tracing workers are created after signal masking
- **THEN** they inherit the blocked `SIGINT`/`SIGTERM` mask and cannot consume the signal themselves

### Requirement: SIGHUP requests a graceful stop

`TelemetryCore` SHALL block `SIGHUP` together with `SIGINT` and `SIGTERM` before any telemetry worker starts, watch it through the same `signalfd`, and translate it into `StopReason::Sighup`. The shutdown record SHALL name `sighup`.

#### Scenario: SIGHUP cannot terminate the process abruptly

- **WHEN** SIGHUP is delivered after initialization
- **THEN** the default process termination is suppressed, the watcher records `Sighup`, and the application exits through `run` → `shutdown`

#### Scenario: Workers inherit the SIGHUP mask

- **WHEN** logging, metric, or tracing workers are created after signal masking
- **THEN** they inherit the blocked `SIGHUP` mask and cannot consume the signal themselves

### Requirement: Heap-only telemetry core factory

The system SHALL provide `make_telemetry_core<Policy, Tracer_capacity, Tracer_threads>()` returning `core::Result<std::unique_ptr<TelemetryCore<...>>>`. `TelemetryCore` construction SHALL be private to the factory, so automatic and static `TelemetryCore` objects cannot be created; allocation failure SHALL return `SystemError` without terminating.

#### Scenario: Stack construction is impossible

- **WHEN** application code attempts to declare a `TelemetryCore` object directly
- **THEN** the code does not compile because the constructor is private

#### Scenario: Factory returns heap ownership

- **WHEN** `make_telemetry_core` succeeds
- **THEN** it returns a non-null `unique_ptr` whose `TelemetryCore` is fully constructed and can be initialized

#### Scenario: Allocation failure is a status

- **WHEN** the heap allocation fails
- **THEN** the factory returns `ErrorCode::SystemError` without calling `std::terminate`

### Requirement: Stateless telemetry core policy

The system SHALL require a `Policy` with nested `Logger`, `MetricsSink`, and `TraceSink` types and static `emplace_logger`, `emplace_metrics_sink`, and `emplace_trace_sink` methods returning `core::Status`. All three emplacement methods SHALL receive the application name so each policy can inject it into its sink. `TelemetryCore` SHALL enforce the logger/sink concepts at compile time; the policy SHALL hold no runtime state.

#### Scenario: Policy types are validated at compile time

- **WHEN** a policy supplies component types and emplacement methods
- **THEN** `TelemetryCore` instantiates only if the logger and every sink satisfy their concepts

#### Scenario: Components outlive the providers

- **WHEN** an initialized telemetry core is destroyed or shut down
- **THEN** providers are destroyed before the sinks and logger they reference

#### Scenario: Logger and sinks receive the application name

- **WHEN** initialization runs with a non-empty application name
- **THEN** `emplace_logger`, `emplace_metrics_sink`, and `emplace_trace_sink` observe that name

### Requirement: Process-global signal ownership guard

`TelemetryCore::initialize` SHALL claim a non-template process-global signal ownership before blocking signals or starting workers. While another `TelemetryCore` (of any policy) owns it, `initialize` SHALL return `ErrorCode::Conflict`. Rollback and `shutdown` SHALL release ownership.

#### Scenario: Second infrastructure is rejected

- **WHEN** a second `TelemetryCore` calls `initialize` while the first is initialized
- **THEN** the second call returns `Conflict` and installs no watcher

#### Scenario: Different policies still conflict

- **WHEN** two `TelemetryCore` specializations with different policies are initialized concurrently
- **THEN** only one succeeds; the other returns `Conflict`

#### Scenario: Failed initialization releases ownership

- **WHEN** a policy hook fails after ownership was claimed
- **THEN** ownership is released and a later `initialize` can succeed

### Requirement: TelemetryCore exposes logger, metric and tracer factories

`TelemetryCore` SHALL expose `logger()` returning `core::Result<Logger*>`, `metrics()` returning `core::Result<MetricProvider*>`, `meter(name, version)` returning `core::Result<metrics::Meter*>`, `tracer()` plus `tracer_for(scope)` returning `core::Result<Tracer_type*>`, and `chrono()` returning the attached time-base client handle. Every factory and control-plane convenience except the `chrono()` accessor SHALL return `NotInitialized` before initialization and once shutdown has begun. Handles already issued SHALL remain valid and memory-safe while the telemetry core is alive; the `chrono()` handle is the documented exception: it is valid only after a successful initialization and stops being usable at shutdown.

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

### Requirement: Stop reason is serializable

`StopReason` SHALL provide `None`, `Requested`, `Sigint`, `Sigterm`, `Sighup`, and `TimeBaseLost` with `to_string`/`from_string` (`none`, `requested`, `sigint`, `sigterm`, `sighup`, `time_base_lost`), non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization.

#### Scenario: Reason round-trips through JSON

- **WHEN** each `StopReason` value passes through `to_json` then `from_json`
- **THEN** the JSON is the lowercase name and the recovered value equals the original enumerator

#### Scenario: Reason formats directly

- **WHEN** `std::format("{}", StopReason::Sigint)` is evaluated
- **THEN** the result is `"sigint"`

#### Scenario: SIGHUP reason formats and parses

- **WHEN** `StopReason::Sighup` is rendered with `to_string` and `std::format` and parsed back with `from_string` and JSON
- **THEN** every representation is `sighup` and the parsed value equals the original enumerator

#### Scenario: Lost time base is a distinct reason

- **WHEN** the client stops after holdover expiry
- **THEN** the recorded reason is `time_base_lost` and the final log record names it

### Requirement: Runnable minimal telemetry core example

The project SHALL provide an `ex_app_lifecycle` executable that uses `TelemetryCore` directly in `main` with a stateless policy and **no application class**: create it through `make_telemetry_core`, initialize it with default `Settings`, log, create and record a metric, open and finish a span, take a chrono snapshot, run a few ticks, request a stop, shut down, and exit 0.

#### Scenario: Example exercises logging, metrics and tracing

- **WHEN** `ex_app_lifecycle` runs without arguments
- **THEN** it creates the telemetry core, logs through `logger()`, creates and increments a counter through `meter()`, starts and finishes a span through `tracer_for()`, takes a snapshot through `chrono()`, and exits 0

#### Scenario: Example uses a direct main flow

- **WHEN** the example source is read
- **THEN** it contains a `main` function and a stateless policy, with no application class and no settings-file parsing

#### Scenario: Example stops and flushes

- **WHEN** the example finishes a few ticks and requests a stop
- **THEN** `run` returns `Requested`, `shutdown` flushes all four subsystems and returns OK, and the process exits 0

#### Scenario: Example reports failures

- **WHEN** telemetry core creation, initialization, or shutdown fails
- **THEN** the example prints the failure and exits with a non-zero status

### Requirement: Command-line options initialize the telemetry core

`TelemetryCore::initialize(const Command_line_options& options, Settings& loaded)` SHALL
map the parsed directories to `AppSettingsPaths`, call `load_app_settings`, apply the CLI log
level to `loaded`, and, only when loading succeeds, call the existing
`initialize(const Settings&)` overload. The existing overload SHALL remain unchanged.

#### Scenario: Valid options initialize from loaded settings

- **WHEN** parsed options name a readable global or local settings directory and initialization
  is called with them
- **THEN** `loaded` contains the merged subsystem settings, the CLI level is applied, and
  the telemetry core initializes through the existing path

#### Scenario: Existing settings overload still works

- **WHEN** application code calls `initialize(const Settings&)` directly
- **THEN** it behaves exactly as before, without parsing or loading files

### Requirement: Settings-loading failures are fail-fast

When `load_app_settings` returns a failure, the command-line initialization overload MUST return
that status without claiming signal ownership, creating components, or starting workers.
`loaded` MUST still contain the best-effort settings and diagnostics so the caller can inspect
them or explicitly call `initialize(loaded)` to proceed in a degraded mode.

#### Scenario: Loader failure skips initialization

- **WHEN** a supplied settings file exists but cannot be read, or contains an invalid value
- **THEN** the overload returns the loader's failure status and no telemetry core component is
  initialized

#### Scenario: Best-effort settings remain available

- **WHEN** the loader reports a diagnostic and returns a failure
- **THEN** `loaded` still carries the merged defaults and every subsystem diagnostic for the
  caller to print or act on

#### Scenario: Caller can opt into degraded startup

- **WHEN** the caller decides to continue after inspecting `loaded`
- **THEN** calling `initialize(loaded)` starts the telemetry core with those best-effort settings

### Requirement: Help is rejected as an initialization input

When `options.help` is true, the command-line initialization overload MUST return
`ErrorCode::InvalidArgument` without loading settings or initializing the telemetry core. Help
is a caller action (print usage and exit), not a startup request.

#### Scenario: Help options are not initialized

- **WHEN** `initialize(options, loaded)` receives options with `help = true`
- **THEN** it returns `InvalidArgument` and does not touch the settings files or any component

#### Scenario: Missing directories are rejected

- **WHEN** a manually constructed options value has both directory fields empty
- **THEN** the overload returns `InvalidArgument` through the settings-loading path and does not
  initialize

### Requirement: Runnable command-line settings example

The project SHALL provide an `ex_app_cli_settings` executable that creates a local settings directory and an output directory in the current working directory, writes the settings files (with `collect_interval_ns` set to one second for metrics and chrono), parses the standard command-line options, initializes `TelemetryCore` through `initialize(options, loaded)`, runs a paced fifteen-second workload, writes logs, metrics, several nested traces, and periodic chrono snapshots, and exits within one minute.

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

### Requirement: Logger self-metrics are bound after the metric provider starts

After the metric provider starts and before tracing, `TelemetryCore` SHALL
obtain the `logging`/`1` meter and bind it to the already-created logger. The
logger SHALL expose `accepted`, the three `dropped.*`, `suppressed_repeat_total`,
and `suppressed_rate_total` through the provider; records emitted before the
binding stay uncounted. A binding failure SHALL fail initialization with the
provider error and roll back the components created so far.

#### Scenario: Harvest contains the logger counters

- **WHEN** initialization succeeds and the provider harvests a batch
- **THEN** the batch contains the six logging counters on meter `logging`/`1`

#### Scenario: Records before binding are not counted

- **WHEN** the time-base client emits a diagnostic before the logger meter is
  bound
- **THEN** the record is delivered normally and no logging counter changes

#### Scenario: Logger counter capacity failure fails startup

- **WHEN** the provider cannot create the logging meter or a required counter
- **THEN** initialization returns the provider error, stops the logger, and
  rolls back the components created so far

#### Scenario: Direct logger construction without a meter still works

- **WHEN** an application constructs a logger directly with `core::NullMeter`
- **THEN** logging works without counter registration
