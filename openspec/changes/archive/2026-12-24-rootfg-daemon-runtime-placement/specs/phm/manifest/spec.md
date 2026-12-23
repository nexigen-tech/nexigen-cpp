# Spec Delta

## ADDED Requirements

### Requirement: PHM manifest carries main-thread and memory-lock settings

`PhmManifest` SHALL carry `main_thread` and `lock_memory` alongside existing `bg_thread` and `fault_storage_thread`. `main_thread` SHALL default to `name=phm-monitor`, `policy=fifo`, `priority=80`, `mode=best_effort`; `lock_memory` SHALL default to `false`. Both fields SHALL participate in JSON round-trip, `to_string()`, and `std::format`; invalid thread specs such as priority 200 SHALL fail validation, and hostile JSON SHALL leave existing values unchanged.

#### Scenario: Defaults apply when omitted

- **WHEN** a `PhmManifest` omits `main_thread` and `lock_memory`
- **THEN** `main_thread` is named `phm-monitor` with FIFO policy, priority 80, best-effort mode, and `lock_memory` is `false`

#### Scenario: Main-thread and lock fields round-trip and render

- **WHEN** a manifest sets `main_thread` to CPUs above 63, FIFO priority 90, required mode, and `lock_memory: true`
- **THEN** JSON parsing recovers every field, `to_string()` names the fields, and `std::format("{}", manifest)` equals `to_string()`

#### Scenario: Invalid manifest thread spec is rejected

- **WHEN** a manifest declares `main_thread`, `bg_thread`, or `fault_storage_thread` with priority 200 or an invalid policy/priority pair
- **THEN** manifest validation fails with `InvalidArgument` and daemon startup exits 1

#### Scenario: Hostile manifest JSON is ignored

- **WHEN** `from_json` receives a non-object or wrong-typed `main_thread`, `bg_thread`, `fault_storage_thread`, or `lock_memory` under `JSON_NOEXCEPTION=1`
- **THEN** the destination keeps its previous values and no exception escapes
