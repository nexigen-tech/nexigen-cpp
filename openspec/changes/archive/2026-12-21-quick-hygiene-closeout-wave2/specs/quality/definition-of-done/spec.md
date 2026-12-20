# Spec Delta

## MODIFIED Requirements

### Requirement: Capabilities are bound to tests and scenario binding ratchets

A generated matrix SHALL map every maintained capability to at least one existing test identifier and fail on an unmapped capability or dangling test. Scenario binding SHALL be reported globally and per staged module as shares that may only rise, with floors and 100 % targets in the quality ratchet; a module share below its floor SHALL fail naming the module, share and floor. Scenario headings SHALL be unique within each capability; a duplicate `Scenario:` heading SHALL fail the scenario-map gate naming the capability, heading and occurrence count.

#### Scenario: Unmapped capability fails

- **WHEN** a maintained capability has no test identifier
- **THEN** the gate exits non-zero and names the capability

#### Scenario: Dangling test identifier fails

- **WHEN** a binding names a test that is absent from the registered test list
- **THEN** the gate exits non-zero and names the capability and the test

#### Scenario: Scenario share falls

- **WHEN** the bound share of scenarios is lower than the previous measurement
- **THEN** the gate exits non-zero and reports both values

#### Scenario: Declared target is reached

- **WHEN** every scenario carries a binding
- **THEN** the gate exits zero and reports the share per capability

#### Scenario: Per-module staged floor falls

- **WHEN** a module's bound scenario share falls below its traceability.scenario row
- **THEN** the gate exits non-zero naming the module, measured share and floor

#### Scenario: Duplicate scenario heading fails

- **WHEN** a capability spec contains two `Scenario:` headings with the same title
- **THEN** the scenario-map gate exits non-zero naming the capability, heading and occurrence count
