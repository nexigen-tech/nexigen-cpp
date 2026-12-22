# Spec Delta

## MODIFIED Requirements

### Requirement: Lifecycle-armed supervision

The PHM supervisor SHALL accept EM execution-state notifications per process. On
`Running` it SHALL arm Alive/Logical/Deadline supervision and reset failure counters; on
`Terminating`/`Terminated` it SHALL suspend supervision. `Failed` SHALL place it in
`Exhausted` and SHALL NOT restart it again. A suspended process SHALL NOT become
`Expired`, SHALL keep its last non-failure status, and SHALL NOT trigger recovery. A
process without lifecycle notifications SHALL keep pre-change behavior.

#### Scenario: Running arms supervision

- **WHEN** PHM receives `Running` for a supervised process
- **THEN** Alive and Deadline supervision start for it and the failure counters reset

#### Scenario: Terminating suspends supervision

- **WHEN** PHM receives `Terminating` while the process is within its Alive window
- **THEN** the process is not reported `Expired` and no recovery action is applied

#### Scenario: Terminated does not trigger recovery

- **WHEN** PHM receives `Terminated` for a process and its Alive window later elapses
- **THEN** the supervisor keeps the process suspended and the recovery handler is not invoked

#### Scenario: Failed exhaustion is terminal

- **WHEN** PHM receives `Failed` for a process whose restart budget is spent
- **THEN** the process becomes `Exhausted`, no further restart is requested, and the escalation path runs once

#### Scenario: Legacy PHM keeps working

- **WHEN** no lifecycle event is ever received for a supervised process
- **THEN** Alive, Logical, and Deadline supervision behave exactly as before
