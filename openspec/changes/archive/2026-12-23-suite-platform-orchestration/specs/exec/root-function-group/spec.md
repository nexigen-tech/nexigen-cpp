# Spec Delta

## ADDED Requirements

### Requirement: RootFG foundation processes are ordinary manifest applications

`chronod`, `recd`, `sm`, `phmd`, and optional telemetry daemons SHALL be
ordinary `apps[]` entries with `function_group: "RootFG"`, ordered by
same-group `startup_configs[].dependencies` and kept alive across states with
identical startup configs.

#### Scenario: Foundation processes are RootFG applications

- **WHEN** a manifest declares `chronod`, `recd`, `sm`, and `phmd` in `apps[]` with `function_group: "RootFG"`
- **THEN** validation accepts the manifest and the EM launches them during `RootFG:Startup`

#### Scenario: Dependencies order the foundation

- **WHEN** `recd` depends on `chronod:running`, and `sm`/`phmd` depend on `recd:running`, all for the same RootFG state
- **THEN** `chronod` starts first, `recd` starts only after `chronod` is ready, and `sm`/`phmd` start only after `recd` is ready

#### Scenario: Foundation survives consecutive RootFG states

- **WHEN** a foundation process has identical startup configurations for `Startup`, `Verify`, `Run`, and `Shutdown`
- **THEN** it stays running through those transitions and is stopped only when RootFG enters a state where it has no configuration or reaches `Off`

### Requirement: RootFG startup confirms only after the foundation is ready

The EM SHALL confirm `RootFG:Startup` only when every RootFG process bound to
that state has reported readiness or completed successfully according to its
process type, and every RootFG dependency has been satisfied. A failed or
unready foundation process SHALL fail the initial RootFG transition and SHALL
prevent any non-RootFG Function Group from leaving an off-like state. The
time-base gate SHALL apply to a dependency whose target is the manifest
`time_base.process`.

#### Scenario: All foundation processes ready confirms Startup

- **WHEN** `chronod`, `recd`, `sm`, and `phmd` are ready during `RootFG:Startup`
- **THEN** the EM confirms `RootFG:Startup` and records `Success` as the initial RootFG result

#### Scenario: Unready foundation blocks Startup

- **WHEN** `recd` does not become ready within its startup timeout
- **THEN** `RootFG:Startup` fails, the initial result is a failure, and no application Function Group is started

#### Scenario: Time-base readiness gates dependents

- **WHEN** `recd` depends on `chronod:running` and `chronod` is the manifest `time_base.process`
- **THEN** `recd` does not start until `chronod` is running and the configured time-base segment reports ready

### Requirement: Application Function Groups do not start before RootFG Run

The EM SHALL reject or defer any transition of a non-RootFG application
Function Group to a non-off-like state while `RootFG` is not in `Run`. This
gate SHALL apply both to State Manager commands and to the suite supervisor's
initial-state handling; the supervisor SHALL NOT pre-start application groups
alongside `RootFG:Startup`.

#### Scenario: Application group waits for RootFG Run

- **WHEN** `RootFG` is in `Startup`, `Verify`, or `Shutdown` and a request moves an application group from `Off` to `Running`
- **THEN** the transition is rejected and the application group stays `Off`

#### Scenario: Suite start does not auto-start application groups

- **WHEN** a suite starts with `RootFG` and an application group whose `initial_state` is `Off`
- **THEN** only `RootFG:Startup` is requested initially; the application group starts only after the State Manager moves it once `RootFG` is `Run`

#### Scenario: RootFG Run permits application start

- **WHEN** `RootFG` has reached `Run` and the State Manager requests an application group's non-off-like state
- **THEN** the EM executes the transition normally
