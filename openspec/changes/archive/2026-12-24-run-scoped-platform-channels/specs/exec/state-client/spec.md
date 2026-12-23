# Spec Delta

## MODIFIED Requirements

### Requirement: Suite supervisor hosts the StateClient control path

When `NEXIGEN_ENABLE_COM` is enabled, the suite supervisor SHALL host the `StateClient` receiver on `Nexigen/<run_id>/EM/StateCommand`, its emergency companion `Nexigen/<run_id>/EM/StateCommandEmergency`, and the `Nexigen/<run_id>/EM/State/<app>` readiness inbox. A suite-path `SetState` SHALL drive the same `FunctionGroupRegistry`, process table, and transition engine as `nexigen-em`; with the gate disabled the documented non-reporting fallback exposes no `StateClient`.

#### Scenario: Suite supervisor receives SetState

- **WHEN** the SM sends `SetState` on `Nexigen/run-42/EM/StateCommand` while a suite supervisor for `run-42` is running with COM enabled
- **THEN** the supervisor's `StateClient` validates the command and drives the suite's Function Group transition

#### Scenario: Suite readiness gates confirmation

- **WHEN** a requested suite state includes a reporting daemon that has not reported `Running` on `Nexigen/run-42/EM/State/<app>`
- **THEN** the transition reports `InProgress` and does not set the target state current

#### Scenario: Gate-off suite exposes no StateClient

- **WHEN** the build has `NEXIGEN_ENABLE_COM=OFF`
- **THEN** the suite supervisor uses the documented file-based/non-reporting fallback and does not create a `StateClient`

#### Scenario: Legacy control names are not opened

- **WHEN** the suite supervisor starts for `run-42`
- **THEN** it opens no `Nexigen/EM/StateCommand`, `Nexigen/EM/StateCommandEmergency`, or `Nexigen/EM/State/<app>` service
