# Spec Delta

## MODIFIED Requirements

### Requirement: Environment overrides are documented and typed

The system SHALL apply these environment overrides, each parsed with the same
validation as the JSON field it replaces: `NEXIGEN_LOG_LEVEL`, `NEXIGEN_LOG_DIR`,
`NEXIGEN_LOG_MAX_FILE_SIZE_BYTES`, `NEXIGEN_LOG_CPU_AFFINITY`,
`NEXIGEN_LOG_RING_CAPACITY`, `NEXIGEN_LOG_MAX_PRODUCER_THREADS`, and
`NEXIGEN_LOG_MESSAGE_CAPACITY`. Environment values SHALL override the settings
file field by field; unset variables SHALL leave the file or default value
untouched.

#### Scenario: Level override parses enum names

- **WHEN** `NEXIGEN_LOG_LEVEL=debug` and no file value applies
- **THEN** the merged `initial_log_level` is `LogLevel::Debug`

#### Scenario: Affinity override accepts a core list

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY=0,2-3`
- **THEN** the merged worker CPU set contains core ids 0, 2, and 3

#### Scenario: Unset variables do not erase file values

- **WHEN** a file sets `max_file_size_bytes` and `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES`
  is unset
- **THEN** the merged `max_file_size_bytes` equals the file value

#### Scenario: Message capacity override parses a positive integer

- **WHEN** `NEXIGEN_LOG_MESSAGE_CAPACITY=256` and no file value applies
- **THEN** the merged `message_capacity` equals `256` and `message_capacity_set` is
  `true`

### Requirement: Canonical and legacy worker settings merge deterministically

The logging loader SHALL read canonical `worker_thread` fields and normalize legacy
affinity inputs into the file-worker CPU set. Canonical fields SHALL override
legacy fields within the settings file; defaults, then the file, then environment
precedence SHALL remain. Canonical thread fields SHALL be file-only, legacy
environment affinity SHALL remain supported, and an explicitly empty canonical CPU
array SHALL clear a file-provided pin.

#### Scenario: Legacy environment affinity remains compatible

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY=2,64-65` is applied without a canonical file
  value
- **THEN** the merged file-worker CPU set contains CPUs 2, 64, and 65 and no uint64
  mask is formed

#### Scenario: Canonical fields override legacy fields in one source

- **WHEN** the settings file supplies both legacy affinity and
  `worker_thread.cpus`
- **THEN** the canonical CPU set wins while omitted name/policy/mode fields inherit
  normally

#### Scenario: Explicit empty canonical CPUs clear affinity

- **WHEN** the settings file supplies affinity and also sets
  `worker_thread.cpus` to `[]`
- **THEN** the merged file worker has an empty CPU set and preserves inherited
  placement

#### Scenario: Console does not inherit legacy file affinity

- **WHEN** only legacy `flush_cpu_affinity` is supplied
- **THEN** console configuration remains unpinned unless its own canonical worker
  spec is supplied

### Requirement: Invalid input degrades to best effort

The loader SHALL be best effort: a missing file, malformed JSON, a field of the
wrong type, or an unparsable value SHALL be recorded as a diagnostic and SHALL
leave the last valid or default value for that field. The loader MUST still
populate merged settings and MUST NOT abort, throw, or require the caller to stop
logger initialization.

#### Scenario: Malformed JSON is reported but does not stop the load

- **WHEN** the settings file contains invalid JSON
- **THEN** the call returns a failure `Status`, the diagnostics name the local
  source and parse problem, and the merged settings keep the default values

#### Scenario: Invalid enum value keeps the previous value

- **WHEN** the settings file sets `initial_log_level` to `"chatty"`
- **THEN** a diagnostic is recorded and `initial_log_level` remains the default

#### Scenario: Missing files produce no diagnostics

- **WHEN** the supplied path is absent
- **THEN** the returned `Status` is OK and the diagnostic list is empty

### Requirement: Settings diagnostics are serializable

`logging::Settings` SHALL provide member and free `to_string()`, a
`std::formatter` specialization, and `to_json`, but SHALL NOT provide `from_json`,
because it is reconstructed by the loader rather than deserialized. The shared
`SettingsDiagnostic` and `SettingsPath` serialization contract SHALL be provided
by `core/settings-vocabulary`.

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

## ADDED Requirements

### Requirement: Settings source is explicit

The system SHALL read logging settings only from a source path supplied by the
caller: an optional local JSON file. It MUST NOT consult implicit paths,
environment-dependent directories, or files discovered by scanning the filesystem.
Environment overrides remain a separate, documented layer.

#### Scenario: Caller supplies the path

- **WHEN** `load_logging_settings` is called with an existing settings file
- **THEN** the file is parsed and the result reports `loaded` as true

#### Scenario: Missing source is not a failure

- **WHEN** the supplied path does not exist or an empty path is supplied
- **THEN** the load completes with `loaded` false, no diagnostic for the missing
  file, and defaults or environment overrides still apply

#### Scenario: Empty path yields defaults

- **WHEN** the supplied path is empty and no environment override is set
- **THEN** the result carries default `LoggerOptions` values and reports `loaded`
  as false

### Requirement: Merge precedence is file then environment

Merged settings SHALL follow the precedence built-in defaults, then the settings
file, then environment overrides. A field that is absent from a higher-priority
source SHALL inherit the value from the lower-priority source, and a field absent
from every source SHALL keep the `LoggerOptions` default value.

#### Scenario: Environment overrides the file

- **WHEN** the file sets `initial_log_level` to `warning` and the corresponding
  environment override sets `error`
- **THEN** the merged `initial_log_level` is `error`

#### Scenario: Absent environment keeps the file value

- **WHEN** the file sets `log_root_directory` and the matching environment variable
  is unset
- **THEN** the merged `log_root_directory` equals the file value

#### Scenario: Absent everywhere keeps default

- **WHEN** neither the file nor any environment override sets
  `max_producer_threads`
- **THEN** the merged value equals the `LoggerOptions` default

### Requirement: Runnable single-file settings example

The project SHALL provide an `ex_logging_settings_simple` executable that
demonstrates the shortest loader-to-logger flow: create its own minimal settings
JSON file, load it through an explicit `core::SettingsPath`, initialize a logger
from the merged settings, emit a record, flush, and exit 0.

#### Scenario: Example creates its own input

- **WHEN** `ex_logging_settings_simple` runs with no arguments and no pre-existing
  configuration file
- **THEN** it creates a temporary directory with one settings JSON file and loads
  it through an explicit path, without requiring environment variables

#### Scenario: Logger initializes from the settings file

- **WHEN** the example has loaded the settings file
- **THEN** `FileLogger` initialization succeeds, at least one record is logged and
  flushed, and the process exits 0

#### Scenario: Failures are visible

- **WHEN** loading, logger initialization, or flush fails
- **THEN** the example prints the failure (and any loader diagnostics) and exits
  with a non-zero status

## REMOVED Requirements

### Requirement: Settings sources are explicit

**Reason**: There is one optional settings file instead of a global/local pair.

**Migration**: Pass a single `core::SettingsPath`; the second source disappears,
and a missing file keeps the old "missing source is not a failure" behavior.

### Requirement: Merge precedence is deterministic

**Reason**: The precedence chain lost the global and local layers.

**Migration**: Use defaults, then the settings file, then environment overrides;
files that carried global values must be merged into the single file.

### Requirement: Runnable simple settings example

**Reason**: The example created two files; the model now has one.

**Migration**: The replacement requirement "Runnable single-file settings example"
keeps the same executable name and flow.
