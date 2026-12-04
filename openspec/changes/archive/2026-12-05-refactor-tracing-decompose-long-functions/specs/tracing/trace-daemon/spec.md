# Spec Delta

## ADDED Requirements

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 12 as measured by lizard over `include/nexigen/tracing/detail/trace_dump.hpp`.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `include/nexigen/tracing/detail/trace_dump.hpp`
- **THEN** no function in the file exceeds complexity 12
