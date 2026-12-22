# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: Supervision is enabled by the environment`
- TO: `### Requirement: Supervision is enabled by snapshot function group or environment`

## MODIFIED Requirements

### Requirement: Supervision is enabled by snapshot function group or environment

`Application` SHALL enable supervision when the loaded settings carry a
non-empty `supervision.function_group` or when `NEXIGEN_FUNCTION_GROUP` is
non-empty. The snapshot `function_group` SHALL take precedence over the
environment value. When both are empty, `Application` SHALL construct no
supervision handles and SHALL behave as an unsupervised runtime.

#### Scenario: Unsupervised application builds no handles

- **WHEN** `Application::create` runs with no snapshot `function_group` and no `NEXIGEN_FUNCTION_GROUP` value
- **THEN** no PHM, SM, or EM client handle is created and the application behaves exactly like an unsupervised runtime

#### Scenario: Suite-launched application enables supervision

- **WHEN** `Application::create` runs with a snapshot whose `supervision.json` carries a non-empty `function_group`, or with a non-empty `NEXIGEN_FUNCTION_GROUP`
- **THEN** supervision is enabled and the PHM, SM, and EM handles are constructed

#### Scenario: Snapshot function group wins over the environment

- **WHEN** the snapshot names Function Group `Vehicle` and `NEXIGEN_FUNCTION_GROUP` names `Diagnostics`
- **THEN** the supervision channels derive from `Vehicle`
