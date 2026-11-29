# Spec Delta

## MODIFIED Requirements

### Requirement: LogDaemon configuration

`LogDaemonConfig` SHALL carry the service name to subscribe to, the output log
directory, file size and archive limits, the minimum storage log level, the
batch flush interval, and the background worker thread affinity. The config
SHALL be parsed through a status-returning entry point that rejects a malformed
document and names the offending field; a malformed known field SHALL fail
startup with a visible diagnostic instead of running with defaults. Semantic
invalid values SHALL be rejected at startup.

#### Scenario: Config loads from file

- **WHEN** a valid config file is parsed
- **THEN** the daemon opens the subscription, creates the output directory if
  needed, and starts processing

#### Scenario: Invalid config is rejected

- **WHEN** the service name is empty, or the log directory is not an absolute path
- **THEN** the daemon exits with a visible error before creating any thread or
  subscriber

#### Scenario: Malformed field names the offending field

- **WHEN** a known field has a wrong type, an unknown storage level, a malformed
  CPU array or a malformed main thread spec
- **THEN** the daemon exits non-zero before creating any thread or subscriber and
  stderr names the field and the problem
