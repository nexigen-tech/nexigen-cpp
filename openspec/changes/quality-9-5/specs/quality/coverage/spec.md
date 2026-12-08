# Spec Delta

## MODIFIED Requirements

### Requirement: ExecutionManager and hub coverage gates

Every library module SHALL be scored by line coverage separately, and its floor
SHALL come from the single ratchet file rather than from prose or from a build
constant. The coverage target SHALL exit non-zero when any scored module falls
below its declared floor. A floor SHALL NOT decrease unless an accepted ADR
names the gate and records the measured value. The `exec` (Execution Manager)
and `hub` modules SHALL be subject to this same rule as every other scored
module.

#### Scenario: ExecutionManager stays above the gate

- **WHEN** the coverage target runs after the full unit-test suite
- **THEN** the execution_manager module reports at least its declared floor

#### Scenario: Hub stays above the gate

- **WHEN** the coverage target runs after the full unit-test suite
- **THEN** the hub module reports at least its declared floor

#### Scenario: Coverage gate fails a regression

- **WHEN** module coverage falls below the configured gate
- **THEN** the coverage target exits non-zero

#### Scenario: A lowered floor without an ADR is rejected

- **WHEN** a module floor is lower than the previous declaration and no accepted ADR names that gate
- **THEN** the ratchet check exits non-zero and names the module, the old value and the new value

#### Scenario: A recorded decision permits the new floor

- **WHEN** an accepted ADR names the gate and records the measured value and the target date
- **THEN** the ratchet check accepts the new floor

## ADDED Requirements

### Requirement: Coverage denominator is the built source set

The coverage denominator SHALL be the set of sources the built configuration
compiles under `include/`, `src/` and `tools/`. A compiled file that produced no
executed line SHALL score 0 % instead of dropping out of the report. Any file
excluded from scoring SHALL be declared in one versioned exclusion table with a
reason, and every report SHALL print the excluded file count and line count.

#### Scenario: An unexecuted file scores zero

- **WHEN** a compiled source file executes no line during the test run
- **THEN** the report counts its lines in the denominator with zero covered and the module percentage reflects it

#### Scenario: Exclusion is visible

- **WHEN** the coverage report is produced with a declared exclusion
- **THEN** the report prints the excluded file count and line count and the reason recorded in the exclusion table

#### Scenario: An undeclared exclusion is rejected

- **WHEN** a scored file is absent from the report and absent from the exclusion table
- **THEN** the coverage target exits non-zero and names the file

#### Scenario: An unbuilt file is not scored

- **WHEN** a source file is not part of the built configuration
- **THEN** it is absent from both the numerator and the denominator and the report does not name it

### Requirement: Coverage verdict is identical locally and in CI

Every coverage floor SHALL be read from the same ratchet file by the local target
and by CI. A floor value repeated in a build script, a workflow file or a spec
SHALL fail the parity check, which SHALL name the gate and both values.

#### Scenario: Local and CI agree

- **WHEN** the coverage target runs locally and in CI on the same revision
- **THEN** both read the same floors and reach the same verdict

#### Scenario: Duplicated floor is rejected

- **WHEN** a floor value is written in a build file or workflow in addition to the ratchet file
- **THEN** the parity check exits non-zero and names the gate and both values

### Requirement: Aggregate and branch coverage are gated

The coverage run SHALL report aggregate line coverage and branch coverage. The
aggregate floor and the branch floors of the `core`, `chrono` and `com` modules
SHALL come from the ratchet file, and the gate SHALL exit non-zero when aggregate
or branch coverage falls below its declared floor.

#### Scenario: Aggregate below its floor fails

- **WHEN** aggregate line coverage is below the declared aggregate floor
- **THEN** the coverage target exits non-zero and reports both values

#### Scenario: Branch coverage below its floor fails

- **WHEN** a module's branch coverage is below its declared branch floor
- **THEN** the coverage target exits non-zero and names the module and both values

#### Scenario: Branch data is unavailable

- **WHEN** the coverage run produces no branch data for a module with a declared branch floor
- **THEN** the target exits non-zero instead of treating the module as passing

### Requirement: Realtime viewer tooling is measured

The coverage run SHALL build the three realtime viewer tools with their GUI
layers disabled, SHALL score each viewer as its own module bucket, and SHALL
include their headless and transport tests. A viewer GUI layer excluded from
scoring SHALL have that exclusion declared with the window requirement as its
reason.

#### Scenario: Viewers are scored

- **WHEN** the coverage target runs
- **THEN** each of the three viewers reports its own coverage line against its declared floor

#### Scenario: Viewer tests run

- **WHEN** the coverage target runs
- **THEN** the headless, transport and command-line contract tests of every viewer execute

#### Scenario: Excluded GUI layer is declared

- **WHEN** a viewer GUI layer is excluded from scoring
- **THEN** the exclusion table names it with the window requirement as the reason and the report prints the excluded line count

#### Scenario: A viewer below its floor fails

- **WHEN** a viewer bucket reports less than its declared floor
- **THEN** the coverage target exits non-zero and names the viewer
