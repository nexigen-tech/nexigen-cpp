# Spec Delta

## ADDED Requirements

### Requirement: Platform infrastructure executables are COM-only

The executable targets `nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, and `nexigen-phmd` SHALL be defined and built only when `NEXIGEN_ENABLE_COM=ON`. With `NEXIGEN_ENABLE_COM=OFF` the configuration SHALL omit those targets and their COM-dependent tests/tools rather than providing fallback executables; COM-free library targets and the remaining COM-free cells SHALL keep building as before.

#### Scenario: COM-free configure omits infrastructure executables

- **WHEN** the project is configured with `NEXIGEN_ENABLE_COM=OFF` and tools enabled
- **THEN** none of the five infrastructure executable targets is defined or built and no configuration error is raised for their absence

#### Scenario: COM-enabled configure builds all five

- **WHEN** the project is configured with `NEXIGEN_ENABLE_COM=ON` and tools enabled
- **THEN** `nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, and `nexigen-phmd` are all built and their smoke/CLI tests are registered

#### Scenario: Com-free libraries remain buildable

- **WHEN** the COM-free configuration builds its test matrix
- **THEN** the library targets still build and pass and only the infrastructure executable targets/tests are excluded

#### Scenario: Global COM-free matrix removal stays separate

- **WHEN** this change is applied
- **THEN** the global COM-free library cells in `quality/test-matrix.tsv` remain unless changed by a separate decision
