# Spec Delta

## ADDED Requirements

### Requirement: LoggerOptions is the validated settings request

`LoggerOptions` SHALL be the settings-facing request consumed by `apply_to` and
`check_capacity`, not the source of engine capacities: shard capacity, producer
slots and message capacity are compile-time parameters, and an explicitly
requested value above them SHALL fail initialization with `InvalidArgument`.
`worker_poll_interval_us` (default `1000`) SHALL remain the idle-sleep ceiling,
clamped by `core/worker-tuning`. The structure SHALL NOT carry options the engine
does not read.

#### Scenario: Default-constructed options carry documented defaults

- **WHEN** a `LoggerOptions` is default-constructed
- **THEN** `log_root_directory` is `"./logs"`, `initial_log_level` is
  `LogLevel::Info`, `max_file_size_bytes` is `104857600` (0 = no limit),
  `max_producer_threads` is `64`, `spsc_ring_buffer_capacity` is `65536`,
  `message_capacity` is `128`, `worker_poll_interval_us` is `1000`,
  `worker_thread` is the default inherited/best-effort spec, and
  `spam_protection` holds default `SpamProtectionConfig`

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

- **WHEN** options carry a worker name, CPUs above 63, FIFO priority, and
  `Required`
- **THEN** `to_string()` contains every field, `std::format("{}", options)`
  equals it, and non-throwing JSON preserves the complete worker spec

#### Scenario: `to_string` renders every option field

- **WHEN** `to_string()` is called on a `LoggerOptions`
- **THEN** the result is non-empty and contains each field name and its value

## REMOVED Requirements

### Requirement: LoggerOptions defines the engine configuration

**Reason**: The requirement claimed the structure replaces compile-time
capacities and that `spsc_ring_buffer_capacity` is applied with `std::bit_ceil`,
while the engine's capacities are template parameters and `check_capacity` only
validates requested values. `overflow_policy` and `sync_flush_on_critical` are
part of the same false contract and are removed with it.

**Migration**: Superseded by "LoggerOptions is the validated settings request" in
this delta, which states the actual contract. Configurations that set capacities
above the instantiation keep failing with `InvalidArgument`; no behavior changes.

### Requirement: OverflowPolicy enum controls full-ring behavior

**Reason**: The engine has exactly one overflow behavior — `DropNewest`, counted
per cause in `ShardPoolState`. No path ever implemented `OverwriteOldest`, so the
enum and the `LoggerOptions::overflow_policy` field advertised a mode that
silently behaved as the default.

**Migration**: Remove `overflow_policy` from configuration files and code; the
behavior already observed (`DropNewest`) is retained and documented as the only
mode. `LoggerOptions::sync_flush_on_critical` is removed in the same edit: no
logger reads it and there is no critical-flush hook.
