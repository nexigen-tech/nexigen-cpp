# app/application-phase Specification

## Purpose

Defines an explicit application lifecycle phase vocabulary and early reporter that reports phase transitions to the Execution Manager before telemetry initialization, without adding an application heartbeat or changing PHM process lifecycle events.

## Requirements

### Requirement: Application phase vocabulary

`nexigen::app` SHALL expose `ApplicationPhase` as a scoped enum with exactly `Created`, `Initializing`, `Initialized`, `Running`, `Terminating`, `Terminated`, and `Failed`, plus the full project conversion set: `to_string(ApplicationPhase)` and `from_string(std::string_view, ApplicationPhase&)`, non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter<ApplicationPhase>` specialization.

#### Scenario: Every phase round-trips through names, JSON, and formatting

- **WHEN** each `ApplicationPhase` value passes through `to_string`, `from_string`, `to_json`, `from_json`, and `std::format("{}", phase)`
- **THEN** every canonical name round-trips, the formatter output equals `to_string`, and hostile JSON leaves the destination unchanged without throwing

### Requirement: Application lifecycle event payload

`nexigen::app` SHALL expose a fixed-size, trivially copyable `ApplicationLifecycleEvent` usable as `com::concepts::Message`, carrying the bounded application name, `app_id`, pid, phase, bounded detail text, monotonic sequence, and `CLOCK_MONOTONIC_RAW` timestamp. It SHALL provide a cold-path `to_string() const` member plus free helper, `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`.

#### Scenario: Event round-trips through JSON and diagnostics

- **WHEN** an `ApplicationLifecycleEvent` with application, id, pid, phase, detail, sequence, and timestamp passes through JSON, `to_string()`, and `std::format("{}", event)`
- **THEN** every field is preserved, the text names the application, id, phase, and detail, and formatter output equals the member output

#### Scenario: Hostile event JSON leaves the event unchanged

- **WHEN** `from_json` receives a non-object, a wrong-typed field, an overlong detail, or an unknown phase name
- **THEN** the destination keeps its previous values and no exception escapes

#### Scenario: Event bounds are compile-time pinned

- **WHEN** the event header is compiled
- **THEN** its name, id, pid, phase, sequence, timestamp, and detail accessors stay within the fixed message bounds and its size and alignment match the pinned layout

### Requirement: Early lifecycle reporter precedes telemetry initialization

`Application` SHALL construct its lifecycle reporter immediately after `com::Node` creation and before `TelemetryCore::initialize`. The reporter SHALL publish typed `ApplicationLifecycleEvent` samples on `Nexigen/<run_id>/EM/State/<app>` through a typed `Publisher` and companion `EventNotifier`, beginning with `Created` and `Initializing` during bootstrap. Creation and publication failures SHALL be best-effort degradations that do not block application startup or telemetry initialization.

#### Scenario: Reporter exists before telemetry workers start

- **WHEN** `Application::create` runs with valid identity
- **THEN** the lifecycle reporter is created after the node and before `TelemetryCore::initialize`, and the EM receives `Created` and `Initializing` before any telemetry worker starts

#### Scenario: Telemetry initialization failure reports Failed with reason

- **WHEN** `TelemetryCore::initialize` fails during application creation
- **THEN** the reporter attempts to publish `Failed` with a bounded reason naming the failure before `create` returns its error

#### Scenario: Reporter channel failure does not block startup

- **WHEN** the lifecycle channel cannot be created or a bootstrap publication fails
- **THEN** application creation continues, the degradation is visible in diagnostics/logging, and later phase reports become harmless no-ops

### Requirement: Explicit lifecycle phase transitions

The application runtime SHALL publish `Initialized` via `report_initialized()` and `Running` via `report_ready()` (normally the `Initialized`→`Running` transition; direct `report_ready()` stays valid). Shutdown SHALL publish `Terminating` then best-effort `Terminated`; failures SHALL publish `Failed` with a bounded reason. Each successful publication SHALL increment the sequence and stamp `CLOCK_MONOTONIC_RAW`; no periodic phase heartbeat SHALL be emitted.

#### Scenario: Explicit initialization and readiness order

- **WHEN** an application calls `report_initialized()` and then `report_ready()`
- **THEN** the EM receives `Initialized` followed by `Running` with increasing sequence numbers and monotonic raw timestamps

#### Scenario: Shutdown reports Terminating then Terminated

- **WHEN** the application shuts down normally
- **THEN** it publishes `Terminating` followed by a best-effort `Terminated`, and a failed `Terminated` publication does not prevent shutdown from completing

#### Scenario: Failure carries a reason

- **WHEN** application initialization or runtime fails and reports `Failed`
- **THEN** the published event carries phase `Failed` with a bounded detail describing the cause

#### Scenario: No periodic phase heartbeat exists

- **WHEN** an application remains in one phase for several seconds
- **THEN** no additional `ApplicationLifecycleEvent` is published until another explicit phase transition occurs

### Requirement: Lifecycle reporter diagnostics and serialization

`ApplicationLifecycleReporter` SHALL provide a cold-path `to_string() const` member plus free helper, a `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` for its diagnostic snapshot under `JSON_NOEXCEPTION=1`. Hostile JSON SHALL leave the destination diagnostic snapshot unchanged.

#### Scenario: Reporter diagnostics round-trip and format

- **WHEN** the reporter's diagnostic snapshot passes through JSON, `to_string()`, and `std::format("{}", reporter)`
- **THEN** the application, id, last phase, and sequence are preserved or named, and formatter output equals the member output

#### Scenario: Hostile reporter JSON is ignored

- **WHEN** reporter diagnostic JSON contains wrong types or an unknown phase
- **THEN** the destination keeps its previous values without throwing

### Requirement: EM owns final lifecycle and observers use EM status

The EM SHALL remain the owner of final lifecycle, exit/restart policy, attempt, and restart decisions; PHM `ProcessLifecycleState` and its lifecycle events SHALL remain unchanged. Observers SHALL read application phase only through the EM snapshot and `app_phase` log, never by subscribing directly to the app-to-EM lifecycle channel, and no separate application heartbeat SHALL be added.

#### Scenario: Phase reports do not replace EM lifecycle decisions

- **WHEN** an application reports `Failed`, `Terminating`, or `Terminated` phase
- **THEN** EM lifecycle execution, PHM `ProcessLifecycleEvent` publication, and restart policy follow their existing EM/PHM contracts rather than the phase report

#### Scenario: PHM lifecycle vocabulary is unchanged

- **WHEN** the application lifecycle phase feature is enabled
- **THEN** the PHM `ProcessLifecycleState` values and `ProcessLifecycleEvent` contract remain `Running`, `Terminating`, `Terminated`, and `Failed` with unchanged meanings

#### Scenario: Observer reads phase from EM status

- **WHEN** an observer consumes the EM status snapshot and EM logs
- **THEN** it sees the reported phase and `app_phase` changes without subscribing to `Nexigen/<run_id>/EM/State/<app>`
