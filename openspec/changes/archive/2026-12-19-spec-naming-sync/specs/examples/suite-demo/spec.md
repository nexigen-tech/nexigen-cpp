# Spec Delta

## MODIFIED Requirements

### Requirement: Single configurable suite application executable

The project SHALL provide a self-contained executable `ex_suite_app` under `examples/suite/` with its own `main` and no test-harness dependency, that initializes `nexigen::app::TelemetryCore` through the command-line settings path. In its default worker mode it SHALL run a bounded workload and exit 0, and it SHALL be registered as a CTest smoke test named after the executable and labeled `examples`.

#### Scenario: Default worker mode runs to exit zero

- **WHEN** `ex_suite_app` is built and launched directly (or via CTest) with a valid settings directory and no failure-mode environment
- **THEN** it completes a bounded workload, writes its telemetry streams, and exits 0

#### Scenario: Self-contained and harness-free

- **WHEN** `ex_suite_app` is run outside any test execution_manager
- **THEN** it creates its own `TelemetryCore` from the supplied settings, requires no fixture or pre-existing file, and depends only on the public `nexigen` API

#### Scenario: Failure to initialize is visible

- **WHEN** the supplied settings cannot be loaded or the `TelemetryCore` fails to initialize
- **THEN** the executable reports the failure on the error stream and exits non-zero
