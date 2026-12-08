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

The coverage report SHALL score execution_manager and hub module line coverage separately,
and each module SHALL remain at or above the floor recorded for it in the single
quality ratchet (`quality/ratchet.tsv`). Lowering a floor SHALL require an
accepted ADR that names the gate.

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
