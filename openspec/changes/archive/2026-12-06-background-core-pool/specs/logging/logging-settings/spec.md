# Spec Delta

## MODIFIED Requirements

### Requirement: Environment overrides are documented and typed

The system SHALL apply these environment overrides, each parsed with the same
validation as the JSON field it replaces: `NEXIGEN_LOG_LEVEL`, `NEXIGEN_LOG_DIR`,
`NEXIGEN_LOG_MAX_FILE_SIZE_BYTES`, `NEXIGEN_LOG_RING_CAPACITY`,
`NEXIGEN_LOG_MAX_PRODUCER_THREADS`, and `NEXIGEN_LOG_MESSAGE_CAPACITY`.
Environment values SHALL override the settings file field by field; unset
variables SHALL leave the file or default value untouched.

#### Scenario: Level override parses enum names

- **WHEN** `NEXIGEN_LOG_LEVEL=debug` and no file value applies
- **THEN** the merged `initial_log_level` is `LogLevel::Debug`

#### Scenario: Affinity override accepts a core list

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY` is set in the environment
- **THEN** the value is ignored and no worker affinity is applied from it

#### Scenario: Unset variables do not erase file values

- **WHEN** a file sets `max_file_size_bytes` and `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES`
  is unset
- **THEN** the merged `max_file_size_bytes` equals the file value

#### Scenario: Message capacity override parses a positive integer

- **WHEN** `NEXIGEN_LOG_MESSAGE_CAPACITY=256` and no file value applies
- **THEN** the merged `message_capacity` equals `256` and `message_capacity_set` is
  `true`

### Requirement: Invalid input degrades to best effort

The loader SHALL be best effort: a missing file, malformed JSON, a field of the
wrong type, or an unparsable value SHALL be recorded as a diagnostic and SHALL
leave the last valid or default value for that field. The loader MUST still
populate merged settings and MUST NOT abort, throw, or require the caller to stop
logger initialization.

Presence flags for `spsc_ring_buffer_capacity`, `max_producer_threads`,
`message_capacity`, and `max_file_size_bytes` SHALL be set only when the
corresponding field was present and successfully parsed and validated. A rejected
value SHALL leave its flag false, so the default value does not become an
explicit capacity or size request.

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

- **WHEN** a settings file still supplies a `worker_thread` object
- **THEN** the loader ignores it and no worker placement flag is set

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
`message_capacity_set`, and `max_file_size_set`.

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
  `message_capacity_set`, and `max_file_size_set`, and the formatter output
  equals `to_string()`

### Requirement: Merged settings apply to logger configuration

The system SHALL provide apply helpers that populate a `FileLoggerConfig`, a
`ConsoleLoggerConfig` and an `Iceoryx2LoggerConfig` from merged settings. The
file mapping SHALL transfer the log level, log root directory, maximum file
size, worker poll interval, and `spam_protection`; the console mapping SHALL
transfer the initial level, the worker poll interval, and `spam_protection`; the
iceoryx2 mapping SHALL transfer the initial level, the worker poll interval, and
`spam_protection`, while preserving the configured service name and application
identifier. The file throttle (`FileLoggerConfig::throttle`) SHALL NOT be
synthesized from `spam_protection`: it remains an independent policy for callers
that configure the file logger directly, so settings users get one anti-spam
policy instead of two overlapping rate limiters. The application name SHALL be
supplied separately through the app layer, not through logging settings.
Returned string views SHALL remain valid while the source `logging::Settings` is
alive.

#### Scenario: File config receives every mapped field

- **WHEN** merged settings set level `warning`, root `/var/log/hil`, max file
  size `4096`, worker poll interval `5000`, and an anti-spam policy with a
  `5000` message quota
- **THEN** the applied `FileLoggerConfig` carries those values, including
  `worker_poll_interval_us == 5000`, and
  `spam_protection.max_messages_per_sec_per_shard == 5000`

#### Scenario: Console config receives the poll interval

- **WHEN** merged settings set worker poll interval and anti-spam policy
- **THEN** the applied `ConsoleLogger` config carries those values, including
  the anti-spam policy

#### Scenario: Iceoryx2 config receives common fields

- **WHEN** merged settings set a level, poll interval and anti-spam policy while
  the iceoryx2 service name and application id are set separately
- **THEN** the applied `Iceoryx2LoggerConfig` carries the common settings and
  preserves the separately supplied service name and application id

#### Scenario: Settings do not synthesize the file throttle

- **WHEN** merged settings enable repeat suppression and a message quota but do
  not configure a file throttle
- **THEN** the applied `FileLoggerConfig` carries the anti-spam policy and
  leaves `throttle.enabled` false

#### Scenario: Empty affinity means OS placement

- **WHEN** a `FileLoggerConfig` is built from merged settings
- **THEN** the config carries no worker affinity request and the OS places the
  writer thread

#### Scenario: Absent anti-spam settings keep the default policy

- **WHEN** neither settings source provides `spam_protection`
- **THEN** the merged policy equals a default `SpamProtectionConfig`
  (repeat suppression off, `Fatal` bypass)

## REMOVED Requirements

### Requirement: Canonical and legacy worker settings merge deterministically

**Reason**: Background thread placement now comes from the application-level
`background_cpus` pool rather than a per-subsystem `worker_thread` setting, so
there is no logging worker thread spec left to merge.

**Migration**: Remove `worker_thread` (and the legacy affinity inputs) from
`logging.json`; declare background cores in the suite manifest
`background_cpu_affinity` (or the application's `application.json`
`background_cpus`).
