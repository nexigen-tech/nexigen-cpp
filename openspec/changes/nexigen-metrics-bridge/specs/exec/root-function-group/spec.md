# Spec Delta

## ADDED Requirements

### Requirement: Metrics bridge is recorder-gated and non-gating

When `metrics_bridge.process` is configured, the EM SHALL track it as an optional non-gating RootFG process and SHALL launch it only after `RecorderStatus` reports a fresh `Recording` heartbeat. Its launch SHALL receive resolved `cpus`, `NEXIGEN_BACKGROUND_CPUS`, optional resource-group cgroup/RLIMIT limits, and `metrics_bridge.json`; its absence, failure, or restart SHALL NOT gate or fail `RootFG:Startup`, and recorder loss uses shared spool/replay while mandatory processes continue.

#### Scenario: Bridge does not gate RootFG readiness

- **WHEN** mandatory RootFG processes are ready but the recorder is not Recording and the bridge is configured
- **THEN** `RootFG:Startup` still confirms successfully, the bridge remains unstarted with a visible awaiting state, and no mandatory process is blocked

#### Scenario: Recorder readiness starts the optional bridge

- **WHEN** the recorder reports fresh Recording and the bridge process is configured
- **THEN** the EM launches the bridge as non-gating with inherited placement, background pool, resource limits, and config, records its status separately, and stops it with the suite while bridge failure remains degraded telemetry only

#### Scenario: RootFG bridge receives background pool and limits

- **WHEN** the bridge app declares `background_cpu_affinity` and joins a resource group
- **THEN** the EM exports the resolved pool as `NEXIGEN_BACKGROUND_CPUS`, applies CPU/memory limits and affinity at launch, and keeps bridge non-gating
