# Spec Delta

## MODIFIED Requirements

### Requirement: EM publishes process lifecycle

With the COM control host active, the EM SHALL publish `ProcessLifecycleEvent` on `Nexigen/<run_id>/PHM/ExecutionState` and ring `Nexigen/<run_id>/PHM/ExecutionStateEvent` when the process table reports `Running`, starts `Terminating`, or reaps `Terminated`. It SHALL publish `Failed` once when the restart budget is exhausted and SHALL NOT publish `Running` afterwards until a later successful launch; a restart SHALL publish `Running` again. Publishing SHALL succeed with no PHM subscriber.

#### Scenario: Readiness publishes Running

- **WHEN** a reporting daemon reports readiness and the tracker records `Running`
- **THEN** the control host publishes `Running` for that application with its Function Group

#### Scenario: Stop publishes Terminating then Terminated

- **WHEN** the transition engine stops a running application and the reaper records its exit
- **THEN** the control host publishes `Terminating` before the suite stop call and `Terminated` after the reap

#### Scenario: Exhausted budget publishes Failed once

- **WHEN** the last permitted restart attempt also fails to reach `Running`
- **THEN** the control host publishes `Failed` for that application exactly once and starts no further attempt

#### Scenario: No PHM subscriber is harmless

- **WHEN** the control host publishes lifecycle samples and no PHM daemon is running
- **THEN** the publication succeeds and suite control continues unaffected

#### Scenario: Lifecycle channels are run-scoped

- **WHEN** the control host for `run-42` publishes lifecycle changes
- **THEN** it uses only `Nexigen/run-42/PHM/ExecutionState` and `Nexigen/run-42/PHM/ExecutionStateEvent`, never the unscoped names
