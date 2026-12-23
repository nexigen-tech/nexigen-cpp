# Spec Delta

## ADDED Requirements

### Requirement: Recorder daemon carries runtime placement settings

`RecorderDaemonConfig` SHALL carry `main_thread` and `bg_thread` (`nexigen::runtime::ThreadSpec`) plus `lock_memory` (`bool`), all defaulting to empty specs and `false` to preserve current placement and memory-lock behavior. All fields SHALL participate in JSON round-trip, `to_string()`, and `std::format`; `load_recorder_daemon_config` and validation SHALL reject invalid specs such as priority 200 with `InvalidArgument`, and hostile JSON SHALL leave existing values unchanged.

#### Scenario: Defaults apply when omitted

- **WHEN** a `RecorderDaemonConfig` omits `main_thread`, `bg_thread`, and `lock_memory`
- **THEN** both specs request no attributes and `lock_memory` is `false`

#### Scenario: Placement and lock fields round-trip and render

- **WHEN** a config sets `main_thread` to CPU 5 FIFO priority 70 required, `bg_thread` to CPUs 6 and 7 RR priority 20, and `lock_memory: true`
- **THEN** JSON parsing recovers every field, `to_string()` names both thread specs and `lock_memory`, and `std::format("{}", config)` equals `to_string()`

#### Scenario: Invalid placement config is rejected

- **WHEN** `--config` names a file whose `main_thread` or `bg_thread` has priority 200 or an invalid policy/priority pair
- **THEN** loading returns `InvalidArgument`, the daemon exits 1, and no session directory is created

#### Scenario: Hostile placement JSON leaves values unchanged

- **WHEN** `from_json` receives a non-object or wrong-typed `main_thread`, `bg_thread`, or `lock_memory` under `JSON_NOEXCEPTION=1`
- **THEN** the destination keeps its previous values and no exception escapes
