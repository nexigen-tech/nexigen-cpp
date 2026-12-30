# Spec Delta

## MODIFIED Requirements

### Requirement: Telemetry reaches the daemons

Both applications SHALL publish their logs, metric batches, and spans to the three daemons through the COM sinks (`ComLogger`, `ComMetricSink`, `ComTraceSink`) using the service names the daemons subscribe to. The shared trace id between generator and receiver SHALL be observable in the log daemon's output, because both applications log the per-sample trace id.

#### Scenario: Logs, metrics, and traces reach the daemons

- **WHEN** the daemons and both applications run together
- **THEN** the log daemon writes the applications' log records, the metrics daemon aggregates their metrics, and the trace daemon receives their spans

#### Scenario: Shared trace id is observable in the logs

- **WHEN** a full run completes
- **THEN** the log daemon's output contains the generator's publish record and the receiver's receive record carrying the same trace id
