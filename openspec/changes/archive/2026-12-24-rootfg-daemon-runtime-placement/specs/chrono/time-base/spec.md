# Spec Delta

## MODIFIED Requirements

### Requirement: Real-time daemon execution

`nexigen-chronod` SHALL apply the configured `main_thread`, request its configured scheduling policy (default `SCHED_FIFO`), attempt `mlockall` when `lock_memory` is enabled (default `true`), and use absolute sleep deadlines for its publication cadence. A required attribute failure SHALL be reported through the startup status; best-effort attributes SHALL be reported as flags.

#### Scenario: Publication cadence does not drift

- **WHEN** the daemon publishes at its configured interval
- **THEN** it sleeps to an absolute deadline rather than a relative duration

#### Scenario: RT setup is observable

- **WHEN** the daemon starts
- **THEN** its thread report and service flags expose the applied scheduling, affinity, and memory-locking state

#### Scenario: Required failure stops startup

- **WHEN** a required thread attribute cannot be applied
- **THEN** the daemon fails initialization and publishes no block

#### Scenario: Disabled memory locking skips mlockall

- **WHEN** the config sets `lock_memory: false`
- **THEN** the daemon skips `mlockall` and continues publication

## ADDED Requirements

### Requirement: Daemon background thread and memory-lock settings

`TimeBaseDaemonConfig` SHALL carry `bg_thread` (`ThreadSpec`) and `lock_memory` (`bool`) alongside existing `main_thread`. `bg_thread` SHALL default to empty/inherit; `lock_memory` SHALL default to `true`, preserving the current best-effort `mlockall`. Both fields SHALL participate in JSON round-trip, `to_string()`, and `std::format`; invalid `main_thread` or `bg_thread` specs such as priority 200 SHALL fail validation/load, and hostile JSON SHALL leave existing values unchanged.

#### Scenario: Defaults apply when omitted

- **WHEN** a `TimeBaseDaemonConfig` omits `bg_thread` and `lock_memory`
- **THEN** `bg_thread` requests no attributes and `lock_memory` is `true`

#### Scenario: Background and lock fields round-trip and render

- **WHEN** a config sets `bg_thread` to CPU 70, RR priority 30, required mode, and `lock_memory: false`
- **THEN** JSON round-trip recovers both fields, `to_string()` names `bg_thread` and `lock_memory`, and `std::format("{}", config)` equals `to_string()`

#### Scenario: Invalid thread spec fails config load

- **WHEN** a settings file declares `main_thread` or `bg_thread` with priority 200 or an invalid policy/priority pair
- **THEN** `load_time_base_daemon_config` returns `InvalidArgument` and the daemon exits 1

#### Scenario: Hostile JSON leaves the destination unchanged

- **WHEN** `from_json` receives a non-object or wrong-typed `main_thread`, `bg_thread`, or `lock_memory` under `JSON_NOEXCEPTION=1`
- **THEN** the destination keeps its previous values and no exception escapes
