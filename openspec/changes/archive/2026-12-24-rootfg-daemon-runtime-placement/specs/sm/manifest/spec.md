# Spec Delta

## ADDED Requirements

### Requirement: SM manifest carries main-thread and memory-lock settings

`SmManifest` SHALL carry `main_thread` and `lock_memory` alongside existing `bg_thread` and `audit_thread`. `main_thread` SHALL default to `name=sm-arbitration`, `policy=fifo`, `priority=85`, `mode=best_effort`; `lock_memory` SHALL default to `true`. Both fields SHALL participate in JSON round-trip, `to_string()`, and `std::format`; invalid thread specs such as priority 200 SHALL fail validation, and hostile JSON SHALL leave existing values unchanged.

#### Scenario: Defaults apply when omitted

- **WHEN** an `SmManifest` omits `main_thread` and `lock_memory`
- **THEN** `main_thread` is named `sm-arbitration` with FIFO policy, priority 85, best-effort mode, and `lock_memory` is `true`

#### Scenario: Main-thread and lock fields round-trip and render

- **WHEN** a manifest sets `main_thread` to CPU set containing CPUs above 63, RR priority 40, required mode, and `lock_memory: false`
- **THEN** JSON parsing recovers every field, `to_string()` names `main_thread` and `lock_memory`, and `std::format("{}", manifest)` equals `to_string()`

#### Scenario: Invalid manifest thread spec is rejected

- **WHEN** a manifest declares `main_thread`, `bg_thread`, or `audit_thread` with priority 200 or an invalid policy/priority pair
- **THEN** manifest validation fails with `InvalidArgument` and daemon startup exits 1

#### Scenario: Hostile manifest JSON is ignored

- **WHEN** `from_json` receives a non-object or wrong-typed `main_thread`, `bg_thread`, `audit_thread`, or `lock_memory` under `JSON_NOEXCEPTION=1`
- **THEN** the destination keeps its previous values and no exception escapes
