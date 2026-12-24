# phm/status-snapshot Specification

## Purpose

Defines the bounded PHM status snapshot published over a run-scoped `com::Field` and companion event, its per-process supervision, health, claim, fault/recovery, and checkpoint-freshness data, and the PHM daemon's per-process health listeners.

## Requirements

### Requirement: PHM status snapshot vocabulary and bounds

`nexigen::phm` SHALL expose trivially copyable `PhmStatusSnapshot` and `PhmProcessStatus` `com::Message` PODs. The snapshot SHALL carry version, owner, process count, heartbeat sequence, `CLOCK_MONOTONIC_RAW` time, watchdog state/feeds, at most 256 entries, and a truncation flag. Each entry SHALL carry name, `SupervisionStatus`, `HealthState`, health-reported/claim flags, suspension/checkpoint flags, accepted total, last checkpoint id/time, last fault/recovery kind/time, and last watchdog time.

#### Scenario: Snapshot covers supervision, health, claim, and freshness fields

- **WHEN** the PHM daemon fills a status snapshot from its manifest and runtime state
- **THEN** each of up to 256 entries carries its supervision status, health state and reported flag, claim flags, suspension, checkpoint freshness, and last fault/recovery fields

#### Scenario: Process count is bounded

- **WHEN** a manifest has more than 256 supervised processes
- **THEN** the snapshot carries the first 256 entries, reports the bounded count, and sets the truncation flag

#### Scenario: Snapshot is a fixed-layout message

- **WHEN** the snapshot and process-entry headers are compiled
- **THEN** both are trivially copyable, the snapshot is cache-line aligned, and their sizes and alignment match the pinned layout constants

### Requirement: PHM status snapshot diagnostics and JSON

`PhmStatusSnapshot` and `PhmProcessStatus` SHALL provide a cold-path `to_string() const` member plus free `to_string` helper, a `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. Hostile or wrong-typed JSON SHALL leave the destination unchanged without throwing.

#### Scenario: Snapshot and process entry round-trip

- **WHEN** a populated `PhmStatusSnapshot` and `PhmProcessStatus` pass through `to_json`/`from_json`, `to_string()`, and `std::format("{}", ...)`
- **THEN** every enum, flag, counter, and timestamp is preserved, the text names the process, supervision, health, claim, freshness, and watchdog data, and formatter output equals the member output

#### Scenario: Hostile PHM snapshot JSON is ignored

- **WHEN** `from_json` receives a non-object, wrong-typed field, or unknown enum name
- **THEN** the destination keeps its previous values and no exception escapes

### Requirement: PHM transitions and heartbeat publish the status Field

The PHM daemon SHALL own one `com::Field<phm::PhmStatusSnapshot>` on `Nexigen/<run_id>/PHM/Status` with its companion field event. It SHALL publish on supervision, health, claim, suspension, fault, recovery, or watchdog transitions and at a 1 Hz heartbeat with incremented sequence and `CLOCK_MONOTONIC_RAW` `mono_ns`. Consumers SHALL treat snapshots older than 3 s as stale and read the latest immediately on connect; publication failure SHALL be visible and SHALL NOT stop supervision or recovery.

#### Scenario: Transition publishes the snapshot

- **WHEN** a process changes supervision status, health state, claim verification, suspension, fault, recovery, or watchdog state
- **THEN** the PHM daemon sets a new Field snapshot carrying the change and its monotonic raw timestamp

#### Scenario: Heartbeat advances freshness without transitions

- **WHEN** supervision is steady for one second
- **THEN** the PHM daemon publishes a heartbeat snapshot with a newer heartbeat sequence and `mono_ns` while unchanged entries keep their values

#### Scenario: Publication failure does not stop supervision

- **WHEN** creating, setting, or notifying the PHM status Field fails
- **THEN** the failure is logged/counted as degradation and checkpoint ticks, supervision, recovery, and watchdog behavior continue unchanged

### Requirement: Checkpoint freshness updates in O(1) without Field writes

For each process the PHM daemon SHALL maintain `has_checkpoint`, `checkpoints_accepted_total`, `last_checkpoint_id`, `last_checkpoint_mono_ns` on `CLOCK_MONOTONIC_RAW`, and `suspended`. An accepted checkpoint SHALL update these fields in O(1) without allocation and without calling `Field::set`; updated values SHALL appear in the next transition or 1 Hz snapshot. Checkpoints from an unverified claim SHALL be excluded from freshness.

#### Scenario: Accepted checkpoints update only internal freshness

- **WHEN** a process emits many accepted checkpoints between two publication instants
- **THEN** each updates the freshness counters in O(1) without allocation or Field writes, and the next heartbeat or transition snapshot reports the accumulated total, last id, and monotonic raw timestamp

#### Scenario: Unverified claim checkpoints are excluded

- **WHEN** a process whose manifest entry requires a claim emits checkpoints before claim verification
- **THEN** the checkpoints are dropped and counted as rejections, freshness does not advance, and the snapshot reports `claim_verified=false` with `claim_required=true`

### Requirement: Suspension and incarnation freshness

`suspended` SHALL be true while the EM reports `Terminating` or `Terminated`; checkpoint age while suspended SHALL NOT be reported as a hang. EM `Running` SHALL begin a fresh incarnation with `has_checkpoint=false`, zero last checkpoint fields, and `suspended=false`, while `checkpoints_accepted_total` stays cumulative. Absent or unsupervised processes SHALL be represented by consumers as `not_supervised`/`unavailable`, never `dead`.

#### Scenario: Suspension marks freshness suspended

- **WHEN** the EM reports `Terminating` or `Terminated` for a supervised process
- **THEN** the next transition snapshot sets `suspended=true`, and an elapsed checkpoint age during suspension is not reported as a hang or stale checkpoint

#### Scenario: New incarnation starts fresh freshness

- **WHEN** the EM reports `Running` for a restarted process
- **THEN** `suspended` clears, the process's freshness state starts without a prior checkpoint until a new accepted checkpoint arrives, and `checkpoints_accepted_total` remains cumulative

#### Scenario: Absent or unsupervised process is not dead

- **WHEN** a process is absent from the PHM status snapshot or has no supervision entry
- **THEN** consumers represent it as `not_supervised`/`unavailable`, never as `dead`

### Requirement: PHM subscribes to per-process health channels

`nexigen-phmd` SHALL open and drain one listener for each supervised process's effective health service (`health_service` or `<service_name>/health`) on its existing WaitSet loop without polling or adding a thread. A notification SHALL update that process's `HealthState` and mark it reported; a change SHALL log `health_state_changed`. Until then `HealthState` SHALL be `Ok` with `reported=false`; an unavailable health channel SHALL degrade observability and keep health unreported.

#### Scenario: Health notification updates state and logs

- **WHEN** a supervised process publishes `HealthState::Warning` on its resolved health service
- **THEN** the PHM daemon wakes from the WaitSet, updates the process health state and reported flag in the snapshot, and logs `health_state_changed` naming the process, previous state, and new state

#### Scenario: Reported flag distinguishes default from reported

- **WHEN** no health notification has arrived for a process
- **THEN** the snapshot carries `HealthState::Ok` with `reported=false`

#### Scenario: Unavailable health channel is degraded observability

- **WHEN** a process's health service cannot be opened
- **THEN** the daemon continues supervising checkpoints and lifecycle, keeps that process's health unreported, and logs/counts the degradation without failing startup

### Requirement: Health states do not alter supervision policy

Health states SHALL NOT alter supervision status, recovery rules, fault recording, or watchdog policy. `HealthState::Error` and `HealthState::Critical` SHALL NOT automatically become `Expired` or trigger recovery or watchdog action.

#### Scenario: Health errors do not trigger supervision expiry or recovery

- **WHEN** a process reports `HealthState::Error` or `HealthState::Critical` while its supervision status is `Ok`
- **THEN** supervision status stays `Ok`, no fault record or recovery dispatch or watchdog trigger is produced, and only the health fields and snapshot transition change
