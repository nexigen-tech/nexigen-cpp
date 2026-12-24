# Spec Delta

## ADDED Requirements

### Requirement: Metrics bridge is recorder-gated and non-gating

When `metrics_bridge.process` is configured, the EM SHALL track it as an optional non-gating RootFG process and SHALL launch it only after `RecorderStatus` reports a fresh `Recording` heartbeat. Its absence, failure, or restart SHALL NOT gate or fail `RootFG:Startup`; after launch, recorder loss SHALL be handled by the shared spool/replay path while mandatory foundation processes continue.

#### Scenario: Bridge does not gate RootFG readiness

- **WHEN** mandatory RootFG processes are ready but the recorder is not Recording and the bridge is configured
- **THEN** `RootFG:Startup` still confirms successfully, the bridge remains unstarted with a visible awaiting state, and no mandatory process is blocked

#### Scenario: Recorder readiness starts the optional bridge

- **WHEN** the recorder reports fresh Recording and the bridge process is configured
- **THEN** the EM launches the bridge as non-gating, records its status separately, and stops it with the suite while bridge failure remains degraded telemetry only
