# Spec Delta

## ADDED Requirements

### Requirement: Named video stream services

A video producer SHALL publish each named stream on its own service
`Nexigen/<run_id>/Video/<stream_name>`, and SHALL carry the same `stream_name` in
the stream configuration descriptor it announces on the schema channel. The name
SHALL be a valid `safe_id` (`[A-Za-z0-9._-]`, non-empty, no `..`, bounded) so it
embeds in the service name without ambiguity.

#### Scenario: Each stream uses its own service
- **WHEN** a producer publishes streams `up_right_front_cam` and `rear`
- **THEN** it uses `Nexigen/<run_id>/Video/up_right_front_cam` and `Nexigen/<run_id>/Video/rear`

#### Scenario: The descriptor carries the name
- **WHEN** a producer announces a stream configuration
- **THEN** the announced descriptor names the same `stream_name` as its service

#### Scenario: Invalid name is rejected
- **WHEN** a producer attempts a stream name containing `/` or `..`
- **THEN** service creation fails with an invalid-argument error
