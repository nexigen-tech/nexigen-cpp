# exec/suite-status-snapshot Specification

## Purpose

Defines the bounded execution-manager suite status snapshot published over a run-scoped `com::Field` and companion event, including per-application lifecycle, state, phase, attempt, restart, and freshness data, phase logging, and best-effort publication semantics.

## Requirements

### Requirement: Suite status snapshot vocabulary and bounds

`nexigen::exec` SHALL expose fixed-size, trivially copyable `SuiteStatusSnapshot` and `SuiteStatusApp` `com::concepts::Message` PODs. The snapshot SHALL carry version, owner, run id, EM pid/start ticks, heartbeat sequence, monotonic raw time, suite state, and at most 256 entries; each entry SHALL carry bounded app/instance names, `app_id`, pid/start ticks, `ProcessLifecycleState`, `AppState`, `ApplicationPhase`, attempt, restarts, and last lifecycle/phase timestamps.

#### Scenario: Snapshot carries bounded application entries

- **WHEN** the EM builds a snapshot for a suite with 256 applications
- **THEN** every entry is populated with its identity, pid, lifecycle, state, phase, attempt, and restart values and the snapshot reports 256 entries

#### Scenario: Snapshot never exceeds 256 entries

- **WHEN** more than 256 application statuses are supplied to the snapshot builder
- **THEN** the stored entry count is clamped to 256 and no out-of-bounds entry is written

#### Scenario: Snapshot is a fixed-layout message

- **WHEN** the snapshot and entry headers are compiled
- **THEN** both are trivially copyable, the snapshot header is cache-line aligned, and the entry and snapshot sizes match their pinned layout constants

### Requirement: Suite status snapshot diagnostics and JSON

`SuiteStatusSnapshot` and `SuiteStatusApp` SHALL provide a cold-path `to_string() const` member plus free `to_string` helper, a `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. Hostile or wrong-typed JSON SHALL leave the destination unchanged without throwing.

#### Scenario: Snapshot and entry round-trip through JSON and diagnostics

- **WHEN** a populated `SuiteStatusSnapshot` and its `SuiteStatusApp` entry pass through `to_json`/`from_json`, `to_string()`, and `std::format("{}", ...)`
- **THEN** every identity, state, phase, attempt, restart, and timestamp field is preserved, the text names the owner, run, application, lifecycle, state, and phase, and formatter output equals the member output

#### Scenario: Hostile snapshot JSON is non-throwing

- **WHEN** `from_json` receives a non-object, wrong-typed field, or out-of-range enum name for the snapshot or entry
- **THEN** the destination keeps its previous values and no exception escapes

### Requirement: EM publishes the suite status snapshot on transitions and heartbeat

The EM SHALL own one `com::Field<exec::SuiteStatusSnapshot>` on `Nexigen/<run_id>/EM/Status` with its companion field event. It SHALL publish on every transition of suite state, application lifecycle, state, phase, attempt, or restart count, and at a 1 Hz heartbeat with an incremented sequence and `CLOCK_MONOTONIC_RAW` `mono_ns`. Consumers SHALL treat snapshots older than 3 s as stale; a late subscriber SHALL read the latest value immediately.

#### Scenario: Transition is published immediately

- **WHEN** an application changes lifecycle, state, phase, attempt, or restart count, or the aggregate suite state changes
- **THEN** the EM immediately sets a new snapshot carrying the updated fields and the change timestamp

#### Scenario: Heartbeat publishes freshness without transitions

- **WHEN** the suite is steady and one second elapses without a transition
- **THEN** the EM publishes a heartbeat snapshot with an advanced heartbeat sequence and current monotonic raw `mono_ns` while entry values stay unchanged

#### Scenario: Late subscriber reads the current snapshot

- **WHEN** a reader connects to `Nexigen/<run_id>/EM/Status` after the last publish
- **THEN** its first read returns that snapshot and it observes a snapshot older than 3 s as stale

### Requirement: Suite status publication is best-effort

Suite status publication SHALL NOT block or fail launch, state transitions, stop, or restart decisions. A field creation, write, or notification failure SHALL be recorded as a visible degradation (warning log and counter) and SHALL NOT alter EM control outcomes or lifecycle ownership.

#### Scenario: Publication failure leaves control unaffected

- **WHEN** the EM cannot publish or notify the `Nexigen/<run_id>/EM/Status` field during a launch or stop transition
- **THEN** the transition still completes with the same result, the failure is logged and counted, and the EM attempts later publications again

#### Scenario: Best-effort publish does not block the control thread

- **WHEN** a field publisher is unavailable or its notification fails
- **THEN** the EM control iteration continues without blocking, allocating on an application hot path, or retrying synchronously

### Requirement: EM remains lifecycle owner and includes reported application phase

The EM SHALL remain the sole authority for final process lifecycle, exit classification, attempt numbers, and restart policy. It SHALL consume accepted `ApplicationLifecycleEvent` reports for its application entries, update the reported phase and phase timestamp, and log `app_phase` on each accepted phase change; duplicate or stale sequences and unmatched identities SHALL be ignored. A reported `Failed` or `Terminated` phase SHALL NOT itself cause an EM stop or restart decision.

#### Scenario: Accepted phase update is reflected and logged

- **WHEN** an application publishes a new sequence `ApplicationLifecycleEvent` with its matching application identity and pid
- **THEN** the EM updates that entry's phase, records the phase timestamp, publishes the snapshot transition, and logs `app_phase` naming the application, id, phase, and detail

#### Scenario: Stale or unmatched phase report is ignored

- **WHEN** the EM receives a phase event whose sequence is not newer than the recorded sequence or whose application identity cannot be matched
- **THEN** the snapshot entry is unchanged and no `app_phase` log is emitted for it

#### Scenario: Reported failure does not override EM lifecycle

- **WHEN** an application reports phase `Failed` while the EM owns a different lifecycle or restart decision
- **THEN** the reported phase is visible in the snapshot and log, while the EM lifecycle, attempt, restarts, and restart policy remain governed by the EM

### Requirement: No separate application heartbeat

The system SHALL NOT introduce a separate application heartbeat. Application liveness SHALL be derived by consumers from the EM status snapshot freshness plus its pid/start ticks and PHM supervision/freshness, and a stale snapshot SHALL not be presented as a current running state.

#### Scenario: Consumer combines snapshot freshness and process identity

- **WHEN** a snapshot entry carries a pid and start ticks and its snapshot is fresh within the 3 s TTL
- **THEN** a consumer can pair it with `/proc/<pid>` and PHM supervision rather than expecting a dedicated heartbeat channel

#### Scenario: Stale snapshot is not current liveness

- **WHEN** no snapshot heartbeat arrives for more than 3 s
- **THEN** consumers report stale or unknown freshness and do not treat the last recorded state as current proof of a live process
