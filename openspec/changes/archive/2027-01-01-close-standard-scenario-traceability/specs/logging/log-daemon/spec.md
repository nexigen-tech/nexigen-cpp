# Spec Delta

## MODIFIED Requirements

### Requirement: LogDaemon diagnostics

The `nexigen-logd` executable SHALL report its subscription service and active output directory in a cold-path startup line, and report the terminal storage-error and skipped-line counters in its stop summary. It does not expose a `LogDaemon` value type, free helper or formatter.

#### Scenario: Daemon renders its state

- **WHEN** `nexigen-logd` starts and later stops through its graceful SIGTERM path
- **THEN** the startup line names the service and the output directory and the stop summary reports the storage-error and skipped-line counters
