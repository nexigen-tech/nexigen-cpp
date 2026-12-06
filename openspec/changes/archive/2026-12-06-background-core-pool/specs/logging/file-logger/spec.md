# Spec Delta

## MODIFIED Requirements

### Requirement: File logger vocabulary diagnostic strings

`Throttle_config`, `Rotation_config`, `FileLogger_config`, and `Dropped_stats`
SHALL each provide a cold-path `std::string to_string() const` (plus matching
free `to_string(const T&)`) rendering every field (enabled flag, budgets and
windows, schedule and custom period,
app/base_dir/file_name/level/max_file_size_bytes/background_cpus/worker_poll_interval_us,
per-cause drop totals) for configuration dumps and test evidence.
`FileLoggerConfig` SHALL also provide non-throwing JSON round-trip and formatter
coverage for its background CPU set.

#### Scenario: Config dump is complete

- **WHEN** `to_string()` is called on a populated `FileLogger_config`
- **THEN** the returned string contains the app name, base directory, file name, level name, maximum file size, throttle window, rotation schedule name, background CPU set, and worker poll interval

#### Scenario: Config thread spec round-trips

- **WHEN** a config with a background CPU set is serialized and parsed under `JSON_NOEXCEPTION=1`
- **THEN** the CPU set is recovered and `std::format("{}", config)` equals `to_string()`

#### Scenario: Drop snapshot renders

- **WHEN** `to_string()` is called on a `Dropped_stats` with nonzero counters
- **THEN** the string names each cause and count

## REMOVED Requirements

### Requirement: Background writer CPU core affinity

**Reason**: Background writer placement now comes from the application-level
`background_cpus` pool; the per-subsystem `worker_thread` spec, including its
name and scheduler fields, no longer exists.

**Migration**: Configure `background_cpus` through the suite manifest or
`application.json`; the writer keeps `SCHED_OTHER` and applies affinity only.

### Requirement: Legacy affinity does not implicitly pin the file writer

**Reason**: The requirement described discrimination between canonical
`worker_thread` and legacy affinity inputs. Both surfaces are removed, so there
is no logging-side placement left to normalize or ignore.

**Migration**: Remove `core_mask`, `flush_cpu_affinity`, `worker_thread`, and
`NEXIGEN_LOG_CPU_AFFINITY` from file-logger configuration; use
`background_cpus`.

## ADDED Requirements

### Requirement: File writer placement comes from the application pool

`FileLoggerConfig` SHALL carry a `core::CpuSet background_cpus`; the writer
SHALL apply it to itself before opening the sink and before its drain loop.
Placement SHALL be affinity-only: the writer keeps `SCHED_OTHER` and requests no
name, policy, or priority. An empty set SHALL preserve inherited affinity. A
rejected affinity call SHALL remain visible in the startup report without
stopping the writer.

#### Scenario: Pinned writer reports the configured mask

- **WHEN** a logger is configured with a valid background CPU set
- **THEN** the writer applies it before its first file write and its startup report records the result

#### Scenario: CPU above 63 is supported

- **WHEN** the background pool contains a permitted CPU above 63
- **THEN** that CPU is applied without conversion to a uint64 mask

#### Scenario: Best-effort failure remains non-fatal and visible

- **WHEN** a requested affinity operation is rejected
- **THEN** `writer_start_code()`/the thread report exposes the failure and the writer continues draining with inherited placement

#### Scenario: No scheduler request is made

- **WHEN** a non-empty background pool is applied
- **THEN** the writer keeps the time-sharing scheduler and its inherited priority

#### Scenario: Unpinned configuration is valid

- **WHEN** no background CPU set is configured
- **THEN** the logger starts with inherited affinity and no pinning call is required to succeed

### Requirement: Logging files carry no background placement

The removed `worker_thread` settings object and the legacy file-logger affinity
inputs (`core_mask`, `flush_cpu_affinity`, `NEXIGEN_LOG_CPU_AFFINITY`) SHALL NOT
pin the file writer.

#### Scenario: Legacy affinity is ignored by the file writer

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY=0,2` is set
- **THEN** the library `FileLogger` writer starts with inherited placement and issues no pinning request

#### Scenario: Worker thread settings object is ignored

- **WHEN** a settings file still supplies a `worker_thread` object with CPUs
- **THEN** the file writer keeps inherited placement and the object pins nothing

#### Scenario: Background pool pins the file writer

- **WHEN** the application supplies `background_cpus` with an explicit CPU list
- **THEN** the library `FileLogger` writer applies that CPU set
