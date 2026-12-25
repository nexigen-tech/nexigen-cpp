# Spec Delta

## MODIFIED Requirements

### Requirement: File writer placement comes from the application pool

`FileLoggerConfig` SHALL carry a `nexigen::runtime::CpuSet background_cpus` and an optional `nexigen::runtime::ThreadSpec worker_thread`; the writer SHALL apply the effective spec before opening the sink and before its drain loop. An omitted or empty/default `worker_thread` SHALL preserve legacy affinity-only behavior: non-empty `background_cpus` is applied as affinity, the writer keeps `SCHED_OTHER`, and it requests no name, policy, or priority. When `worker_thread` requests a name/scheduler/priority/mode but omits CPUs and `background_cpus` is non-empty, `background_cpus` SHALL supply affinity; explicit `worker_thread` CPUs SHALL override the pool. An invalid spec SHALL fail initialization with `InvalidArgument` before the worker starts; a `Required` application failure SHALL fail initialization without entering the drain loop, while `BestEffort` failure SHALL remain visible in the startup report and the writer SHALL continue with inherited or legacy-applied attributes as applicable. An empty spec with an empty pool SHALL preserve inherited affinity and request no placement syscall.

#### Scenario: Pinned writer reports the configured mask

- **WHEN** a logger is configured with a valid background CPU set and no explicit worker spec
- **THEN** the writer applies it before its first file write and its startup report records the result

#### Scenario: CPU above 63 is supported

- **WHEN** the background pool or explicit worker CPU set contains a permitted CPU above 63
- **THEN** that CPU is applied without conversion to a uint64 mask

#### Scenario: Best-effort failure remains non-fatal and visible

- **WHEN** a requested affinity or worker attribute operation is rejected in `BestEffort` mode
- **THEN** `writer_start_code()`/the thread report exposes the failure and the writer continues draining with inherited placement

#### Scenario: No scheduler request is made

- **WHEN** a non-empty background pool is applied with an empty `worker_thread`
- **THEN** the writer keeps the time-sharing scheduler and its inherited priority

#### Scenario: Unpinned configuration is valid

- **WHEN** no background CPU set and no worker thread spec are configured
- **THEN** the logger starts with inherited affinity and no pinning call is required to succeed

#### Scenario: Worker spec applies requested attributes

- **WHEN** `FileLoggerConfig` carries a valid `worker_thread` with name, CPUs, policy/priority and mode
- **THEN** the writer applies them before opening the sink and before its drain loop, with record, rotation, and JSON format semantics unchanged

#### Scenario: Worker spec CPU fallback and override

- **WHEN** `worker_thread` requests scheduling/name/mode while omitting CPUs and `background_cpus` is non-empty
- **THEN** the writer receives `background_cpus` as affinity; when `worker_thread` also names CPUs they override the pool; when both are empty legacy inherited placement remains

#### Scenario: Invalid or required worker spec fails startup

- **WHEN** `worker_thread` is malformed or a `Required` attribute application fails during initialization
- **THEN** initialization returns an error before the writer enters its drain loop and no records are accepted

## ADDED Requirements

### Requirement: Bounded file retention configuration

`FileLoggerConfig` SHALL carry `std::uint32_t max_files` (default `0`) and `std::uint64_t max_total_bytes` (default `0`), where `0` disables each limit and the limits include the active file. Both fields SHALL participate in `to_string()`, free `to_string`, `std::formatter`, and non-throwing JSON; malformed values reject the whole document unchanged.

#### Scenario: Defaults disable retention

- **WHEN** a `FileLoggerConfig` is default-constructed
- **THEN** `max_files == 0` and `max_total_bytes == 0`, retention is disabled, and both values appear in `to_string()`/formatter output

#### Scenario: Retention config round-trips

- **WHEN** a `FileLoggerConfig` with non-zero `max_files` and `max_total_bytes` plus a worker spec passes through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** both limits and every worker field are recovered without throwing and `std::format("{}", config) == config.to_string()`

#### Scenario: Malformed retention values reject the config

- **WHEN** `max_files` or `max_total_bytes` has a wrong type, negative value, or out-of-range value
- **THEN** `from_json` leaves the whole target config unchanged and applies no sibling field

### Requirement: Bounded file retention deletes oldest log files

`FileSink` SHALL enforce retention on its writer thread at `start()` and after a rotated file or period closes. It SHALL delete the oldest closed regular files matching the configured file-name/segment pattern (recognized period directories for scheduled rotation) until `max_files` and `max_total_bytes` hold or only the active file remains; the active file SHALL never be deleted, and foreign files, directories, and symlinks SHALL be ignored.

#### Scenario: Startup prunes stale files

- **WHEN** a logger starts with pre-existing matching files exceeding `max_files` or `max_total_bytes`
- **THEN** the oldest closed matching files are removed before steady state and the active file remains available

#### Scenario: Size rotation triggers oldest-first pruning

- **WHEN** repeated size-based segment rotation exceeds `max_files` or `max_total_bytes`
- **THEN** the oldest closed segment matching the configured file-name pattern is removed on the writer thread and the newly active segment is never deleted

#### Scenario: Scheduled rotation prunes across period directories

- **WHEN** a logger with scheduled rotation moves to a new period directory and retention caps are exceeded
- **THEN** the oldest closed matching files across recognized period directories are removed while unrecognized directories remain untouched

#### Scenario: Active file alone over cap is kept

- **WHEN** the active file by itself exceeds `max_total_bytes` or `max_files` would remove it
- **THEN** the active file is kept and pruning re-runs after the next rotation closes it

#### Scenario: Foreign files and symlinks are untouched

- **WHEN** the log directory contains unrelated files, similar-prefix names, subdirectories, or symlinks
- **THEN** retention removes none of them and only deletes exact logger-owned segment names

### Requirement: Retention pruning is writer-thread safe and reported

Retention pruning SHALL use fixed buffers without explicit heap allocation, SHALL never run on producer threads, and SHALL treat scan/deletion errors as non-fatal while latching `pending_write_error_` so the next `flush()` returns `ErrorCode::SystemError` without losing records. When both limits are `0`, pruning SHALL be a no-op.

#### Scenario: Zero limits preserve legacy behavior

- **WHEN** both `max_files` and `max_total_bytes` are `0`
- **THEN** no retention scan or deletion occurs and rotation/output behavior is unchanged

#### Scenario: Retention errors latch on next flush

- **WHEN** a matching closed file cannot be removed because the scan or unlink fails
- **THEN** the writer keeps running without losing records and the next `flush()` returns `ErrorCode::SystemError`

#### Scenario: Producers observe no retention work

- **WHEN** retention prunes files after a rotation while producers keep logging
- **THEN** producer enqueue calls perform no retention scan/allocation and show no retention-attributable stall
