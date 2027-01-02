# Spec Delta

## MODIFIED Requirements

### Requirement: Coverage verdict is identical locally and in CI

Every coverage floor SHALL be read from the single `quality/ratchet.tsv` by the local target, `scripts/validate.sh` and CI; no floor literal SHALL be duplicated in build scripts or workflow files. The parity guard SHALL fail naming the gate, scope and duplicated value when a floor is repeated outside the ratchet.

#### Scenario: Local and CI agree

- **WHEN** the coverage target runs locally and in CI on the same revision
- **THEN** both read the same ratchet floors and reach the same verdict

#### Scenario: Duplicated floor is rejected

- **WHEN** a floor value is written in a build file or workflow in addition to the ratchet file
- **THEN** the parity guard exits non-zero and names the gate, scope and duplicated value
