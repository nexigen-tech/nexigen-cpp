# Spec Delta

## MODIFIED Requirements

### Requirement: LoggerOptions is the validated settings request

`LoggerOptions` SHALL be the settings-facing request consumed by `apply_to` and
`check_capacity`, not the source of engine capacities: shard capacity, producer
slots and message capacity are compile-time parameters, and an explicitly
requested value above them SHALL fail initialization with `InvalidArgument`.
`worker_poll_interval_us` (default `1000`) SHALL remain the idle-sleep ceiling,
clamped by `core/worker-tuning`. The structure SHALL NOT carry options the engine
does not read, and SHALL NOT carry a background thread placement: background
affinity comes from the application-level `background_cpus`.

The default capacity request SHALL match the default logger instantiations:
`spsc_ring_buffer_capacity` `128`, `max_producer_threads` `32`,
`message_capacity` `128`. These values are requests only; absent settings still
do not participate in the capacity check.

#### Scenario: Default-constructed options carry documented defaults

- **WHEN** a `LoggerOptions` is default-constructed
- **THEN** `log_root_directory` is `"./logs"`, `initial_log_level` is
  `LogLevel::Info`, `max_file_size_bytes` is `104857600` (0 = no limit),
  `max_producer_threads` is `32`, `spsc_ring_buffer_capacity` is `128`,
  `message_capacity` is `128`, `worker_poll_interval_us` is `1000`,
  and `spam_protection` holds default `SpamProtectionConfig`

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
- **THEN** the result is non-empty and contains each field name and its value
