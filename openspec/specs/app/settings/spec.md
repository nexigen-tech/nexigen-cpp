# app/settings Specification

## Purpose

Defines the application-level settings pipeline: the aggregate `Settings` value and the `AppSettingsPaths` locations consumed by `Infrastructure::initialize`, assembled by delegating to the four subsystem settings loaders (logging, metrics, tracing, and chrono).

## Requirements

### Requirement: App settings aggregate every subsystem

The system SHALL provide `Settings` with `logging`, `metrics`, `tracing`,
`chrono`, and `supervision` members (of type `logging::Settings`,
`metrics::Settings`, `tracing::Settings`, `chrono::Settings`, and
`app::SupervisionSettings` respectively), `AppSettingsPaths` carrying the five
single settings locations (one `core::SettingsPath` per subsystem), and
`load_app_settings(paths, out)` that loads all five by delegating to the five
subsystem loaders. The aggregate status SHALL be `SystemError` if any supplied
file could not be read, otherwise `InvalidArgument` if any diagnostic was
recorded, otherwise OK.

#### Scenario: One call loads all three subsystems

- **WHEN** `load_app_settings` receives five valid settings locations
- **THEN** the output contains merged options for all five and the status is OK

#### Scenario: Worst status is reported

- **WHEN** logging loads cleanly but the metrics file cannot be read
- **THEN** `load_app_settings` returns `SystemError` while still populating every
  subsystem it could read

### Requirement: Application name is app-level

`Settings` SHALL carry an `app_name` member holding the application's telemetry name, supplied by the caller (from the command line) and applied to the logger, metrics sink, and trace sink during initialization. A default-constructed `Settings` SHALL leave `app_name` empty; an empty `app_name` SHALL mean no application identity is imposed.

#### Scenario: App name is set on the aggregate

- **WHEN** a populated `Settings` carries a non-empty `app_name`
- **THEN** the member equals the supplied value and `to_string()` names it

#### Scenario: Empty app name is allowed

- **WHEN** `Settings` is default-constructed
- **THEN** `app_name` is empty and no application identity is imposed

#### Scenario: App name renders and serializes

- **WHEN** a `Settings` with a non-empty `app_name` is rendered with `to_string()`, `std::format("{}", settings)`, and `to_json`
- **THEN** the text and JSON include the `app_name` value, and the formatter output equals `to_string()`

### Requirement: App settings are serializable

`AppSettingsPaths` and `Settings` SHALL provide member and free `to_string()` and a
`std::formatter` specialization. `AppSettingsPaths` SHALL provide non-throwing ADL
`to_json`/`from_json`; the aggregate `Settings` SHALL provide `to_json` only and
SHALL NOT provide `from_json`, because it is reconstructed by the loader. `Settings`
serialization SHALL include the `metrics`, `tracing`, `chrono`, and `supervision`
members, whose own serialization is provided by their modules.

#### Scenario: Metrics settings render and serialize

- **WHEN** `to_string()` and `to_json` are called on a populated `Settings` carrying
  a `metrics` member
- **THEN** the text and JSON name every metrics provider field plus the loaded flag
  and diagnostics

#### Scenario: Chrono settings render through App_settings

- **WHEN** `to_string()` and `to_json` are called on a populated `Settings` carrying
  a `chrono` member
- **THEN** the text and JSON include the chrono provider fields and the loaded flag

#### Scenario: Loader output has no from_json

- **WHEN** the test translation unit checks for `from_json` on `Settings`
- **THEN** the overload is absent and a compile-time assertion pins that contract

### Requirement: Settings loading is cold path only

App settings loading, validation, diagnostics, and serialization SHALL execute before `Application::initialize` (or inside it before workers start) and SHALL NOT be called from a tick, producer, or worker hot path. Steady-state ticking SHALL retain zero allocation and no locking.

#### Scenario: Tick path stays allocation-free

- **WHEN** an application runs ticks after settings were loaded
- **THEN** the tick loop performs no settings parsing, JSON access, or allocation

### Requirement: Application settings carry the signal-watcher thread spec

`app::Settings` SHALL carry a `signal_thread` field of type `core::ThreadSpec`. `TelemetryCore` SHALL start the signal watcher through a `WorkerThread` that applies this spec on its own thread before polling the signalfd. An empty spec SHALL preserve inherited attributes. The field SHALL participate in the settings diagnostic and JSON serialization.

#### Scenario: Empty spec preserves inheritance

- **WHEN** `signal_thread` is left at its default
- **THEN** the signal watcher applies no attributes and keeps the process's inherited placement

#### Scenario: Explicit spec is applied by the watcher

- **WHEN** `signal_thread` names a CPU and a scheduler
- **THEN** the signal watcher thread runs with those attributes while the caller's thread is unchanged

#### Scenario: The spec round-trips through settings JSON

- **WHEN** `Settings` with a non-empty `signal_thread` is serialized
- **THEN** the JSON contains the thread spec and parsing it back preserves every field

### Requirement: Application identifier is app-level

`Settings` SHALL carry an `app_id` member holding the application's canonical 16-byte telemetry
identifier, supplied by the caller from the command line and applied to the logger, metrics sink,
and trace sink during initialization. A default-constructed `Settings` SHALL leave the identifier
unset; an unset identifier SHALL mean the selected policy keeps its own fallback identity.

#### Scenario: Identifier is set on the aggregate

- **WHEN** a populated `Settings` carries the identifier `CN_LOOP_1`
- **THEN** the member renders as `CN_LOOP_1` and `to_string()` names it

#### Scenario: Unset identifier is allowed

- **WHEN** `Settings` is default-constructed
- **THEN** `app_id` is unset and no runtime identity is imposed on the policy

#### Scenario: Identifier reaches every sink

- **WHEN** `TelemetryCore` initializes a policy with a `Settings` carrying `RECV`
- **THEN** the logger, metric sink, and trace sink are configured with `RECV`

#### Scenario: Identifier renders and serializes

- **WHEN** a `Settings` with a set `app_id` is rendered with `to_string()`, `std::format("{}", settings)`, and `to_json`
- **THEN** the text and JSON include the identifier, and the formatter output equals `to_string()`

### Requirement: Supervision settings are serializable

`SupervisionSettings` SHALL provide member and free `to_string()`, a `std::formatter`
specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. A missing
`supervision.json` file SHALL leave the settings unloaded with empty fields and no diagnostic.

#### Scenario: Supervision settings render and serialize

- **WHEN** a populated `SupervisionSettings` is rendered with `to_string()`, `std::format("{}", s)`, and `to_json`
- **THEN** the text and JSON name every field (checkpoint, health, claim, function group, trigger) and the formatter output equals `to_string()`

#### Scenario: Missing file leaves supervision unloaded

- **WHEN** no `supervision.json` is present
- **THEN** the loader records `loaded = false`, leaves every field empty, and reports no diagnostic

#### Scenario: Hostile JSON leaves settings unchanged

- **WHEN** `from_json` receives a non-object, wrong field types, or extra fields
- **THEN** the target keeps its previous values, no exception escapes under `JSON_NOEXCEPTION=1`, and no field is corrupted
