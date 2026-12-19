# Spec Delta

## MODIFIED Requirements

### Requirement: Two self-contained application executables

The project SHALL provide `ex_generator` and `ex_receiver` under `examples/integration/suite_2_apps/`, each with its own `main`, no test-harness dependency, and each registered as a CTest smoke test named after the executable and labeled `examples`. In their default bounded mode each SHALL run a short workload and exit 0 without requiring a peer, a daemon, or a manifest.

#### Scenario: Default bounded mode exits zero

- **WHEN** `ex_generator` or `ex_receiver` is built and launched directly (or via CTest) with a valid settings directory
- **THEN** it completes a bounded workload, writes its telemetry, and exits 0

#### Scenario: Self-contained and harness-free

- **WHEN** either executable runs outside any suite or daemon
- **THEN** it creates its own `TelemetryCore` from the supplied settings and depends only on the public `nexigen` API
