# Spec Delta

## MODIFIED Requirements

### Requirement: Capabilities are bound to tests and scenario binding ratchets

A generated matrix SHALL map every capability to an existing test identifier and fail on unmapped capabilities or dangling tests. Every capability SHALL carry one risk tier and shrink-only floor in `quality/traceability-risk.tsv`: `critical`, `standard` or `low`. Scenario binding SHALL be reported globally, per module and per tier; critical capabilities target 100 %, standard and low capabilities have no 100 % target. Duplicate Scenario headings SHALL fail naming capability, heading and count.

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

#### Scenario: Critical capability misses a scenario

- **WHEN** a critical capability has an unbound scenario at or after its target date
- **THEN** the scenario-map gate exits non-zero naming the capability, bound share and unbound count

#### Scenario: Per-module staged floor falls

- **WHEN** a module's bound scenario share falls below its traceability.scenario row
- **THEN** the gate exits non-zero naming the module, measured share and floor

#### Scenario: Duplicate scenario heading fails

- **WHEN** a capability spec contains two `Scenario:` headings with the same title
- **THEN** the scenario-map gate exits non-zero naming the capability, heading and occurrence count

#### Scenario: Missing risk tier fails

- **WHEN** a capability spec has no row in `quality/traceability-risk.tsv`
- **THEN** the scenario-map gate exits non-zero naming the capability

#### Scenario: Unknown risk tier fails

- **WHEN** a risk row names a tier outside `critical`, `standard` or `low`
- **THEN** the scenario-map gate exits non-zero naming the capability and tier

#### Scenario: Stale risk row fails

- **WHEN** a risk row names a capability absent from the capability specs
- **THEN** the scenario-map gate exits non-zero naming the capability

#### Scenario: Per-capability floor falls

- **WHEN** a capability's bound scenario share falls below its registered floor
- **THEN** the scenario-map gate exits non-zero naming the capability, measured share and floor

#### Scenario: Dated target is missed

- **WHEN** a tier target with a target date has passed while the measured share is below the target
- **THEN** the scenario-map gate exits non-zero naming the scope, measured share, target and date

#### Scenario: Standard or low tier cannot target 100%

- **WHEN** a `tier:standard` or `tier:low` ratchet row carries a 100 % target
- **THEN** the scenario-map gate exits non-zero naming the tier and target
