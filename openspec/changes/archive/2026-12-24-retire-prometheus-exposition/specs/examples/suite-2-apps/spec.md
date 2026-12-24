# Spec Delta

## MODIFIED Requirements

### Requirement: Daemon configuration and debug level

The demonstration SHALL configure the three daemons through generated JSON configs: the log daemon with a `debug` storage level, the metrics daemon with JSON-lines history, and the trace daemon with a RAM flight-recorder ring, each with its service name matching the corresponding sink and its background affinity on cores 4-5. Logging everywhere SHALL be at `debug`.

#### Scenario: Daemons consume the applications' streams

- **WHEN** all three daemons start with the generated configs and both applications run
- **THEN** each daemon subscribes to its service and consumes the frames the matching sink publishes

#### Scenario: Debug level is applied throughout

- **WHEN** the suite, applications, and daemons run
- **THEN** debug-level records are emitted and stored rather than dropped by a higher threshold
