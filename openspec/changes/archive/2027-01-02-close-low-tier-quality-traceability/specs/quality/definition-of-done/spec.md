# Spec Delta

## ADDED Requirements

### Requirement: Low-tier quality residual binding is complete

After the quality low-tier closure, all 20 quality capabilities carrying residual scenarios at baseline SHALL remain fully bound at floor `100.0`, with current risk reasons naming ADR 0147 and `tier:low` below 100 % target in this wave. The 22 new guardrail scenarios SHALL be bound, global and `tier:low` floors SHALL equal truncated measured shares, and residual regression SHALL fail closed without lowering floors.

#### Scenario: Quality low-tier closure remains bound and records floors

- **WHEN** the risk registry, scenario map and ratchet rows are inspected after archive
- **THEN** all 20 baseline quality low-tier capabilities have floor `100.0` with all 371 baseline residual scenarios bound and quality low-tier at 436/436 = 100.00 %, the 22 guardrail scenarios are bound, global floor is 91.51 and low floor/target is 53.99/53.99 below 100 %, and critical remains `100.0/100.0/2027-12-31`

#### Scenario: Quality low-tier regression fails closed without lowering floors

- **WHEN** any of the 20 quality capabilities loses a bound annotation or floor, a guardrail scenario becomes unbound, or `tier:low` declares target `100.0`
- **THEN** the scenario-map, risk or ratchet gate exits non-zero naming the capability and affected scope, and no silent floor lowering or low-target exception is accepted

## MODIFIED Requirements

### Requirement: Local and CI verdicts agree

Every gate SHALL use the single machine-readable ratchet/configuration source so local and CI verdicts agree. No threshold SHALL be duplicated in local build files and CI; a parity/duplicate guard SHALL fail naming the gate and value when drift is introduced.

#### Scenario: Parity holds

- **WHEN** the shared runner is executed on a clean tree
- **THEN** it reaches the same verdict as CI for every gate through the shared configuration and runner wiring

#### Scenario: Drift is rejected

- **WHEN** a threshold in local configuration differs from or duplicates the CI configuration
- **THEN** the parity guard exits non-zero and names the gate and value

### Requirement: Flaky tests are quarantined, not retried

No gate SHALL retry a failing test to obtain a pass. A test observed failing intermittently SHALL be listed in a quarantine file with an owner and a deadline, and the measured flake rate SHALL stay at or below the `flake.rate` ceiling recorded in the quality ratchet.

#### Scenario: Retry masking is rejected

- **WHEN** a gate command contains a repeat-until-pass retry
- **THEN** the gate check exits non-zero

#### Scenario: Expired quarantine is rejected

- **WHEN** a quarantined test is past its deadline
- **THEN** the gate exits non-zero and names the test and its owner

#### Scenario: Flake-rate ceiling

- **WHEN** the measured flake rate exceeds the `flake.rate` ceiling
- **THEN** the gate exits non-zero; a rate equal to the ceiling passes

### Requirement: Capabilities are bound to tests and scenario binding ratchets

Generated matrix SHALL map every capability to an existing test and fail on unmapped or dangling tests. Each capability SHALL carry one risk tier and shrink-only floor in `quality/traceability-risk.tsv`. Binding SHALL be reported globally, per module and per tier. Critical targets 100 %; incomplete standard and low reject 100 %, while a fully bound closed standard tier may record it (ADR 0146). Duplicate Scenario headings SHALL fail.

#### Scenario: Unmapped capability fails

- **WHEN** a maintained capability has no test identifier
- **THEN** the gate exits non-zero and names the capability

#### Scenario: Dangling test identifier fails

- **WHEN** a binding names a test that is absent from the registered test list
- **THEN** the gate exits non-zero and names the capability and the test

#### Scenario: Scenario share falls

- **WHEN** the bound share of scenarios is lower than the recorded floor
- **THEN** the gate exits non-zero and reports both values

#### Scenario: Declared target is reached

- **WHEN** every scenario carries a binding
- **THEN** the gate exits zero and every capability records its full bound share in the scenario map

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

- **WHEN** an incomplete `tier:standard` or any `tier:low` ratchet row carries a 100 % target
- **THEN** the scenario-map gate exits non-zero naming the tier and target, while a genuinely closed `tier:standard` with every capability fully bound at floor 100.0 may record target 100 % and pass

### Requirement: COM builds use one documented RTTI mode and production code stays RTTI-free

RTTI SHALL follow the build mode: COM-free uses `-fno-exceptions -fno-rtti`; COM-enabled uses `-fno-exceptions -frtti` for every project TU via shared options, with no divergent override. Production sources in `include/`, `src/`, `tools/`, `examples/` and `benchmarks/` SHALL not use `dynamic_cast`, `typeid`, `<typeinfo>` or `std::type_info`; the gate names violations; tests opt in only for ABI pins.

#### Scenario: COM-free build enforces no RTTI

- **WHEN** a COM-free tree (`NEXIGEN_ENABLE_COM=OFF`) is configured
- **THEN** every project compile command carries `-fno-rtti` and none carries `-frtti`

#### Scenario: COM build uses one RTTI mode

- **WHEN** a COM-enabled tree (`NEXIGEN_ENABLE_COM=ON`) is configured
- **THEN** every project compile command carries `-frtti` and none carries `-fno-rtti`, while `-fno-exceptions` remains applied in both modes; the exception-enabled MCAP adapter mirrors the build mode

#### Scenario: Production code cannot use RTTI constructs

- **WHEN** a production source under `include/`, `src/`, `tools/`, `examples/` or `benchmarks/` contains `typeid`, `dynamic_cast`, `<typeinfo>` or `std::type_info` without an explicit opt-out
- **THEN** the RTTI policy gate exits non-zero and names the path and line

#### Scenario: Tests may opt in only for ABI pins

- **WHEN** a test source requires `typeid` for an iceoryx2 ABI pin or negative compile probe
- **THEN** the production-source gate does not scan tests and the test inherits the build-mode flag without a local target/source RTTI override

#### Scenario: Documentation and OpenSpec agree with the build

- **WHEN** `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview*.md`, `docs/agents/architecture-rules.md`, `README.md`, `docs/agents/quality-gates.md`, ADR 0048 and `openspec/config.yaml` are inspected
- **THEN** they consistently state COM-free `-fno-rtti`, COM-enabled `-frtti` for every TU with the iceoryx2/ABI reason, and the production-code prohibition
