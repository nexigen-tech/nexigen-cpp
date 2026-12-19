# Spec Delta

## MODIFIED Requirements

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 15 as measured by lizard. The overall average complexity for `src/exec/control/execution_manager.cpp` SHALL not increase.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `src/exec/control/execution_manager.cpp`
- **THEN** no function in the file exceeds complexity 15
