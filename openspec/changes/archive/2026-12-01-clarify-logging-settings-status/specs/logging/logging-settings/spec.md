# Spec Delta

## MODIFIED Requirements

### Requirement: Invalid input degrades to best effort

The loader SHALL be best effort: a missing file, malformed JSON, a field of the
wrong type, or an unparsable value SHALL be recorded as a diagnostic and SHALL
leave the last valid or default value for that field. The loader MUST still
populate merged settings and MUST NOT abort, throw, or require the caller to stop
logger initialization.

Presence flags for `spsc_ring_buffer_capacity`, `max_producer_threads`,
`message_capacity`, `max_file_size_bytes`, `worker_thread` and the canonical
worker CPU set SHALL be set only when the corresponding field was present and
successfully parsed and validated. A rejected value SHALL leave its flag false,
so the default value does not become an explicit capacity or size request and a
malformed worker spec is not partially applied.

A malformed subfield inside `spam_protection` SHALL be diagnosed independently;
accepted sibling subfields SHALL still merge and SHALL NOT be discarded with the
bad one.

#### Scenario: Malformed JSON is reported but does not stop the load

- **WHEN** the settings file contains invalid JSON
- **THEN** the call returns a failure `Status`, the diagnostics name the local
  source and parse problem, and the merged settings keep the default values

#### Scenario: Invalid enum value keeps the previous value

- **WHEN** the settings file sets `initial_log_level` to `"chatty"`
- **THEN** a diagnostic is recorded and `initial_log_level` remains the default

#### Scenario: Malformed capacity is not an explicit request

- **WHEN** a settings file or environment variable sets a capacity field to a
  wrong type, zero where a positive value is required, or an out-of-range value
- **THEN** a diagnostic is recorded, the corresponding `*_set` flag remains
  false, the capacity check passes, and a default logger can still initialize

#### Scenario: Malformed worker spec leaves worker flags false

- **WHEN** `worker_thread` contains an invalid name, CPU list, policy, priority
  or mode
- **THEN** a diagnostic is recorded, `worker_thread_set` and `worker_cpus_set`
  remain false, and a console logger stays unpinned instead of applying a
  partially parsed spec

#### Scenario: Missing files produce no diagnostics

- **WHEN** the supplied path is absent
- **THEN** the returned `Status` is OK and the diagnostic list is empty

#### Scenario: One invalid anti-spam field keeps its siblings

- **WHEN** `spam_protection` sets a valid message quota and an invalid
  `bypass_min_level`
- **THEN** the quota is merged, the level keeps its previous value, and one
  diagnostic names `spam_protection.bypass_min_level`

#### Scenario: Malformed file size is not an explicit request

- **WHEN** a source sets `max_file_size_bytes` to a negative value or a
  non-integer
- **THEN** a diagnostic is recorded, `max_file_size_set` remains false, and the
  merged size keeps its previous value

### Requirement: Settings diagnostics are serializable

`logging::Settings` SHALL provide member and free `to_string()`, a
`std::formatter` specialization, and `to_json`, but SHALL NOT provide `from_json`,
because it is reconstructed by the loader rather than deserialized. The shared
`SettingsDiagnostic` and `SettingsPath` serialization contract SHALL be provided
by `core/settings-vocabulary`. `to_string()` and `to_json` SHALL name every
presence flag: `loaded`, `ring_capacity_set`, `max_threads_set`,
`message_capacity_set`, `max_file_size_set`, `worker_thread_set` and
`worker_cpus_set`.

#### Scenario: Diagnostic renders its source and field

- **WHEN** `to_string()` is called on a diagnostic recorded for the local file's
  `initial_log_level`
- **THEN** the text names the local source, the field, and the error description

#### Scenario: Diagnostic JSON round-trips

- **WHEN** a `core::SettingsDiagnostic` passes through `to_json` then `from_json`
- **THEN** the recovered source, field, and message equal the originals under
  `JSON_NOEXCEPTION=1`

#### Scenario: Settings format through std::format

- **WHEN** `std::format("{}", settings)` is evaluated for a loaded
  `logging::Settings`
- **THEN** the result equals `settings.to_string()`

#### Scenario: Settings render every presence flag

- **WHEN** a `Settings` with every presence flag set is rendered with
  `to_string()` and `to_json`
- **THEN** both outputs name `loaded`, `ring_capacity_set`, `max_threads_set`,
  `message_capacity_set`, `max_file_size_set`, `worker_thread_set` and
  `worker_cpus_set`, and the formatter output equals `to_string()`

## ADDED Requirements

### Requirement: Settings status does not gate merged fields

`load_logging_settings` SHALL return `InvalidArgument` when any diagnostic was
recorded and `SystemError` only when a supplied file cannot be read. The returned
`Settings` SHALL still carry every merged field. `loaded` SHALL report file
presence only. A logger-initializing consumer SHALL use those fields even on a
failure status or when `loaded` is false, and SHALL surface the diagnostics; it
MAY otherwise fail fast.

#### Scenario: Environment-only fields apply with loaded false

- **WHEN** no settings file exists and `NEXIGEN_LOG_LEVEL` plus
  `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` are set
- **THEN** `loaded` is false, the merged level and size carry the environment
  values, `max_file_size_set` is true, and the status is OK

#### Scenario: Failure status keeps valid fields

- **WHEN** a settings file sets a valid level and an invalid maximum file size
- **THEN** the status is `InvalidArgument`, the level is applied, the size keeps
  its previous value, and the diagnostic names `max_file_size_bytes`

### Requirement: File-size explicit presence is tracked

`Settings::max_file_size_set` SHALL be true only when `max_file_size_bytes` was
present in a source and successfully parsed. A rejected or absent value SHALL
leave it false. An explicit `0` SHALL count as present and request unlimited
size.

#### Scenario: Explicit file size is flagged

- **WHEN** the settings file sets `max_file_size_bytes` to `4096`
- **THEN** the merged value is `4096` and `max_file_size_set` is true

#### Scenario: Environment file size is flagged

- **WHEN** `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` is set and no file value applies
- **THEN** the merged value comes from the environment and
  `max_file_size_set` is true

#### Scenario: Rejected or absent file size is not flagged

- **WHEN** no source sets `max_file_size_bytes`, or the only supplied value is
  rejected
- **THEN** `max_file_size_set` is false and the `LoggerOptions` default remains
  in the merged options

#### Scenario: Explicit zero is flagged

- **WHEN** a source sets `max_file_size_bytes` to `0`
- **THEN** `max_file_size_set` is true and the merged value requests unlimited
  size
