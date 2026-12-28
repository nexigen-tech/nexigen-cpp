# Spec Delta

## REMOVED Requirements

### Requirement: ExecutionManager and hub coverage gates

**Reason**: The `hub` module and its coverage gate are retired; keeping the `hub`
scenario would require a module that no longer exists. The same ratchet rules
continue to cover `exec` and every remaining scored module.

**Migration**: Use the replacement requirement "ExecutionManager coverage gate";
remove `coverage.module hub` from `quality/ratchet.tsv` under ADR 0133 and keep
all remaining module floors unchanged.

## ADDED Requirements

### Requirement: ExecutionManager coverage gate

Every library module SHALL be scored by line coverage separately, and its floor
SHALL come from the single ratchet file rather than from prose or from a build
constant. The coverage target SHALL exit non-zero when any scored module falls
below its declared floor. A floor SHALL NOT decrease unless an accepted ADR
names the gate and records the measured value. The `exec` (Execution Manager)
module SHALL be subject to this same rule as every other scored module.

#### Scenario: ExecutionManager stays above the gate

- **WHEN** the coverage target runs after the full unit-test suite
- **THEN** the execution_manager module reports at least its declared floor

#### Scenario: Coverage gate fails a regression

- **WHEN** module coverage falls below the configured gate
- **THEN** the coverage target exits non-zero

#### Scenario: A lowered floor without an ADR is rejected

- **WHEN** a module floor is lower than the previous declaration and no accepted ADR names that gate
- **THEN** the ratchet check exits non-zero and names the module, the old value and the new value

#### Scenario: A recorded decision permits the new floor

- **WHEN** an accepted ADR names the gate and records the measured value and the target date
- **THEN** the ratchet check accepts the new floor
