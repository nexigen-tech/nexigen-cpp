# Spec Delta

## ADDED Requirements

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 12 as measured by lizard over `src/tracing/sink_format.cpp`.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `src/tracing/sink_format.cpp`
- **THEN** no function in the file exceeds complexity 12
