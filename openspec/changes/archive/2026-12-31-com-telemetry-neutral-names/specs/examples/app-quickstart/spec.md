# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: Quickstart activity is recordable through iceoryx2`
- TO: `### Requirement: Quickstart activity is recordable through COM`

## MODIFIED Requirements

### Requirement: Quickstart activity is recordable through COM

The example SHALL publish its logs, metrics, and spans through `ComPolicy`, and its input and
output events SHALL carry the application `app_id`. When `nexigen-recd` subscribes to the configured
services, the session SHALL contain the example's telemetry and event records under that identity.

#### Scenario: Recorder sees both telemetry and events

- **WHEN** `nexigen-recd` records the example's log, metric, trace, input, and output services
- **THEN** the session contains records attributed to the example `app_id`, including the event payloads

#### Scenario: Input drives the output

- **WHEN** a signal arrives on the input service
- **THEN** the example prints or publishes the transformed value and increments its processed counter
