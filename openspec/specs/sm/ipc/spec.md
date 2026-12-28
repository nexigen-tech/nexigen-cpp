# sm/ipc Specification

## Purpose

Defines the SM's external IPC surface: the `TriggerIn` request service applications use to request mode changes, the Field-based publication of the current state every process can read instantly, and the prepare-for-transition handshake.

## Requirements

### Requirement: Current state publication

The SM SHALL publish the current states of all Function Groups on the run-scoped `Nexigen/<run_id>/SM/Status` status channel through the Field pattern (`history_size = 1`), so any process starting later reads the current status from shared memory immediately without sending a request; the snapshot payload contract is owned by `platform-status-snapshots`. The SM SHALL NOT open per-group `Nexigen/SM/State/<group>` services in suite mode.

#### Scenario: Late process reads the state

- **WHEN** a process starts after a state change and reads `Nexigen/<run_id>/SM/Status`
- **THEN** its first read returns the current Function Group state without any request

#### Scenario: Legacy per-group state services are not created

- **WHEN** the SM starts for `run-42` and publishes group states
- **THEN** no service named `Nexigen/SM/State/<group>` is opened

### Requirement: TriggerIn request service

The SM SHALL provide a `TriggerIn` service at the run-scoped `Nexigen/<run_id>/SM/TriggerIn` through which authorized processes request mode changes with typed fixed-size request structures (no dynamic allocations, no pointers).

#### Scenario: Application requests a mode change

- **WHEN** an authorized application sends a typed `TriggerIn` request for `run-42`
- **THEN** it is sent on `Nexigen/run-42/SM/TriggerIn`, the SM receives the request payload and arbitrates it

#### Scenario: TriggerIn has no unscoped fallback

- **WHEN** the SM starts in a `run-42` suite and `Nexigen/run-42/SM/TriggerIn` is absent
- **THEN** the SM opens only the scoped TriggerIn service and never falls back to `Nexigen/SM/TriggerIn`

### Requirement: Prepare-for-transition handshake

Before commanding the EM to stop processes for a transition, the SM SHALL publish a
`TransitionPreparation(TargetState)` pre-notification on
`Nexigen/<run_id>/SM/Preparation` and start a `preparation_timeout`; it SHALL send
the final EM command when `preparation_timeout` elapses (v1 exposes no
acknowledgement channel on the preparation service).

#### Scenario: Services acknowledge before the switch

- **WHEN** a transition is prepared on `Nexigen/<run_id>/SM/Preparation`
- **THEN** the pre-notification carries the target state on the run-scoped preparation service and the final EM command is held until the preparation deadline

#### Scenario: Timeout forces the switch

- **WHEN** the preparation deadline elapses without a service acknowledgement
- **THEN** the SM proceeds with the final command anyway

#### Scenario: Legacy preparation service is removed

- **WHEN** the SM prepares a transition for `run-42`
- **THEN** it publishes only on `Nexigen/run-42/SM/Preparation` and opens no `Nexigen/SM/Preparation`

### Requirement: UCM channel is served by the arbitration loop

The SM SHALL open a `Nexigen/<run_id>/UCM/UpdateRequest` request-response server and
serve it from the arbitration loop after the TriggerIn drain. UCM handling SHALL
run on the same single writer thread; no additional thread or synchronization
SHALL be introduced.

#### Scenario: UCM request is served

- **WHEN** a UCM client sends an `UpdateRequest` for `run-42`
- **THEN** the arbitration loop receives it on `Nexigen/run-42/UCM/UpdateRequest`, applies the coordinator, and returns an `UpdateResponse`

#### Scenario: UCM does not block idle arbitration

- **WHEN** no UCM request is pending
- **THEN** the `serve_once` call is non-blocking and the loop remains WaitSet-driven

#### Scenario: Legacy UCM service is not opened

- **WHEN** the SM starts for `run-42`
- **THEN** it opens no `Nexigen/UCM/UpdateRequest` service

### Requirement: LSM-bound TriggerIn execution

The SM arbitration loop SHALL select the LSM for a bound group and run its
transition table from the same single writer thread. The selection cost SHALL be
a small in-memory lookup, with no new thread or synchronization.

#### Scenario: LSM runs in the arbitration loop

- **WHEN** a TriggerIn request arrives for a bound group
- **THEN** the LSM executes in the arbitration callback

#### Scenario: No binding keeps the existing service

- **WHEN** no LSM is bound to the requested group
- **THEN** the existing TriggerIn arbitration path runs unchanged

### Requirement: Recovery acknowledgement channel

The SM SHALL publish `RecoveryAck` samples on `Nexigen/<run_id>/SM/RecoveryAck` and ring `Nexigen/<run_id>/SM/RecoveryAckEvent` once per acknowledged recovery notification. The message SHALL be fixed-size and trivially copyable, and the publication SHALL occur on the arbitration thread with no additional thread or synchronization.

#### Scenario: Acknowledgement reaches the PHM daemon

- **WHEN** the SM acknowledges a recovery notification for `run-42`
- **THEN** the sample is published on `Nexigen/run-42/SM/RecoveryAck`, the paired wake event `Nexigen/run-42/SM/RecoveryAckEvent` is rung

#### Scenario: No PHM subscriber is harmless

- **WHEN** the SM publishes an acknowledgement and no PHM daemon is subscribed
- **THEN** the publication succeeds and arbitration continues unaffected

### Requirement: SM health and recovery channels are run-scoped

In suite mode the SM SHALL emit self-health checkpoints on `Nexigen/<run_id>/SM/Health`, serve recovery notifications on `Nexigen/<run_id>/SM/Recovery` with wake event `Nexigen/<run_id>/SM/RecoveryEvent`, and publish acknowledgements on `Nexigen/<run_id>/SM/RecoveryAck` with wake event `Nexigen/<run_id>/SM/RecoveryAckEvent`. None of these channels SHALL be opened with unscoped names in suite mode.

#### Scenario: SM health channel is run-scoped

- **WHEN** the SM emits a self-health checkpoint for `run-42`
- **THEN** it publishes on `Nexigen/run-42/SM/Health` and never creates `Nexigen/SM/Health`

#### Scenario: SM recovery pair is run-scoped

- **WHEN** PHM and SM exchange a recovery notification and acknowledgement for `run-42`
- **THEN** they use `Nexigen/run-42/SM/Recovery`, `Nexigen/run-42/SM/RecoveryEvent`, `Nexigen/run-42/SM/RecoveryAck`, and `Nexigen/run-42/SM/RecoveryAckEvent`

#### Scenario: No unscoped recovery pair is created

- **WHEN** the SM starts in a `run-42` suite
- **THEN** it opens no service named `Nexigen/SM/Recovery`, `Nexigen/SM/RecoveryEvent`, `Nexigen/SM/RecoveryAck`, or `Nexigen/SM/RecoveryAckEvent`
