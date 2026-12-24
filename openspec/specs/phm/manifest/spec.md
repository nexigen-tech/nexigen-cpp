# phm/manifest Specification

## Purpose

Defines the declarative health-logic manifest: a YAML/JSON configuration that the daemon reads at startup to learn the supervised processes, checkpoint graphs, deadline pairs, and recovery rules.

## Requirements

### Requirement: Declarative health manifest

The daemon SHALL load a JSON manifest describing each supervised process, its checkpoint service identifier, Alive window and margins, Logical transition graph, Deadline pairs, failure tolerance, safety-critical flag, and recovery rules. The EM lifecycle channel SHALL be the standard `Nexigen/<run_id>/PHM/ExecutionState` service and SHALL NOT require a new manifest field; suite-mode checkpoint services SHALL lie inside `Nexigen/<run_id>/...` or validation SHALL fail with `InvalidArgument`.

#### Scenario: Manifest configures supervision

- **WHEN** a manifest names a process with its checkpoints, graph, deadlines, and recovery rules
- **THEN** the daemon supervises exactly that process according to those rules

#### Scenario: Process entry carries its supervision parameters

- **WHEN** a manifest entry declares a checkpoint service and Alive/Logical/Deadline parameters
- **THEN** the daemon loads them and supervises the process

#### Scenario: Lifecycle channel needs no new field

- **WHEN** a process entry has no lifecycle-specific field and the daemon runs in a `run-42` suite
- **THEN** the daemon receives its EM lifecycle events on `Nexigen/run-42/PHM/ExecutionState`

#### Scenario: Out-of-scope checkpoint service is rejected

- **WHEN** a `run-42` suite loads a PHM manifest with a checkpoint `service_name` `Nexigen/PHM/camera` or `Nexigen/run-7/PHM/camera`
- **THEN** manifest validation fails with `InvalidArgument` and no supervision starts

#### Scenario: Standalone explicit checkpoint service remains allowed

- **WHEN** `nexigen-phmd` runs without a suite run id and its manifest declares explicit unscoped checkpoint service names
- **THEN** the manifest is accepted for standalone operation

### Requirement: Manifest serialization

The manifest SHALL be parseable from and serializable to JSON without throwing under `JSON_NOEXCEPTION=1`, and a hostile or malformed input SHALL leave the parsed configuration unchanged.

#### Scenario: Manifest round-trips

- **WHEN** a manifest with one process and its rules is serialized and parsed back
- **THEN** the parsed manifest equals the original, and a malformed JSON input leaves the target unchanged

### Requirement: Manifest diagnostics

The manifest SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization listing the supervised processes.

#### Scenario: Manifest renders its processes

- **WHEN** `to_string()` and `std::format("{}", manifest)` are evaluated
- **THEN** the text names the supervised processes and the formatter output equals the member output

### Requirement: PHM manifest carries background thread specs

`PhmManifest` SHALL carry a `bg_thread` spec and a `fault_storage_thread` spec as `nexigen::runtime::ThreadSpec` fields. The fault-storage worker SHALL apply `effective_thread_spec(fault_storage_thread, bg_thread)` on its own thread. Empty specs SHALL preserve inherited attributes. Both fields SHALL participate in the manifest JSON round-trip and diagnostics.

#### Scenario: Empty specs preserve inherited attributes

- **WHEN** the manifest omits both fields
- **THEN** the fault-storage thread applies no attributes and keeps its inherited placement

#### Scenario: Storage spec overrides the background fallback

- **WHEN** `fault_storage_thread` names one CPU and `bg_thread` names another
- **THEN** the fault-storage thread runs on the storage spec's CPU

#### Scenario: Empty storage spec inherits the background fallback

- **WHEN** `fault_storage_thread` is empty and `bg_thread` names a CPU
- **THEN** the fault-storage thread runs on the background CPU

#### Scenario: Thread specs round-trip through JSON

- **WHEN** a manifest with both specs is serialized and parsed back
- **THEN** every thread-spec field equals the original value

### Requirement: Alive count configuration

Each supervised process entry SHALL accept optional `alive_expected_indications`, `alive_min_margin_cycles`, and `alive_max_margin_cycles`. An entry without `alive_expected_indications` or with a zero value SHALL keep the legacy at-least-one behaviour. Negative values SHALL be rejected when the manifest is loaded.

#### Scenario: Count fields are parsed

- **WHEN** a manifest entry declares expected indications and both count margins
- **THEN** the daemon uses those counts for that process and renders them in diagnostics

#### Scenario: Counts default to legacy behaviour

- **WHEN** a manifest entry omits the count fields
- **THEN** the process supervises at-least-one-checkpoint-per-window as before

#### Scenario: Negative count is rejected

- **WHEN** a manifest declares a negative expected count or margin
- **THEN** the daemon refuses the manifest and starts no supervision

### Requirement: Fork/join configuration

A supervised process entry SHALL accept an optional `logical_forks` array whose items declare `fork_id`, `branch_entries`, and `join_id`. Every branch entry and join identifier SHALL also appear in the process `checkpoints`, fork identifiers SHALL be unique within a process, and a fork SHALL declare at least one branch. A violation SHALL be rejected when the manifest is loaded.

#### Scenario: Fork region is parsed

- **WHEN** a process declares a fork with two branch entries and a join
- **THEN** logical supervision tracks both branches for that process

#### Scenario: Unknown checkpoint in a fork is rejected

- **WHEN** a fork names a branch entry or join that is absent from `checkpoints`
- **THEN** the daemon refuses the manifest

#### Scenario: Fork without branches is rejected

- **WHEN** a fork declares an empty `branch_entries` array
- **THEN** the daemon refuses the manifest

### Requirement: Watchdog configuration

The manifest SHALL accept an optional `watchdog` object with `enabled`, `device`, `timeout_ms`, and `feed_period_ms`. The watchdog SHALL default to disabled, an empty `device` SHALL mean `/dev/watchdog`, and `feed_period_ms` SHALL be positive and at most half of `timeout_ms`. Invalid values SHALL be rejected when the manifest is loaded.

#### Scenario: Watchdog section is parsed

- **WHEN** a manifest enables the watchdog with a device, timeout, and feed period
- **THEN** the daemon reports those values in its startup diagnostics

#### Scenario: Disabled by default

- **WHEN** a manifest omits the watchdog section
- **THEN** the daemon opens no device and supervision behaves as before

#### Scenario: Feed period longer than half the timeout is rejected

- **WHEN** `feed_period_ms` exceeds half of `timeout_ms`
- **THEN** the daemon refuses the manifest

### Requirement: Expected process identity

A supervised process entry SHALL accept an optional `expected_uid`. A value of
`0` SHALL be rejected when the manifest is loaded. When the field is present,
the daemon SHALL require a verified claim before it accepts checkpoints from
that process.

#### Scenario: Expected UID round-trips

- **WHEN** an entry declares `expected_uid`
- **THEN** the manifest serializes and parses it unchanged

#### Scenario: UID zero is rejected

- **WHEN** an entry declares `expected_uid = 0`
- **THEN** manifest validation fails with `InvalidArgument`

#### Scenario: An absent field keeps the legacy path

- **WHEN** an entry omits `expected_uid`
- **THEN** the process is supervised without an identity claim

#### Scenario: A name that cannot fit a claim is rejected

- **WHEN** an entry declares `expected_uid` with an empty name or a name of 32
  bytes or more
- **THEN** manifest validation fails, because the published claim would always
  be truncated and the process could never verify

### Requirement: Recovery acknowledgement timeout configuration

The health manifest SHALL accept an optional `recovery_timeout_ms` at the top level, defining how long the daemon waits for a State Manager acknowledgement after escalating a fault. An absent field SHALL default to 1000 ms; a value of `0` SHALL be rejected when the manifest is loaded, because it would make every escalation fail instantly.

#### Scenario: Configured timeout is parsed

- **WHEN** a manifest declares `recovery_timeout_ms`
- **THEN** the daemon uses that value for every escalation and renders it in its diagnostics

#### Scenario: Absent field takes the default

- **WHEN** a manifest omits `recovery_timeout_ms`
- **THEN** the daemon waits 1000 ms for each acknowledgement

#### Scenario: Zero timeout is rejected

- **WHEN** a manifest declares `recovery_timeout_ms` as `0`
- **THEN** manifest validation fails with `InvalidArgument` and no supervision starts

#### Scenario: Timeout round-trips through JSON

- **WHEN** a manifest with `recovery_timeout_ms` is serialized and parsed back
- **THEN** the parsed value equals the original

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

### Requirement: Optional per-process health service

A supervised process entry SHALL accept an optional `health_service` string. When empty, the effective health service SHALL be `<service_name>/health`, matching the application supervision health convention (for example `Nexigen/<run_id>/PHM/<app_id>/health`). A non-empty value SHALL override the derived name and fail validation with `InvalidArgument` when it is not a valid service name. The field SHALL round-trip through JSON and appear in `SupervisedProcess`/`PhmManifest` diagnostics.

#### Scenario: Default health service follows the checkpoint service

- **WHEN** a manifest entry names checkpoint service `Nexigen/run-7/PHM/SIM_RECV` and omits `health_service`
- **THEN** the resolved health service is `Nexigen/run-7/PHM/SIM_RECV/health` and diagnostics name that effective health service

#### Scenario: Explicit health service overrides the default

- **WHEN** an entry sets `health_service` to `Nexigen/run-7/PHM/SIM_RECV/custom-health`
- **THEN** the resolved health service is the configured value and no default suffix is appended

#### Scenario: Health service round-trips and renders

- **WHEN** a manifest with a configured and an omitted `health_service` passes through `to_json`/`from_json`, `to_string()`, and `std::format("{}", ...)` for both `SupervisedProcess` and `PhmManifest`
- **THEN** the configured value is preserved, the omitted value stays empty, and the diagnostics name the effective health service and match formatter output

#### Scenario: Invalid health service is rejected

- **WHEN** an entry declares a non-empty `health_service` that is not a valid service name
- **THEN** manifest validation fails with `InvalidArgument` and the daemon starts no supervision

#### Scenario: Hostile health-service JSON is ignored

- **WHEN** `from_json` receives a non-string `health_service` or a non-object process entry
- **THEN** the destination process keeps its previous `health_service` and no exception escapes

### Requirement: Claim gating stays explicit opt-in

The PHM daemon SHALL gate checkpoints on a verified identity claim only for manifest entries that explicitly declare `expected_uid`. Entries without `expected_uid` SHALL accept checkpoints without a claim, including when `health_service` is configured or overridden. Adding `health_service` SHALL NOT introduce default claim checking, claim publishing, or a new claim channel; application claim wiring SHALL remain opt-in through explicit claim settings (empty by default publishes no claim).

#### Scenario: Entry with expected_uid still requires a verified claim

- **WHEN** an entry declares `expected_uid` and its process emits checkpoints before a verified claim
- **THEN** the daemon rejects those checkpoints and reports `claim_verified=false` until a matching claim is verified

#### Scenario: Entry without expected_uid requires no claim

- **WHEN** an entry omits `expected_uid` and configures `health_service`
- **THEN** the process's checkpoints are accepted without any claim being published or required

#### Scenario: Default application settings do not add claim wiring

- **WHEN** an application loads default supervision settings without an explicit claim channel/event block
- **THEN** the application publishes no identity claim and claim wiring remains disabled

### Requirement: PHM manifest carries telemetry spool settings

`PhmManifest` SHALL carry `telemetry_spool_path` (empty string defaults to `<instance_dir>/telemetry-spool` at runtime) and `telemetry_spool_max_bytes` (default `16777216`, i.e. 16 MiB). Both fields SHALL participate in JSON round-trip and diagnostics; zero or negative budgets SHALL fail validation with `InvalidArgument`; hostile JSON SHALL leave existing values unchanged.

#### Scenario: Spool settings round-trip and render

- **WHEN** a `PhmManifest` with a spool path and non-default budget passes through JSON, `to_string()`, and `std::format`
- **THEN** both values are preserved and the diagnostic text names the path and budget

#### Scenario: Telemetry spool defaults apply when omitted

- **WHEN** a manifest omits both spool fields
- **THEN** the parsed manifest has an empty path and a 16 MiB budget, and existing manifest validation remains unchanged

#### Scenario: Invalid spool budget is rejected

- **WHEN** a manifest sets `telemetry_spool_max_bytes` to zero or a negative value
- **THEN** manifest validation fails with `InvalidArgument`

#### Scenario: Hostile spool JSON is ignored

- **WHEN** `from_json` receives wrong-typed spool fields or a non-object manifest
- **THEN** the destination keeps its previous values and no exception escapes
