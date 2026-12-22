# Spec Delta

## MODIFIED Requirements

### Requirement: Startup and shutdown sequencing

SM sequences `Off -> Startup -> Verify -> Run` and shutdown `Run -> Shutdown -> Off`
(groups `Off`, then `RootFG` `Shutdown`/`Off`). With EM control it SHALL report
readiness, query `GetInitialRootStateTransitionResult`, request `RootFG:Verify` then
`Run` via `StateClient` on `Success`; terminal failure aborts visibly. Without EM it
keeps the fallback. Shutdown SHALL request `RootFG:Shutdown`, never `Off`; `Restart`
returns to `Startup` without `Off`; groups SHALL NOT start before `RootFG:Run`.

#### Scenario: Startup advances through the states

- **WHEN** the SM takes control and an EM control path is reachable
- **THEN** it reports readiness, waits for the initial transition result, and advances `Verify -> Run` only after the EM confirms each state

#### Scenario: Startup failure aborts visibly

- **WHEN** the initial `RootFG:Startup` transition fails or `Verify`/`Run` exhausts its budget
- **THEN** the SM exits nonzero instead of advancing the platform state

#### Scenario: Standalone SM keeps the synchronous fallback

- **WHEN** the EM query and command channels are unavailable
- **THEN** the SM logs a warning and advances `Verify -> Run` synchronously as before

#### Scenario: Shutdown sequences the groups

- **WHEN** the shutdown signal arrives
- **THEN** the SM moves every application group to `Off`, requests `RootFG:Shutdown`, and exits while the EM performs the final `Off`

#### Scenario: Restart re-enters startup without power-off

- **WHEN** a restart is requested while in `Run`
- **THEN** the SM transitions `RootFG` to `Restart` and then back to `Startup`, without entering `Off`

#### Scenario: Application groups wait for RootFG Run

- **WHEN** `RootFG` has not yet reached `Run`
- **THEN** no application Function Group is started
