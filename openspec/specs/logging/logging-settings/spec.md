# logging/logging-settings Specification

## Purpose

Reads an explicitly supplied logging settings file, merges it with environment overrides using documented precedence, and turns the merged result into logger construction configuration without touching any hot path. Settings mapping validates through the logger config factories per ADR 0113.

These logging loaders remain best-effort with documented diagnostics and partial values; the additive `load_validated_app_settings` boundary rejects any non-empty subsystem diagnostics before startup constructs policies or supervision without changing the loader contract (ADR 0119).

## Requirements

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

The loader SHALL be best effort: missing/malformed input SHALL record a diagnostic and
keep the last valid/default field value while populating merged settings; it MUST NOT
abort, throw or stop logger initialization. Presence flags for
`spsc_ring_buffer_capacity`, `max_producer_threads`, `message_capacity`,
`max_file_size_bytes` SHALL be set only when present and validated; rejected values
leave flags false. Malformed `spam_protection` subfields SHALL be diagnosed
independently; siblings merge.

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

`Settings::max_file_size_set` SHALL be true only when
`max_file_size_bytes` was present in a source (`sinks.file.max_file_size_bytes`
or the documented environment override) and successfully parsed. A rejected or
absent value SHALL leave it false. An explicit `0` SHALL count as present and
request unlimited size.

#### Scenario: Explicit file size is flagged

- **WHEN** the settings file sets `sinks.file.max_file_size_bytes` to `4096`
- **THEN** the merged value is `4096` and `max_file_size_set` is true

#### Scenario: Environment file size is flagged

- **WHEN** `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` is set and no file value applies
- **THEN** the merged value comes from the environment and
  `max_file_size_set` is true

#### Scenario: Rejected or absent file size is not flagged

- **WHEN** no source sets `max_file_size_bytes`, or the only supplied value is
  rejected
- **THEN** `max_file_size_set` is false and the file-sink configuration keeps its default

#### Scenario: Explicit zero is flagged

- **WHEN** a source sets `sinks.file.max_file_size_bytes` to `0`
- **THEN** `max_file_size_set` is true and the merged value requests unlimited
  size

#### Scenario: Legacy flat file size is flagged

- **WHEN** a source sets the retired top-level `max_file_size_bytes`
- **THEN** a diagnostic names `sinks.file.max_file_size_bytes`, the value is ignored, and `max_file_size_set` is false

### Requirement: Merged settings apply to logger configuration

Settings mapping SHALL produce validated `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig` and `ValidatedComLoggerConfig` values from merged settings. File maps level, log root directory, max file size, poll interval and `spam_protection`; console/COM map common policies; COM maps `sinks.com.service_name`/`throttle` and preserves app id. `ValidatedFileLoggerConfig::throttle()` SHALL NOT derive from `spam_protection`; views live with settings.

#### Scenario: File config receives every mapped field

- **WHEN** merged settings set level `warning`, `sinks.file.log_root_directory` `/var/log/hil`, `sinks.file.max_file_size_bytes` `4096`, worker poll interval `5000`, and an anti-spam policy with a `5000` message quota
- **THEN** the mapped `ValidatedFileLoggerConfig` carries those values in nested `policy`/`file`,
  including `policy.worker_poll_interval_us == 5000` and
  `policy.spam_protection.max_messages_per_sec_per_shard == 5000`

#### Scenario: Console config receives the poll interval

- **WHEN** merged settings set worker poll interval and anti-spam policy
- **THEN** the applied `ConsoleLogger` config carries those values, including
  the anti-spam policy

#### Scenario: COM config receives common fields

- **WHEN** merged settings set a level, poll interval, anti-spam policy, and `sinks.com.service_name`/`throttle` while the application id is set separately
- **THEN** the applied `ValidatedComLoggerConfig` carries the common settings and sink fields and preserves the separately supplied application id

#### Scenario: Settings do not synthesize the file throttle

- **WHEN** merged settings enable repeat suppression and a message quota but do
  not configure a file throttle
- **THEN** the mapped `ValidatedFileLoggerConfig` carries the anti-spam policy in `policy().spam_protection` and leaves `throttle().enabled` false

#### Scenario: Empty affinity means OS placement

- **WHEN** a `ValidatedFileLoggerConfig` is built from merged settings through its settings factory
- **THEN** `worker_thread` carries no affinity request and the OS places the
  writer thread

#### Scenario: Absent anti-spam settings keep the default policy

- **WHEN** neither settings source provides `spam_protection`
- **THEN** the merged policy equals a default `SpamProtectionConfig`
  (repeat suppression off, `Fatal` bypass)

### Requirement: Settings initialization is uniform across loggers

`ConsoleLogger`, `FileLogger` and `ComLogger` SHALL each provide
`initialize(const Settings&, M* meter = nullptr) noexcept`. Each overload SHALL
run `check_capacity` for its compile-time capacities, map the accepted settings
through the corresponding `make_validated_*_config` settings factory, and delegate to its validated config overload; these documented `initialize(const Settings&)` convenience overloads validate internally. A
capacity violation SHALL return `InvalidArgument`.

#### Scenario: Every logger initializes from the same settings

- **WHEN** a valid merged `Settings` is passed to `initialize()` on a console,
  file or COM logger
- **THEN** each logger starts its worker with the mapped level, worker spec,
  poll interval and anti-spam policy

#### Scenario: Capacity overflow is rejected uniformly

- **WHEN** the same settings explicitly exceed a logger's compile-time
  capacities
- **THEN** that logger's settings overload returns `InvalidArgument` and does
  not start a worker

#### Scenario: COM transport identity is applied separately

- **WHEN** the COM policy applies common settings to a config whose
  service name and application id were set by the policy
- **THEN** the common fields change and the service name and application id are
  preserved

### Requirement: Explicit compile-time capacity limits are checked

An explicitly configured `spsc_ring_buffer_capacity`, `max_producer_threads`, or `message_capacity` SHALL be checked against the selected logger's compile-time limits. A value above a limit SHALL produce `InvalidArgument` and a diagnostic; it MUST NOT be silently truncated.

#### Scenario: Excess explicit ring capacity is rejected

- **WHEN** a source explicitly sets `spsc_ring_buffer_capacity` above the target logger's compile-time shard capacity
- **THEN** the capacity check returns `ErrorCode::InvalidArgument` and the diagnostic names both values

#### Scenario: Excess explicit message capacity is rejected
- **WHEN** a source explicitly sets `message_capacity` above the target logger's compile-time `MessageCapacity`
- **THEN** the capacity check returns `ErrorCode::InvalidArgument` and the diagnostic names both values

#### Scenario: Fitting explicit capacities pass

- **WHEN** explicit ring capacity, producer-thread count, and message capacity are all less than or equal to the target logger's limits
- **THEN** the capacity check returns OK and the logger can be initialized from the applied config

### Requirement: Default capacities are never checked

Values not explicitly provided by any source SHALL NOT participate in the capacity check, so `LoggerOptions` defaults larger than a logger's template limits cannot reject that logger.

#### Scenario: Default capacities do not reject a smaller logger

- **WHEN** no source sets capacity or producer-thread count, and the target logger's template limits are smaller than the `LoggerOptions` defaults
- **THEN** the capacity check returns OK and the logger uses its compile-time limits

### Requirement: Message capacity explicit presence is tracked

The system SHALL record whether `message_capacity` was explicitly provided by
any source **and successfully validated**, using a `message_capacity_set` flag,
so that only accepted explicit values participate in the compile-time capacity
check.

#### Scenario: Explicit message capacity is flagged

- **WHEN** a source sets `message_capacity` to a valid positive value
- **THEN** `message_capacity_set` is `true` in the merged `Settings`

#### Scenario: Rejected message capacity is not flagged

- **WHEN** a source sets `message_capacity` to a wrong-typed, zero or
  out-of-range value
- **THEN** `message_capacity_set` remains `false` and the default value does not
  participate in the capacity check

#### Scenario: Default message capacity is not flagged

- **WHEN** no source sets `message_capacity`
- **THEN** `message_capacity_set` is `false` and the default value does not
  participate in the capacity check

### Requirement: Settings loading is cold path only

Loading, validation, diagnostics, and config application SHALL execute before logger initialization and SHALL NOT be invoked from a logging producer path. The loader may allocate (`std::string`, `nlohmann::json`, diagnostic storage); steady-state logging SHALL retain its zero-allocation and wait-free guarantees.

#### Scenario: Producer path is untouched

- **WHEN** a logger is initialized from loaded settings and producers then log in a measured window
- **THEN** the existing zero steady-state allocation and wait-free latency tests still pass without new allocations attributed to settings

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

### Requirement: Nested sink sections separate provider and sink settings

`logging.json` SHALL keep provider options at the top level and carry
sink-specific settings under `sinks.<kind>`: `sinks.file` for
`log_root_directory`/`max_file_size_bytes` and `sinks.com` for
`service_name`/`throttle`. An absent `sinks` object SHALL be valid.

#### Scenario: Provider options remain top-level

- **WHEN** a logging file sets `initial_log_level`, capacities, poll interval, and anti-spam policy without a `sinks` object
- **THEN** the merged provider options carry those values and both sink sections remain unconfigured

#### Scenario: File sink settings are nested

- **WHEN** a logging file sets `sinks.file.log_root_directory` and `sinks.file.max_file_size_bytes`
- **THEN** the file-sink configuration carries those values and the common logger options do not expose file-sink fields

#### Scenario: COM sink settings are nested

- **WHEN** a logging file sets `sinks.com.service_name` and `sinks.com.throttle`
- **THEN** the merged COM sink configuration carries the service name and throttle policy

#### Scenario: Missing sink section is valid

- **WHEN** a logging file contains only provider options and no `sinks` object
- **THEN** loading succeeds with no diagnostic and both sink configurations keep their defaults

#### Scenario: Sink configuration is serialized canonically

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on merged logging settings with configured sinks
- **THEN** the text names each configured sink and its fields, the formatter output equals `to_string()`, and the JSON uses `sinks.com` and never emits `sinks.iceoryx2`

### Requirement: COM sink is the primary logging sink configuration

The loader SHALL accept `sinks.com` as the primary sink without requiring
`sinks.file`. Invalid known sink fields SHALL be diagnostics; identity
(`app_id`) and fixed capacities SHALL NOT be configurable there.

#### Scenario: COM-only profile loads

- **WHEN** a logging file configures only `sinks.com` and omits `sinks.file`
- **THEN** loading succeeds and the file-sink configuration remains absent

#### Scenario: Invalid COM field keeps siblings

- **WHEN** `sinks.com` contains a valid `service_name` and an invalid `throttle.enabled`
- **THEN** the service name is merged, the throttle keeps its previous value, and one diagnostic names `sinks.com.throttle.enabled`

#### Scenario: Identity and capacity fields are not sink settings

- **WHEN** a logging file puts `app_id`, `max_subscribers`, or `history_size` inside `sinks.com`
- **THEN** those keys are ignored as unknown sink fields and the identity and shared log-service capacities keep their existing sources

### Requirement: Retired legacy flat file fields are rejected

Top-level `log_root_directory`, `max_file_size_bytes` and the legacy `sink`
object SHALL be treated as retired in logging JSON: their values SHALL NOT be
applied, each SHALL produce a diagnostic naming the retired field and its
`sinks.file.*` replacement (or `sinks.file` for `sink`), and loading SHALL
return failure while applying remaining valid fields. `sinks.file` SHALL win
when both are present.

#### Scenario: Retired flat fields are rejected

- **WHEN** a logging file sets top-level `log_root_directory` and `max_file_size_bytes` and no `sinks.file`
- **THEN** loading returns failure, diagnostics name `sinks.file.log_root_directory` and `sinks.file.max_file_size_bytes`, and the file sink stays unconfigured

#### Scenario: Nested file sink wins while retired flat field is rejected

- **WHEN** a logging file sets both top-level `log_root_directory` and `sinks.file.log_root_directory`
- **THEN** the nested value is applied and one diagnostic names the retired top-level field

#### Scenario: Retired legacy sink object is rejected

- **WHEN** a logging file contains a top-level `sink` object without `sinks.file`
- **THEN** loading returns failure with a diagnostic naming `sink` as retired, and the file sink keeps its defaults

### Requirement: Retired iceoryx2 sink key is rejected

The logging loader SHALL treat `sinks.iceoryx2` as retired: it SHALL NOT apply its values, SHALL record a diagnostic naming the retired key and its `sinks.com` replacement, and SHALL return failure while applying remaining valid fields. When both `sinks.com` and `sinks.iceoryx2` are present, `sinks.com` SHALL apply and the retired key SHALL still produce a diagnostic.

#### Scenario: Retired iceoryx2 sink key is rejected

- **WHEN** a logging file contains `sinks.iceoryx2` and no `sinks.com`
- **THEN** loading returns failure with a diagnostic naming `sinks.com`, and the COM sink keeps its defaults

#### Scenario: Canonical COM sink wins while retired key is rejected

- **WHEN** a logging file contains both `sinks.com.service_name` and `sinks.iceoryx2.service_name`
- **THEN** the `sinks.com` value is applied and one diagnostic names the retired `sinks.iceoryx2` key

#### Scenario: Nested retired key is rejected

- **WHEN** a logging file sets `sinks.iceoryx2.throttle.enabled`
- **THEN** loading returns failure with a diagnostic naming `sinks.com` and the retired value is not applied
