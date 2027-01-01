# app/settings Specification

## Purpose

Defines the application-level settings pipeline: the aggregate `Settings` value and the `AppSettingsPaths` locations consumed by `Application::create`/`TelemetryCore::initialize`, assembled by delegating to the six subsystem settings loaders (logging, metrics, tracing, chrono, supervision and application). The existing loaders stay best-effort with documented diagnostics/partial values; immutable `ValidatedAppSettings`/`ValidatedSupervisionSettings` values (with matching `to_string()`/JSON shape for clean settings) and the strict fail-closed `load_validated_app_settings`/`load_validated_supervision_settings` boundary are layered additively over them for startup (ADR 0119, `app/validated-settings`).

## Requirements

### Requirement: App settings aggregate every subsystem

`Settings` SHALL carry `logging`, `metrics`, `chrono`, `supervision`, `background_cpus`,
plus `const tracing::Settings& tracing() const` over incomplete storage and
`set_tracing(tracing::Settings)` publishing a merged value shared by copies.
`AppSettingsPaths` SHALL carry the six single settings locations;
`load_app_settings(paths, out)` loads all via subsystem and application loaders. Status
SHALL be `SystemError` for an unreadable file, `InvalidArgument` if a diagnostic exists,
else OK.

#### Scenario: One call loads all three subsystems

- **WHEN** `load_app_settings` receives six valid settings locations
- **THEN** the output contains merged options for all six and the status is OK

#### Scenario: Worst status is reported

- **WHEN** logging loads cleanly but the metrics file cannot be read
- **THEN** `load_app_settings` returns `SystemError` while still populating every
  subsystem it could read

#### Scenario: Tracing settings are reached through the accessor

- **WHEN** a caller reads the aggregate's tracing settings
- **THEN** it calls `tracing()` and receives the same merged values the member held before, and the aggregate header does not include the tracing settings tree

#### Scenario: A merged tracing value is published before it is read

- **WHEN** the loader or a setup step publishes a merged tracing value with `set_tracing`
- **THEN** `tracing()` returns that value, and copies of the aggregate made after the call share it

### Requirement: Application name is app-level

`Settings` SHALL carry an `app_name` member holding the application's telemetry name, supplied by the caller (from the command line) and applied to the logger, metrics sink, and trace sink during initialization. A default-constructed `Settings` SHALL leave `app_name` empty; an empty `app_name` SHALL mean no application identity is imposed.

#### Scenario: App name is set on the aggregate

- **WHEN** a populated `Settings` carries a non-empty `app_name`
- **THEN** the member equals the supplied value and `to_string()` names it

#### Scenario: Empty app name is allowed

- **WHEN** `Settings` is default-built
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

#### Scenario: Chrono settings render through Settings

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

### Requirement: Application identifier is app-level

`Settings` SHALL carry an `app_id` member holding the application's canonical 16-byte telemetry
identifier, supplied by the caller from the command line and applied to the logger, metrics sink,
and trace sink during initialization. A default-constructed `Settings` SHALL leave the identifier
unset; an unset identifier SHALL mean the selected policy keeps its own fallback identity.

#### Scenario: Identifier is set on the aggregate

- **WHEN** a populated `Settings` carries the identifier `CN_LOOP_1`
- **THEN** the member renders as `CN_LOOP_1` and `to_string()` names it

#### Scenario: Unset identifier is allowed

- **WHEN** `Settings` is default-built
- **THEN** `app_id` is unset and no runtime identity is imposed on the policy

#### Scenario: Identifier reaches every sink

- **WHEN** `TelemetryCore` initializes a policy with a `Settings` carrying `RECV`
- **THEN** the logger, metric sink, and trace sink are configured with `RECV`

#### Scenario: Identifier renders and serializes

- **WHEN** a `Settings` with a set `app_id` is rendered with `to_string()`, `std::format("{}", settings)`, and `to_json`
- **THEN** the text and JSON include the identifier, and the formatter output equals `to_string()`

### Requirement: Supervision settings are serializable

`SupervisionSettings` SHALL provide member and free `to_string()`, a `std::formatter`
specialization, non-throwing ADL `to_json` and a non-throwing static `from_json` factory
under `JSON_NOEXCEPTION=1`. A missing `supervision.json` file SHALL leave the settings
unloaded with empty fields and no diagnostic.

#### Scenario: Supervision settings render and serialize

- **WHEN** a populated `SupervisionSettings` is rendered with `to_string()`, `std::format("{}", s)`, and `to_json`
- **THEN** the text and JSON name every field (checkpoint, health, claim, function group, trigger) and the formatter output equals `to_string()`

#### Scenario: Missing file leaves supervision unloaded

- **WHEN** no `supervision.json` is present
- **THEN** the loader records `loaded = false`, leaves every field empty, and reports no diagnostic

#### Scenario: Hostile JSON leaves settings unchanged

- **WHEN** static `from_json` receives a non-object or wrong field types, or a document carrying extra fields
- **THEN** invalid input fails atomically without escaping under `JSON_NOEXCEPTION=1`, unknown fields are ignored while every present valid known field parses, and no field is corrupted

### Requirement: Application settings carry the background core pool

`app::Settings` SHALL expose `background_cpus()` returning `const nexigen::runtime::CpuSet&`
naming the CPUs shared by the application's background threads (immutable snapshot updated through `with_background_cpus`/builder). `TelemetryCore`
SHALL apply this set to the signal watcher, and to the logger, metrics, and
tracing background threads, before any of them starts. An empty set SHALL
preserve inherited attributes. The field SHALL participate in the settings
diagnostic and JSON serialization.

#### Scenario: Empty pool preserves inheritance

- **WHEN** `background_cpus` is left at its default
- **THEN** the signal watcher applies no affinity and keeps the process's
  inherited placement

#### Scenario: Explicit pool is applied to the watcher

- **WHEN** `background_cpus` names one or more CPUs
- **THEN** the signal watcher thread runs with that affinity while the caller's
  thread is unchanged

#### Scenario: The pool round-trips through settings JSON

- **WHEN** `Settings` with a non-empty `background_cpus` is serialized
- **THEN** the JSON contains the CPU set and parsing it back preserves the set

### Requirement: Runtime settings resolution order is fixed

The application SHALL resolve settings in the order `defaults -> snapshot files
selected by --settings -> documented narrow environment overrides -> CLI
overrides`. Without `--settings`, subsystem loaders SHALL still apply built-in
defaults and the narrow environment overrides instead of skipping them. Only
documented per-subsystem environment variables SHALL override loaded values;
other environment names SHALL have no effect.

#### Scenario: Snapshot files form the base layer

- **WHEN** `--settings` points at a valid snapshot directory and no environment or CLI override is supplied
- **THEN** merged settings equal the snapshot file values merged over built-in defaults

#### Scenario: Narrow environment overrides the snapshot

- **WHEN** the snapshot sets a logging or metrics field and the child environment supplies the documented override variable for that field
- **THEN** the merged setting takes the environment value

#### Scenario: CLI log level overrides the environment

- **WHEN** the snapshot and `NEXIGEN_LOG_LEVEL` select `debug` and `--log-level warning` is supplied
- **THEN** the merged logging level is `warning`

#### Scenario: No settings directory applies defaults and environment

- **WHEN** no `--settings` directory is supplied and a documented environment override is present
- **THEN** the application starts from built-in defaults with that override applied, and the standalone default metrics interval remains one second

#### Scenario: Unrelated environment names are ignored

- **WHEN** the environment contains a variable that is not a documented settings override or reserved runtime identity variable
- **THEN** merged application settings are unchanged
