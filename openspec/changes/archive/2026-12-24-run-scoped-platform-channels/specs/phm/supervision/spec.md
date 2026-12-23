# Spec Delta

## MODIFIED Requirements

### Requirement: Lifecycle channel diagnostics

The PHM daemon SHALL expose the lifecycle channel state through its existing cold-path diagnostics, naming the run-scoped standard service `Nexigen/<run_id>/PHM/ExecutionState` and the number of lifecycle notifications applied.

#### Scenario: Lifecycle diagnostics are readable

- **WHEN** the daemon for `run-42` renders its diagnostics after applying lifecycle events
- **THEN** the text names `Nexigen/run-42/PHM/ExecutionState` and the applied notification count

#### Scenario: Legacy lifecycle service is not reported

- **WHEN** the daemon for `run-42` renders its diagnostics
- **THEN** the text does not report `Nexigen/PHM/ExecutionState` as its active lifecycle service
