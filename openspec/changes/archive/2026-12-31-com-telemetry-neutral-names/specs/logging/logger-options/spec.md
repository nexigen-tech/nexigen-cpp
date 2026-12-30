# Spec Delta

## MODIFIED Requirements

### Requirement: LoggerOptions is the validated settings request

`LoggerOptions` SHALL be consumed by validated logger settings factories and `check_capacity`: shard capacity, producer slots and message capacity are compile-time parameters; larger requests fail with `InvalidArgument`. `worker_poll_interval_us` (default `1000`) is the idle-sleep ceiling. Logger configs compose `LoggerPolicyConfig` (level, poll, spam) and `FileLogPolicy` (rotation, size, retention); placement uses `worker_thread`/`main_thread`. File-sink options are not members.

#### Scenario: Default-constructed options carry documented defaults

- **WHEN** a `LoggerOptions` is default-built
- **THEN** `initial_log_level` is `LogLevel::Info`, `max_producer_threads` is `32`,
  `spsc_ring_buffer_capacity` is `128`, `message_capacity` is `128`,
  `worker_poll_interval_us` is `1000`, `spam_protection` holds default
  `SpamProtectionConfig`, and no `log_root_directory` or `max_file_size_bytes`
  member exists

#### Scenario: Default capacities fit the default logger

- **WHEN** settings explicitly carry the default request values `128`, `32`
  and `128` for ring, producer threads and message capacity
- **THEN** `check_capacity` passes for a default `ConsoleLogger`,
  `FileLogger` and `ComLogger`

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
