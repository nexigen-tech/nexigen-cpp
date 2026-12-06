# Spec Delta

## ADDED Requirements

### Requirement: Session manifest records the run identity

The session manifest SHALL carry the `run_id` the session was recorded under (empty when the collector was not run-scoped). The value SHALL be written to `session.json` and SHALL round-trip through the manifest's JSON serialization, so a copied session names its own run without the recorder configuration.

#### Scenario: session names its run

- **WHEN** a session is recorded with `run_id` `run-42`
- **THEN** its `session.json` carries `run_id` equal to `run-42`

#### Scenario: unscoped session has an empty run_id

- **WHEN** a session is recorded without a `run_id`
- **THEN** its `session.json` carries an empty `run_id` and the session is still valid

#### Scenario: run_id round-trips

- **WHEN** a manifest with a `run_id` is serialized and parsed back
- **THEN** the parsed `run_id` equals the original
