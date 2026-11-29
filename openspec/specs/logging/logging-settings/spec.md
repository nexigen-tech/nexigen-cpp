# logging/logging-settings Specification

## Purpose

Reads explicitly supplied global and local logging settings, merges them with documented precedence, and turns the merged result into logger construction configuration without touching any hot path.

## Requirements

### Requirement: Settings sources are explicit

The system SHALL read logging settings only from source paths supplied by the caller: an optional global JSON file and an optional local JSON file. It MUST NOT consult implicit paths, environment-dependent directories, or files discovered by scanning the filesystem.

#### Scenario: Caller supplies both paths

- **WHEN** `load_logging_settings` is called with existing global and local paths
- **THEN** both files are parsed in that order and the result reports `global_loaded` and `local_loaded` as true

#### Scenario: Missing source is not a failure

- **WHEN** either supplied path does not exist or an empty path is supplied
- **THEN** the load completes with the corresponding loaded flag false, no diagnostic for that source, and the other source or defaults still apply

#### Scenario: Empty paths yield defaults

- **WHEN** both supplied paths are empty
- **THEN** the result carries default `LoggerOptions` values and reports neither source as loaded

### Requirement: Merge precedence is deterministic

Merged settings SHALL follow the precedence built-in defaults, then global file, then local file, then environment overrides. A field that is absent from a higher-priority source SHALL inherit the value from the lower-priority source, and a field absent from every source SHALL keep the `LoggerOptions` default value.

#### Scenario: Local overrides global

- **WHEN** the global file sets `initial_log_level` to `warning` and the local file sets it to `debug`
- **THEN** the merged `initial_log_level` is `debug`

#### Scenario: Absent local field inherits global

- **WHEN** the global file sets `log_root_directory` and the local file omits it
- **THEN** the merged `log_root_directory` equals the global value

#### Scenario: Absent everywhere keeps default

- **WHEN** neither file nor any environment override sets `max_producer_threads`
- **THEN** the merged value equals the `LoggerOptions` default

#### Scenario: Environment has highest priority

- **WHEN** a file sets `initial_log_level` to `warning` and the corresponding environment override sets `error`
- **THEN** the merged `initial_log_level` is `error`

### Requirement: Environment overrides are documented and typed

The system SHALL apply these environment overrides, each parsed with the same validation as the JSON field it replaces: `NEXIGEN_LOG_LEVEL`, `NEXIGEN_LOG_DIR`, `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES`, `NEXIGEN_LOG_CPU_AFFINITY`, `NEXIGEN_LOG_RING_CAPACITY`, `NEXIGEN_LOG_MAX_PRODUCER_THREADS`, `NEXIGEN_LOG_MESSAGE_CAPACITY`, and `NEXIGEN_LOG_OVERFLOW_POLICY`. Unset variables SHALL leave the lower-priority value untouched.

#### Scenario: Level override parses enum names

- **WHEN** `NEXIGEN_LOG_LEVEL=debug` and no higher-priority source applies
- **THEN** the merged `initial_log_level` is `LogLevel::Debug`

#### Scenario: Affinity override accepts a core list

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY=0,2-3`
- **THEN** the merged `flush_cpu_affinity` contains core ids 0, 2, and 3

#### Scenario: Unset variables do not erase file values

- **WHEN** a file sets `max_file_size_bytes` and `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` is unset
- **THEN** the merged `max_file_size_bytes` equals the file value

#### Scenario: Message capacity override parses a positive integer
- **WHEN** `NEXIGEN_LOG_MESSAGE_CAPACITY=256` and no higher-priority source applies
- **THEN** the merged `message_capacity` equals `256` and `message_capacity_set` is `true`

### Requirement: Invalid input degrades to best effort

The loader SHALL be best effort: a missing file, malformed JSON, a field of the wrong type, or an unparsable value SHALL be recorded as a diagnostic and SHALL leave the last valid or default value for that field. The loader MUST still populate merged settings and MUST NOT abort, throw, or require the caller to stop logger initialization.

#### Scenario: Malformed JSON is reported but does not stop the load

- **WHEN** the local file contains invalid JSON while the global file is valid
- **THEN** the call returns a failure `Status`, the diagnostics name the local source and parse problem, and the merged settings still contain the global values

#### Scenario: Invalid enum value keeps the previous value

- **WHEN** a file sets `initial_log_level` to `"chatty"` after a valid source set `debug`
- **THEN** a diagnostic is recorded and `initial_log_level` remains `debug`

#### Scenario: Missing files produce no diagnostics

- **WHEN** every supplied path is absent
- **THEN** the returned `Status` is OK and the diagnostic list is empty

### Requirement: Settings diagnostics are serializable

`logging::Settings` SHALL provide member and free `to_string()`, a `std::formatter` specialization, and `to_json`, but SHALL NOT provide `from_json`, because it is reconstructed by the loader rather than deserialized. The shared `SettingsDiagnostic` and `SettingsPaths` serialization contract SHALL be provided by `core/settings-vocabulary`.

#### Scenario: Diagnostic renders its source and field

- **WHEN** `to_string()` is called on a diagnostic recorded for the local file's `initial_log_level`
- **THEN** the text names the local source, the field, and the error description

#### Scenario: Diagnostic JSON round-trips

- **WHEN** a `core::SettingsDiagnostic` passes through `to_json` then `from_json`
- **THEN** the recovered source, field, and message equal the originals under `JSON_NOEXCEPTION=1`

#### Scenario: Settings format through std::format

- **WHEN** `std::format("{}", settings)` is evaluated for a loaded `logging::Settings`
- **THEN** the result equals `settings.to_string()`

### Requirement: Merged settings apply to logger configuration

The system SHALL provide apply helpers that populate a `FileLoggerConfig` and a
`ConsoleLogger` configuration from merged settings. The file mapping SHALL
transfer the log level, log root directory, maximum file size, worker thread
spec, worker poll interval, and `spam_protection`; the console mapping SHALL
transfer the initial level, an explicitly supplied canonical worker thread spec,
the worker poll interval, and `spam_protection`. The file throttle
(`FileLoggerConfig::throttle`) SHALL NOT be synthesized from
`spam_protection`: it remains an independent policy for callers that configure
the file logger directly, so settings users get one anti-spam policy instead of
two overlapping rate limiters. The application name SHALL be supplied separately
through the app layer, not through logging settings. Returned string views SHALL
remain valid while the source `logging::Settings` is alive.

#### Scenario: File config receives every mapped field

- **WHEN** merged settings set level `warning`, root `/var/log/hil`, max file
  size `4096`, a worker thread on CPUs `{1, 64}` with RR priority 40, worker
  poll interval `5000`, and an anti-spam policy with a `5000` message quota
- **THEN** the applied `FileLoggerConfig` carries those values, including the
  complete worker spec, `worker_poll_interval_us == 5000`, and
  `spam_protection.max_messages_per_sec_per_shard == 5000`

#### Scenario: Console config receives the poll interval

- **WHEN** merged settings set a canonical worker thread spec, worker poll
  interval, and anti-spam policy
- **THEN** the applied `ConsoleLogger` config carries those values, including
  the anti-spam policy

#### Scenario: Settings do not synthesize the file throttle

- **WHEN** merged settings enable repeat suppression and a message quota but do
  not configure a file throttle
- **THEN** the applied `FileLoggerConfig` carries the anti-spam policy and
  leaves `throttle.enabled` false

#### Scenario: Empty affinity means OS placement

- **WHEN** the merged file-worker CPU set is empty
- **THEN** the applied `FileLoggerConfig` requests no affinity operation

#### Scenario: Absent anti-spam settings keep the default policy

- **WHEN** neither settings source provides `spam_protection`
- **THEN** the merged policy equals a default `SpamProtectionConfig`
  (repeat suppression off, `Fatal` bypass)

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

The system SHALL record whether `message_capacity` was explicitly provided by any source, using a `message_capacity_set` flag, so that only explicitly provided values participate in the compile-time capacity check.

#### Scenario: Explicit message capacity is flagged
- **WHEN** a source sets `message_capacity`
- **THEN** `message_capacity_set` is `true` in the merged `Logging_settings`

#### Scenario: Default message capacity is not flagged
- **WHEN** no source sets `message_capacity`
- **THEN** `message_capacity_set` is `false` and the default value does not participate in the capacity check

### Requirement: Settings loading is cold path only

Loading, validation, diagnostics, and config application SHALL execute before logger initialization and SHALL NOT be invoked from a logging producer path. The loader may allocate (`std::string`, `nlohmann::json`, diagnostic storage); steady-state logging SHALL retain its zero-allocation and wait-free guarantees.

#### Scenario: Producer path is untouched

- **WHEN** a logger is initialized from loaded settings and producers then log in a measured window
- **THEN** the existing zero steady-state allocation and wait-free latency tests still pass without new allocations attributed to settings

### Requirement: Runnable simple settings example

The project SHALL provide an `ex_logging_settings_simple` executable that demonstrates the shortest loader-to-logger flow: create its own minimal global and local JSON files, load them through explicit `core::SettingsPaths`, initialize a logger from the merged settings, emit a record, flush, and exit 0.

#### Scenario: Example creates its own inputs

- **WHEN** `ex_logging_settings_simple` runs with no arguments and no pre-existing configuration files
- **THEN** it creates a temporary directory with one global JSON and one local JSON file and loads them through explicit paths, without requiring environment variables

#### Scenario: Logger initializes from the merged files

- **WHEN** the example has loaded non-empty global and local settings
- **THEN** `FileLogger` initialization succeeds, at least one record is logged and flushed, and the process exits 0

#### Scenario: Failures are visible

- **WHEN** loading, logger initialization, or flush fails
- **THEN** the example prints the failure (and any loader diagnostics) and exits with a non-zero status

### Requirement: Canonical and legacy worker settings merge deterministically

The logging loader SHALL read canonical `worker_thread` fields and normalize legacy affinity inputs into the file-worker CPU set. Canonical fields SHALL override legacy fields within one source; defaults → global → local → environment precedence SHALL remain. Canonical thread fields SHALL be file-only, legacy environment affinity SHALL remain supported, and an explicitly empty canonical CPU array SHALL clear a lower-priority pin.

#### Scenario: Legacy environment affinity remains compatible

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY=2,64-65` is applied without a higher-priority canonical source
- **THEN** the merged file-worker CPU set contains CPUs 2, 64, and 65 and no uint64 mask is formed

#### Scenario: Canonical fields override legacy fields in one source

- **WHEN** one file supplies both legacy affinity and `worker_thread.cpus`
- **THEN** the canonical CPU set wins while omitted name/policy/mode fields inherit normally

#### Scenario: Explicit empty canonical CPUs clear affinity

- **WHEN** a global source supplies affinity and the local file sets `worker_thread.cpus` to `[]`
- **THEN** the merged file worker has an empty CPU set and preserves inherited placement

#### Scenario: Console does not inherit legacy file affinity

- **WHEN** only legacy `flush_cpu_affinity` is supplied
- **THEN** console configuration remains unpinned unless its own canonical worker spec is supplied
