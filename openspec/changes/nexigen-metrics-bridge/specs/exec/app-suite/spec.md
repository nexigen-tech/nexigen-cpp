# Spec Delta

## ADDED Requirements

### Requirement: Metrics bridge manifest section and generated config

`SuiteManifest` SHALL accept optional `metrics_bridge` with `process`, `probe_socket`, `probe_token_file`, bounded `max_series` (128, 1–1024), `sample_interval_ms` (1000, 100–2000), `publish_interval_ms` (5000, 1000–60000), `detail`, and `lifetime_stats`. When present `process` SHALL name a RootFG app; invalid bounds/dependencies reject. EM SHALL generate `metrics_bridge.json` and append `--app-id`, `--telemetry-settings`, and `--config <path>`.

#### Scenario: Absent section leaves suite unchanged

- **WHEN** a valid manifest omits `metrics_bridge`
- **THEN** validation succeeds, no bridge config is generated, and no bridge process is launched

#### Scenario: Valid section generates config and launch args

- **WHEN** a manifest declares `metrics_bridge.process` naming a RootFG app with valid bounds
- **THEN** `metrics_bridge.json` carries run-scoped service names, app_id, probe endpoint/token-file reference, intervals, max_series, profile flags and spool settings, and the bridge launch command carries `--app-id`, `--telemetry-settings`, and `--config`

#### Scenario: Invalid section is rejected before launch

- **WHEN** `process` is missing/non-RootFG, `max_series`/intervals are out of range, or the bridge has dependency edges
- **THEN** validation fails with `InvalidArgument` and no process or supervisor starts
