# logging/logger-options Specification

## Purpose

Defines the unified runtime configuration surface (`LoggerOptions`) and wait-free reconfiguration API (`set_log_level`, `set_spam_protection_config`) for the `nexigen::logging` async hot-path engine, replacing compile-time template parameters with a single configuration structure applied at initialization.

## Requirements

### Requirement: SpamProtectionConfig defines anti-spam quotas

The system SHALL provide `SpamProtectionConfig` as the nested anti-spam
configuration inside `LoggerOptions`, carrying the quotas the hot-path engine
consumes: the repeat-suppression enable flag and window, the per-shard token
bucket, and the bypass level. Repeat suppression SHALL default to `false`
(opt-in) because enabling it adds one FNV hash to every accepted record on the
producer hot path; the default logging budget does not include that cost. The
window SHALL default to `1000` ms, the token bucket to `100000` messages per
second per shard (`0` = no limit), and the bypass level to `LogLevel::Fatal`.
Byte-budget quotas that no engine path reads SHALL NOT be part of the
configuration surface.

#### Scenario: Default-constructed spam protection carries documented defaults

- **WHEN** a `SpamProtectionConfig` is default-constructed
- **THEN** `enable_repeat_suppression` is `false`, `repeat_suppression_window_ms`
  is `1000`, `max_messages_per_sec_per_shard` is `100000` (0 = no limit), and
  `bypass_min_level` is `LogLevel::Fatal`

#### Scenario: Repeat suppression is opt-in

- **WHEN** a logger runs with the default `SpamProtectionConfig` and the same
  message is logged repeatedly from one thread
- **THEN** every message is accepted into the producer shard and no suppression
  hash is computed on the accepted path

#### Scenario: `to_string` renders every spam-protection field

- **WHEN** `to_string()` is called on a `SpamProtectionConfig`
- **THEN** the result is non-empty and contains each field name and its value

#### Scenario: Spam protection JSON round-trips

- **WHEN** a `SpamProtectionConfig` with a non-default enable flag, window,
  quota, and bypass level passes through `to_json` then `from_json` under
  `JSON_NOEXCEPTION=1`
- **THEN** every field is recovered and a malformed document leaves the target
  unchanged without throwing

#### Scenario: Spam protection formatter matches to_string

- **WHEN** a `SpamProtectionConfig` is formatted with `std::format("{}", cfg)`
- **THEN** the text equals `cfg.to_string()`

### Requirement: Runtime reconfiguration is wait-free

The system SHALL provide `set_log_level(LogLevel) noexcept` and `set_spam_protection_config(const SpamProtectionConfig&) noexcept` publishing new thresholds/quotas through relaxed atomics without blocking, allocating, or taking mutexes.

#### Scenario: Runtime reconfiguration never blocks producers

- **WHEN** `set_log_level` or `set_spam_protection_config` is called concurrently with producer logging
- **THEN** the call completes in bounded steps with no mutex, spin, yield, sleep, or CAS loop, and producers observe the new values on subsequent calls without stalling

### Requirement: Message capacity is runtime-configurable

The system SHALL provide a runtime-configurable `message_capacity` field on `LoggerOptions` (default `128`) that the async logger validates against its compile-time `MessageCapacity` bound at initialization.

#### Scenario: Default message capacity
- **WHEN** a `LoggerOptions` is default-constructed
- **THEN** `message_capacity` equals `128`

#### Scenario: Message capacity round-trips JSON
- **WHEN** a `LoggerOptions` with a non-default `message_capacity` passes through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** the recovered `message_capacity` equals the original value

#### Scenario: Message capacity renders in to_string
- **WHEN** `to_string()` is called on a `LoggerOptions`
- **THEN** the result is non-empty and contains the `message_capacity` field name and its value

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
