# Spec Delta

## MODIFIED Requirements

### Requirement: Initial machine transition result query

The EM SHALL serve a request-response query on
`Nexigen/<run_id>/EM/InitialRootStateTransitionResult`. The response SHALL carry the
recorded initial transition result, or `InvalidArgument` when the manifest
declares no `RootFG`. The request SHALL be an empty POD and the response a
trivially copyable POD, so neither allocates or serializes on the transport.

#### Scenario: State Manager reads a successful startup

- **WHEN** the State Manager queries `Nexigen/run-42/EM/InitialRootStateTransitionResult` after the initial `RootFG:Startup` confirmed
- **THEN** the response reports `Success`

#### Scenario: State Manager reads a failed startup

- **WHEN** the initial `RootFG:Startup` transition exhausted its startup budget
- **THEN** the response reports the terminal failure (`OperationFailed` or `UnexpectedTermination`)

#### Scenario: No RootFG is declared

- **WHEN** the State Manager queries the service and the suite declares no `RootFG`
- **THEN** the response reports `InvalidArgument`

#### Scenario: Legacy query service is not opened

- **WHEN** the suite EM starts for `run-42`
- **THEN** it serves only `Nexigen/run-42/EM/InitialRootStateTransitionResult` and opens no `Nexigen/EM/InitialRootStateTransitionResult`
