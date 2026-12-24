# sm/status-snapshot Specification

## Purpose

Defines the single bounded State Manager status snapshot published over a run-scoped `com::Field` and companion event, replacing per-group state fields for non-blocking application reads and the observer boundary.

## Requirements

### Requirement: SM status snapshot vocabulary and bounds

`nexigen::sm` SHALL expose fixed-size, trivially copyable `SmStatusSnapshot` and `SmGroupStatus` PODs usable as `com::concepts::Message`. The snapshot SHALL carry version, bounded owner identity, group count, heartbeat sequence, `CLOCK_MONOTONIC_RAW` timestamp, and at most 256 group entries. Each group entry SHALL carry bounded name, current state name, and `last_change_mono_ns` on `CLOCK_MONOTONIC_RAW`. The snapshot SHALL be cache-line aligned and fixed-size with no dynamic members.

#### Scenario: Snapshot lists all Function Groups

- **WHEN** the SM builds a snapshot for its manifest groups
- **THEN** every group carries its name, current state, and last change monotonic raw timestamp and the group count matches the manifest

#### Scenario: Snapshot bounds are enforced

- **WHEN** a group list exceeds 256 entries
- **THEN** the stored group count is bounded to 256 and no out-of-bounds entry is written

#### Scenario: Snapshot layout is fixed

- **WHEN** the snapshot and group headers are compiled
- **THEN** both are trivially copyable, the snapshot is cache-line aligned, and the sizes and alignment match the pinned layout constants

### Requirement: SM status snapshot diagnostics and JSON

`SmStatusSnapshot`, `SmGroupStatus`, and `StatePublication` SHALL provide a cold-path `to_string() const` member plus free `to_string` helper, a `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. Hostile or wrong-typed JSON SHALL leave the destination unchanged without throwing.

#### Scenario: SM snapshot and group round-trip through JSON and diagnostics

- **WHEN** a populated `SmStatusSnapshot`, `SmGroupStatus`, and `StatePublication` diagnostic pass through `to_json`/`from_json`, `to_string()`, and `std::format("{}", ...)`
- **THEN** every owner, heartbeat, group name, state, and timestamp is preserved, the diagnostic text names the snapshot/group data, and formatter output equals the member output

#### Scenario: Hostile SM snapshot JSON is ignored

- **WHEN** `from_json` receives a non-object, wrong-typed field, or an out-of-range number of groups
- **THEN** the destination keeps its previous values and no exception escapes

### Requirement: SM publishes one run-scoped Field and heartbeat

The SM SHALL own one `com::Field<sm::SmStatusSnapshot>` on `Nexigen/<run_id>/SM/Status` with companion field event (`history_size = 1`). It SHALL set the Field on every group state change with updated state and `last_change_mono_ns`, and at a 1 Hz heartbeat with incremented sequence and `CLOCK_MONOTONIC_RAW` `mono_ns`. Consumers SHALL treat snapshots older than 3 s as stale; a late subscriber SHALL read the latest immediately. Publication failure SHALL be visible and SHALL NOT block arbitration.

#### Scenario: State change updates the single snapshot immediately

- **WHEN** a Function Group state changes
- **THEN** the SM publishes `Nexigen/<run_id>/SM/Status` with that group's new state and updated `last_change_mono_ns`

#### Scenario: Heartbeat refreshes liveness without state changes

- **WHEN** no group changes state for one second
- **THEN** the SM publishes a heartbeat snapshot with a newer heartbeat sequence and `mono_ns` while group states and change times stay unchanged

#### Scenario: Late subscriber reads the current states

- **WHEN** a reader connects after state changes occurred
- **THEN** its first read of the status Field returns every group's current state immediately

#### Scenario: Publication failure does not block arbitration

- **WHEN** setting or notifying the status Field fails
- **THEN** the failure is logged/counted as degradation and TriggerIn arbitration continues

#### Scenario: Snapshot field creation failure prevents SM readiness

- **WHEN** the `Nexigen/<run_id>/SM/Status` Field cannot be created during SM initialization
- **THEN** SM initialization fails before arbitration starts and no readiness report is sent

### Requirement: Legacy per-group state Fields are removed

Legacy per-group `Nexigen/SM/State/<group>` Fields SHALL NOT be created and no compatibility layer SHALL be provided. All Function Group state SHALL be published only through `Nexigen/<run_id>/SM/Status`.

#### Scenario: No legacy per-group state fields exist

- **WHEN** the SM starts with any number of Function Groups
- **THEN** no `Nexigen/SM/State/<group>` service is created and all group states are available from `Nexigen/<run_id>/SM/Status`

### Requirement: Applications read Function Group state from the snapshot non-blockingly

Applications and `SupervisedEntity` SHALL read their own Function Group state by looking up the group name in the current `SmStatusSnapshot` Field from a cached listener, without blocking, polling the state machine, or opening a per-group state Field. When the status snapshot is absent or stale beyond 3 s, the read SHALL report no valid state/unavailable rather than blocking or returning a stale state as current.

#### Scenario: Application observes its group state from the snapshot

- **WHEN** the SM publishes `SafeState` for the application's Function Group
- **THEN** the application's group-state read from `SmStatusSnapshot` returns `SafeState` without blocking or polling

#### Scenario: Late application reads the current state

- **WHEN** an application opens the status Field after the SM published group states
- **THEN** its first read finds its group in the snapshot and returns the current state

#### Scenario: Missing or stale snapshot reports unavailable

- **WHEN** no snapshot exists or the snapshot is older than 3 s
- **THEN** the group-state read reports no valid state without blocking and the application can apply its own safe response

### Requirement: Observer boundary uses only SM snapshot and audit/logs/metrics

Observers SHALL read SM group state only from the `SmStatusSnapshot` Field, the SM audit log and its log mirror, and SM/EM logs and metrics; they SHALL NOT subscribe to `TriggerIn`, per-group state fields, or control channels, and SHALL NOT invoke state changes. `TriggerIn`, preparation/acknowledgement, recovery, and EM command channels SHALL remain control-plane and SHALL NOT be duplicated into the status snapshot.

#### Scenario: Observer sees transitions without TriggerIn

- **WHEN** a Function Group transition occurs
- **THEN** an observer reading the status snapshot and audit/logs sees the new group state and transition record without calling or subscribing to `TriggerIn`

#### Scenario: Control channels remain separate from status

- **WHEN** the SM exchanges TriggerIn requests, preparation notifications, recovery acknowledgements, or EM commands
- **THEN** those control messages stay on their existing control-plane channels and are not copied into `SmStatusSnapshot`

#### Scenario: Observer cannot mutate state through the snapshot

- **WHEN** an observer opens the SM status service
- **THEN** it has read/listen access only and cannot write state or trigger a transition through that Field
