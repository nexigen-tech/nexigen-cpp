# Spec Delta

## ADDED Requirements

### Requirement: File sink options live in a dedicated file-sink configuration

The logging module SHALL expose a dedicated file-sink configuration value
carrying `log_root_directory` (default `"./logs"`, non-empty, at most 511 bytes,
no NUL) and `max_file_size_bytes` (default `104857600`, `0` = unlimited). The
value SHALL provide member and free `to_string()`, `std::formatter`, and
non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`; malformed
input SHALL leave the destination unchanged.

#### Scenario: Default file-sink configuration carries documented defaults

- **WHEN** a file-sink configuration is default-constructed
- **THEN** `log_root_directory` is `"./logs"` and `max_file_size_bytes` is `104857600`

#### Scenario: File-sink configuration round-trips JSON

- **WHEN** a file-sink configuration with a non-default directory and file size passes through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** both fields are recovered and a malformed document leaves the target unchanged without throwing

#### Scenario: File-sink configuration renders and formats

- **WHEN** `to_string()`, the free `to_string`, and `std::format("{}", config)` are evaluated on a file-sink configuration
- **THEN** the text names both fields and their values and the formatter output equals the member output

## MODIFIED Requirements

### Requirement: LoggerOptions is the validated settings request

`LoggerOptions` SHALL be the request consumed by `apply_to` and `check_capacity`: shard
capacity, producer slots and message capacity are compile-time parameters; larger
requests SHALL fail initialization with `InvalidArgument`. `worker_poll_interval_us`
(default `1000`) is the idle-sleep ceiling clamped by `core/worker-tuning`. Unused
options/placement SHALL NOT be carried; affinity comes from `background_cpus`. Defaults
`128`/`32`/`128` match instantiations; absent settings skip checks. File-sink-only
options (`log_root_directory`, `max_file_size_bytes`) SHALL NOT be members of
`LoggerOptions`; they belong to the dedicated file-sink configuration.

#### Scenario: Default-constructed options carry documented defaults

- **WHEN** a `LoggerOptions` is default-constructed
- **THEN** `initial_log_level` is `LogLevel::Info`, `max_producer_threads` is `32`,
  `spsc_ring_buffer_capacity` is `128`, `message_capacity` is `128`,
  `worker_poll_interval_us` is `1000`, `spam_protection` holds default
  `SpamProtectionConfig`, and no `log_root_directory` or `max_file_size_bytes`
  member exists

#### Scenario: Default capacities fit the default logger

- **WHEN** settings explicitly carry the default request values `128`, `32`
  and `128` for ring, producer threads and message capacity
- **THEN** `check_capacity` passes for a default `ConsoleLogger`,
  `FileLogger` and `Iceoryx2Logger`

#### Scenario: Explicit capacity above the instantiation is rejected

- **WHEN** merged settings explicitly request a capacity above the logger's
  compile-time `ShardCapacity`, `MaxThreads` or `MessageCapacity`
- **THEN** initialization returns `InvalidArgument` with a diagnostic naming the
  field and both values, and the logger does not start

#### Scenario: Poll interval is applied by the loggers

- **WHEN** merged settings set `worker_poll_interval_us` and a logger is
  initialized from them
- **THEN** the logger's background writer uses that value as its idle-sleep
  ceiling (clamped to `[50, 100000]`)

#### Scenario: Worker thread JSON and diagnostics round-trip

- **WHEN** a `LoggerOptions` is rendered with `to_string()` and serialized with
  `to_json`
- **THEN** no worker thread field appears, because background placement is not
  part of `LoggerOptions`

#### Scenario: `to_string` renders every option field

- **WHEN** `to_string()` is called on a `LoggerOptions`
- **THEN** the result is non-empty and contains each provider/core field name and its value, and does not name file-sink-only fields
