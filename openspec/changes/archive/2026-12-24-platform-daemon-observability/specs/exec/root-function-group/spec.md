# Spec Delta

## MODIFIED Requirements

### Requirement: RootFG foundation processes are ordinary manifest applications

`chronod`, `recd`, `sm`, `phmd`, and optional telemetry daemons SHALL be
ordinary `apps[]` entries with `function_group: "RootFG"`. Mandatory foundation
processes SHALL be ordered by same-group `startup_configs[].dependencies` and
kept alive across states with identical startup configs. The configured
`recorder.process` SHALL be launched first best-effort and SHALL have no
dependency edges to or from other applications.

#### Scenario: Foundation processes are RootFG applications

- **WHEN** a manifest declares `chronod`, `recd`, `sm`, and `phmd` in `apps[]` with `function_group: "RootFG"`
- **THEN** validation accepts the manifest and the EM launches them during `RootFG:Startup`

#### Scenario: Dependencies order the foundation

- **WHEN** `sm` and `phmd` declare a dependency on `chronod:running`, all for the same RootFG state
- **THEN** `chronod` starts first and `sm`/`phmd` start only after `chronod` is ready; the recorder has no dependency edges

#### Scenario: Foundation survives consecutive RootFG states

- **WHEN** a foundation process has identical startup configurations for `Startup`, `Verify`, `Run`, and `Shutdown`
- **THEN** it stays running through those transitions and is stopped only when RootFG enters a state where it has no configuration or reaches `Off`

### Requirement: RootFG startup confirms only after the foundation is ready

The EM SHALL confirm `RootFG:Startup` when every mandatory RootFG process bound to that state is ready or completed successfully according to its process type and every dependency is satisfied. `recorder.process` SHALL NOT gate the transition; its absence, failure, or unreadiness SHALL NOT fail startup or block application groups. The time-base gate SHALL apply to dependencies on `time_base.process`.

#### Scenario: All foundation processes ready confirms Startup

- **WHEN** `chronod`, `sm`, and `phmd` are ready during `RootFG:Startup`, with or without `recd`
- **THEN** the EM confirms `RootFG:Startup` and records `Success` as the initial RootFG result

#### Scenario: Unready foundation blocks Startup

- **WHEN** `sm` or `phmd` does not become ready within its startup timeout
- **THEN** `RootFG:Startup` fails, the initial result is a failure, and no application Function Group is started

#### Scenario: Time-base readiness gates dependents

- **WHEN** `sm` depends on `chronod:running` and `chronod` is the manifest `time_base.process`
- **THEN** `sm` does not start until `chronod` is running and the configured time-base segment reports ready

## ADDED Requirements

### Requirement: Recorder process does not gate RootFG readiness

The configured `recorder.process` SHALL be tracked as an optional, non-gating RootFG process. Its absence, failure, or stale readiness SHALL leave `RootFG:Startup` successful and visible as degraded telemetry, while mandatory RootFG processes continue to gate the transition.

#### Scenario: Unready recorder does not block Startup

- **WHEN** `recd` stays `Starting`, crashes, or never becomes ready while mandatory RootFG processes are ready
- **THEN** `RootFG:Startup` still confirms and records `Success`, while the recorder degradation is visible in suite state/logging

#### Scenario: Recorder failure does not move RootFG to Undefined

- **WHEN** the recorder process fails during `RootFG:Startup`
- **THEN** the group state remains governed by mandatory processes and does not become `Undefined` solely because of the recorder
