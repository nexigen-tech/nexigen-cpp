# Spec Delta

## MODIFIED Requirements

### Requirement: Execution manager telemetry profile and identity

The suite supervisor SHALL configure its execution-manager metrics transport on the run-scoped service `Nexigen/<run_id>/Metrics`, using the manifest `exec_manager` identifier (default `exec_manager`) as the `app_id`, while generating the suite `metrics.json` profile for RootFG daemons. Single-instance CLI commands SHALL keep the existing `<cwd>/.nexigen-exec/` fallback settings path and default execution-manager identity without a suite metrics transport. The meter SHALL remain `exec`/`1.0.0`.

#### Scenario: Suite profile selects metrics transport

- **WHEN** a suite starts with a typical COM suite telemetry profile
- **THEN** the execution manager's metrics are published on the run-scoped metrics service with `app_id` equal to the resolved `exec_manager` value

#### Scenario: Custom execution manager identifier is stamped

- **WHEN** the manifest sets `exec_manager` to `EM_SUITE_A`
- **THEN** the execution manager's metric frames carry `EM_SUITE_A`

#### Scenario: Single-instance command keeps fallback profile

- **WHEN** a single-instance `start` runs without a suite manifest
- **THEN** it keeps the existing `<cwd>/.nexigen-exec/` fallback settings path and default execution-manager identity without a suite metrics transport
