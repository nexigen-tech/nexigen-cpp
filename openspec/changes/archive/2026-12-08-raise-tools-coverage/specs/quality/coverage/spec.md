# Spec Delta

## ADDED Requirements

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
