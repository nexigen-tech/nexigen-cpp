# Spec Delta

## ADDED Requirements

### Requirement: Recorder process is started best-effort and is non-gating

On a `RootFG` transition, the suite control host SHALL attempt to start the configured `recorder.process` first, then start the remaining RootFG applications independently. A recorder launch failure, crash, or missing readiness SHALL NOT mark the transition failed or move the group to `Undefined`; it SHALL remain visible as degraded telemetry and may be retried by its restart policy.

#### Scenario: Recorder launch failure does not fail RootFG Startup

- **WHEN** the recorder process fails to launch during `RootFG:Startup`
- **THEN** the supervisor still starts and confirms the mandatory RootFG processes and reports the recorder failure separately

#### Scenario: Recorder starts first when launch succeeds

- **WHEN** `RootFG:Startup` begins and every mandatory process is pending
- **THEN** the control host attempts the recorder launch before the mandatory RootFG launches

#### Scenario: Recorder retry stays in the background

- **WHEN** the recorder exits abnormally and has restart budget remaining
- **THEN** its configured retry policy schedules another launch without requiring another `RootFG` transition

### Requirement: Optional recorder process is excluded from readiness gating

`ExecutionStateTracker` SHALL mark the configured `recorder.process` as optional/non-gating: `run_confirmed` and `transition_failed` SHALL evaluate mandatory processes only, while the recorder's state remains tracked and reported for operators and telemetry.

#### Scenario: Missing recorder readiness does not block confirmation

- **WHEN** every mandatory RootFG process reported `Running` and the recorder is still `Starting` or `Failed`
- **THEN** `run_confirmed` reports success for the transition

#### Scenario: Mandatory readiness still gates confirmation

- **WHEN** one mandatory RootFG process has not reported `Running`
- **THEN** `run_confirmed` remains false even if the recorder is ready

#### Scenario: Recorder is stopped on RootFG Off or suite stop

- **WHEN** `RootFG` enters `Off` or the suite is stopped
- **THEN** the optional recorder process is stopped or terminated like any foundation process despite being non-gating
