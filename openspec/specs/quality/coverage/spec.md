# quality/coverage Specification

## Purpose
Defines how nexigen measures line coverage across process boundaries, how the
coverage denominator and its declared exclusions are built, and how each scored
module's floor is enforced.

## Requirements

### Requirement: Coverage includes forked supervisors

The coverage build SHALL flush instrumentation counters from forked execution_manager
supervisor and application-setup processes before they terminate or replace
their image, so work performed in those children contributes to line coverage.

#### Scenario: Suite supervisor contributes coverage

- **WHEN** the coverage build runs a suite test that starts a detached suite supervisor
- **THEN** lines executed by the supervisor before it exits are reported as covered

#### Scenario: Application setup contributes coverage

- **WHEN** the coverage build starts an instance whose child process is launched with `exec`
- **THEN** lines executed between `fork` and `exec` are reported as covered

#### Scenario: Non-coverage builds are unaffected

- **WHEN** the project is built without coverage instrumentation
- **THEN** the flush helper compiles to an empty inline call and forks behave exactly as before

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

### Requirement: Hardware tool glue is scored separately from tools

The coverage report SHALL score hardware-dependent CAN tool entry points in a
dedicated `tools-hw` module and the remaining daemon and CLI tool sources in the
`tools` module. Each module SHALL have its own floor in the single quality
ratchet, so a hardware-only path that cannot execute in CI does not lower the
coverable tools target.

#### Scenario: Hardware glue is isolated

- **WHEN** the coverage target runs on a build that compiles the
  hardware-dependent tool entry points
- **THEN** those sources are reported in the `tools-hw` bucket and are absent
  from the `tools` bucket

#### Scenario: Coverable tools keep their own floor

- **WHEN** the coverage target runs after the full unit-test suite
- **THEN** the `tools` module reports coverage against its own floor,
  independent of the `tools-hw` floor

#### Scenario: A new bucket requires a ratchet row

- **WHEN** the `tools-hw` bucket is introduced
- **THEN** the ratchet contains a `coverage.module tools-hw` row and the gate
  fails when that row is absent

### Requirement: Tool entry-point tests contribute to coverage

The coverage target SHALL execute the deterministic daemon and CLI entry-point
tests — argument-help, hostile-configuration, required-spec, and safety-section
tests — so each tool's argument-parsing and configuration-validation code is
scored. Tests that require vendor hardware or heavy serialized resources SHALL
be excluded by a declared, versioned list rather than silently omitted.

#### Scenario: Daemon entry-point tests run under coverage

- **WHEN** the coverage target runs
- **THEN** the daemon argument-help, hostile-configuration, required-spec, and
  safety-section tests execute and their executed lines are reported as covered

#### Scenario: Hardware-only tests stay declared

- **WHEN** a tool test requires vendor hardware that CI lacks
- **THEN** it is excluded from the coverage run and named in the declared
  exclusion list with its reason

### Requirement: Coverage denominator is the built source set

The coverage denominator SHALL be the built product source set compiled under `include/`, `src/` and `tools/`. Test-only tool sources (a `tests/` path segment, or `*_test.cpp`/`*_tests.cpp`) SHALL be reported separately as test-only and excluded from scored module and aggregate ratios; any excluded product file SHALL be declared in `cmake/coverage-exclusions.tsv` with a reason. Every report SHALL print excluded and test-only file and line counts.

#### Scenario: An unexecuted file scores zero

- **WHEN** a compiled product source file executes no line during the test run
- **THEN** the report counts its lines in the denominator with zero covered and the module percentage reflects it

#### Scenario: Exclusion is visible

- **WHEN** the coverage report is produced with a declared product exclusion
- **THEN** the report prints the excluded file count and line count and the reason recorded in the exclusion table

#### Scenario: An undeclared exclusion is rejected

- **WHEN** a scored product file is absent from the report and absent from the exclusion table
- **THEN** the coverage target exits non-zero and names the file

#### Scenario: An unbuilt file is not scored

- **WHEN** a source file is not part of the built configuration
- **THEN** it is absent from both the numerator and the denominator and the report does not name it

#### Scenario: Tool-colocated tests are reported separately

- **WHEN** a compiled source under `tools/` is a test-only path or `*_test`/`*_tests` file
- **THEN** the report lists it in a separate test-only file and line count and excludes those lines from scored module and aggregate ratios, while product headers exercised by its test object still count

#### Scenario: Product floors remain product-only

- **WHEN** test-only sources change under `tools/` while product code is unchanged
- **THEN** module and aggregate coverage percentages and ratchet floors are evaluated on product lines only and the test-only lines neither raise nor lower a floor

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

The canonical COM coverage tier (`scripts/validate.sh --tier coverage-com` and the CI `coverage-com` job) SHALL configure `NEXIGEN_ENABLE_COVERAGE=ON`, `NEXIGEN_ENABLE_COM=ON`, all three `NEXIGEN_BUILD_*VIEW=ON` and all three `*_GUI=OFF`, SHALL run the `coverage` target, SHALL score each viewer as its own module bucket against its declared floor, and SHALL include their headless, transport and command-line contract tests. A viewer GUI layer excluded from scoring SHALL have that exclusion declared with the window requirement as its reason.

#### Scenario: Viewers are scored

- **WHEN** the canonical COM coverage tier runs
- **THEN** each of the three viewers reports its own coverage line against its declared floor

#### Scenario: Viewer tests run

- **WHEN** the canonical COM coverage tier runs
- **THEN** the headless, transport and command-line contract tests of every viewer execute

#### Scenario: Excluded GUI layer is declared

- **WHEN** a viewer GUI layer is excluded from scoring
- **THEN** the exclusion table names it with the window requirement as the reason and the report prints the excluded line count

#### Scenario: A viewer below its floor fails

- **WHEN** a viewer bucket reports less than its declared floor
- **THEN** the coverage target exits non-zero and names the viewer

### Requirement: Viewer-enabled COM coverage uses its own aggregate scope

Coverage configured with COM and all three headless viewers SHALL select the `com-viewers` aggregate scope and enforce its `coverage.total` row together with the viewer module floors. The non-viewer `-` and `com` aggregate scopes SHALL remain unchanged and enforced in their own configurations. A COM coverage configuration with only a subset of the three viewers SHALL fail configuration and name all three required viewer build options.

#### Scenario: Com-viewers aggregate floor is enforced

- **WHEN** `scripts/validate.sh --tier coverage-com` or the CI `coverage-com` job runs
- **THEN** the coverage target enforces the `coverage.total com-viewers` floor and fails when the viewer-enabled aggregate is below it

#### Scenario: Stock aggregate scopes are preserved

- **WHEN** the non-COM coverage tier or a COM coverage configuration with viewers disabled runs
- **THEN** aggregate enforcement still reads the `-` or `com` row respectively and its denominator excludes viewer sources

#### Scenario: Partial viewer coverage configuration fails clearly

- **WHEN** coverage is configured with COM and fewer than all three headless viewer builds enabled
- **THEN** configuration fails and names `NEXIGEN_BUILD_CANVIEW`, `NEXIGEN_BUILD_LOGVIEW` and `NEXIGEN_BUILD_VIDEOVIEW`
