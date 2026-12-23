# Spec Delta

## MODIFIED Requirements

### Requirement: Declarative health manifest

The daemon SHALL load a JSON manifest describing each supervised process, its checkpoint service identifier, Alive window and margins, Logical transition graph, Deadline pairs, failure tolerance, safety-critical flag, and recovery rules. The EM lifecycle channel SHALL be the standard `Nexigen/<run_id>/PHM/ExecutionState` service and SHALL NOT require a new manifest field; suite-mode checkpoint services SHALL lie inside `Nexigen/<run_id>/...` or validation SHALL fail with `InvalidArgument`.

#### Scenario: Manifest configures supervision

- **WHEN** a manifest names a process with its checkpoints, graph, deadlines, and recovery rules
- **THEN** the daemon supervises exactly that process according to those rules

#### Scenario: Process entry carries its supervision parameters

- **WHEN** a manifest entry declares a checkpoint service and Alive/Logical/Deadline parameters
- **THEN** the daemon loads them and supervises the process

#### Scenario: Lifecycle channel needs no new field

- **WHEN** a process entry has no lifecycle-specific field and the daemon runs in a `run-42` suite
- **THEN** the daemon receives its EM lifecycle events on `Nexigen/run-42/PHM/ExecutionState`

#### Scenario: Out-of-scope checkpoint service is rejected

- **WHEN** a `run-42` suite loads a PHM manifest with a checkpoint `service_name` `Nexigen/PHM/camera` or `Nexigen/run-7/PHM/camera`
- **THEN** manifest validation fails with `InvalidArgument` and no supervision starts

#### Scenario: Standalone explicit checkpoint service remains allowed

- **WHEN** `nexigen-phmd` runs without a suite run id and its manifest declares explicit unscoped checkpoint service names
- **THEN** the manifest is accepted for standalone operation
