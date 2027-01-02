# quality/standard-residual-traceability Specification

## Purpose

Closes the remaining 14 partially bound standard capabilities by binding all
250 residual scenarios with an assertion-level semantic audit, and permits a
genuinely closed standard tier to record target 100 % without weakening
partial-tier guards.

## Requirements

### Requirement: All remaining standard residual scenarios are fully bound after closure

After closure every standard-tier capability that was only partially bound at
baseline (14 capabilities, 250 scenarios) SHALL bind every remaining spec
scenario through assertion-level `@scenario` annotations, so
`quality/scenario-map.tsv` holds each scenario exactly once, each of those 14
capability rows records floor `100.0`, and `tier:standard` reaches `100.00 %`
with zero unbound standard scenarios.

#### Scenario: All fourteen residual standard capabilities bind every scenario

- **WHEN** the closure check computes the baseline residual standard inventory from specs, the risk registry and the scenario map
- **THEN** all 14 capabilities have `bound == total` (250/250), floor `100.0`, zero unbound scenarios, and `tier:standard` reports `100.00 %` with every standard capability fully bound at floor `100.0`

#### Scenario: Baseline residual inventory is completely closed

- **WHEN** the 14 baseline residual standard capability paths are inspected after archive
- **THEN** each capability has floor `100.0` and no baseline residual standard capability remains partially bound

#### Scenario: Duplicate or unresolved residual annotation fails

- **WHEN** a residual standard scenario annotation is unresolved, ambiguous, duplicate or names an absent scenario
- **THEN** `cmake/gen_scenario_map.py --check` and the closure fixture exit non-zero naming the capability, scenario and offending source/line

#### Scenario: Unbound residual scenario regression fails the ratchet

- **WHEN** a bound residual standard scenario loses its annotation or a new scenario is added without a binding
- **THEN** the scenario-map and floor gates exit non-zero naming the capability, measured share and affected floor scope

### Requirement: Semantic audit and existing-test-first preserve spec truth and integrity

Each residual standard scenario SHALL be audited against its WHEN/THEN and the
assertion that verifies it before binding. Existing tests are annotated first;
focused tests are added only for uncovered behavior; pre-existing assertions,
checks, skips, order, CTest metadata and CLI handling SHALL stay intact;
drifted specs SHALL be corrected via explicit reviewed deltas with matching
tests.

#### Scenario: Assertion-level audit precedes binding

- **WHEN** all 250 residual scenarios are audited against their registered test owners
- **THEN** every annotation sits beside an assertion exercising its WHEN/THEN, ADR 0146 records the per-capability existing-test versus focused-test disposition and any spec drift, and no scenario is bound without evidence

#### Scenario: Uncovered scenarios receive focused tests

- **WHEN** a residual standard scenario has no existing assertion covering its WHEN/THEN behavior
- **THEN** a focused test with real assertions is added to an existing test executable/source where possible, annotated with the scenario, and listed in the ADR 0146 closure audit

#### Scenario: Test assertions and CTest configuration stay intact

- **WHEN** baseline and post-change test sources and CMake files are compared
- **THEN** every pre-existing assertion/check, skip policy, test order, CTest name, command, timeout, label and CLI behavior is preserved; only additive tests, annotations and supporting includes are allowed

#### Scenario: Drifted standard specs are corrected explicitly

- **WHEN** a residual scenario's spec text disagrees with long-settled behavior
- **THEN** an explicit MODIFIED OpenSpec delta with rationale and matching tests records the correction, and no requirement or scenario is deleted or renamed solely to reach 100 %

### Requirement: Closed standard tier may record target 100 percent

`cmake/gen_scenario_map.py` SHALL accept `tier:standard` target `100.0` only
when the standard tier is closed: its floor is `100.0`, every standard
capability has `bound == total` and floor `100.0`, and measured share is
`100.00 %`. An incomplete standard tier and `tier:low` SHALL still reject
target `100.0`; `tier:critical` SHALL keep floor/target `100.0` dated
`2027-12-31`.

#### Scenario: Closed standard tier accepts target 100

- **WHEN** every standard capability has `bound == total` and floor `100.0`, measured share is `100.00 %`, and the `tier:standard` ratchet row records floor and target `100.0`
- **THEN** `cmake/gen_scenario_map.py --check` accepts the row and reports the closed standard tier without error

#### Scenario: Incomplete standard tier rejects target 100

- **WHEN** any standard scenario is unbound or any standard capability floor is below `100.0` and `tier:standard` declares target `100.0`
- **THEN** the scenario-map gate rejects the row naming the incomplete standard tier and target rule

#### Scenario: Low tier still rejects target 100

- **WHEN** `tier:low` declares target `100.0` at any measured share
- **THEN** the scenario-map gate rejects it with `tier:low target must be below 100.00%` and leaves the low-tier floor-only policy unchanged

#### Scenario: Update-floors records closed standard target without disturbing critical

- **WHEN** `cmake/gen_scenario_map.py --root . --update-floors` runs on a closed standard tree
- **THEN** `tier:standard` records floor and target `100.0`, `tier:critical` keeps floor/target `100.0` dated `2027-12-31`, `tier:low` keeps target below `100.0`, and a second run reports zero changes

### Requirement: Residual standard floors and risk reasons are ratcheted

After closure `quality/traceability-risk.tsv` SHALL record floor `100.0` for
each of the 14 baseline residual standard capabilities with a current
`N/N scenarios bound` reason, and `quality/ratchet.tsv` SHALL raise global,
module, tier and per-capability floors to truncated measured shares without
lowering any floor; the new residual guardrail capability SHALL bind at floor
`100.0`.

#### Scenario: Residual capability floors and reasons are current

- **WHEN** the risk rows for the 14 baseline residual standard capabilities are inspected
- **THEN** each has floor `100.0` and a reason reporting the current `N/N` bound share and referencing ADR 0146

#### Scenario: Closed standard tier and global/module floors record closure

- **WHEN** the `traceability.scenario` rows in `quality/ratchet.tsv` are inspected after archive
- **THEN** global, module, `tier:standard` and per-capability floors equal their truncated measured shares, `tier:standard` records floor/target `100.0` under the closed rule, `tier:low` stays below `100 %`, and the critical floor/target/date remain `100.0 / 100.0 / 2027-12-31`

#### Scenario: No existing floor is lowered

- **WHEN** `check_ratchet.py` compares pre-change baseline and post-archive floor rows
- **THEN** every changed floor is raised or unchanged, and no ADR override lowers a standard, low or critical floor

#### Scenario: Update-floors is idempotent on the closed residual state

- **WHEN** `cmake/gen_scenario_map.py --root . --update-floors` runs twice after closure
- **THEN** the first run raises stale floors and the second reports zero changes without modifying registries

### Requirement: Closure evidence, fixtures, ADR and documentation prove the result

`tests/quality/standard_residual_traceability_test.py` SHALL carry 22
`@scenario` annotations, register in both Python CTest branches, and prove
repository residual closure, closed-target allow/reject rules, semantic
evidence and fail-closed fixtures; existing scenario-map, risk, floor,
soundness and docs self-tests SHALL cover the closed-standard rule; ADR 0146
SHALL record closure.

#### Scenario: Closure fixture checks the repository state

- **WHEN** `tests/quality/standard_residual_traceability_test.py` runs against the repository
- **THEN** it verifies 14/14 baseline residual standard capabilities at 100 % (250 scenarios), standard at `100.00 %`, the global/module/tier floors, the 22 new guardrail scenarios bound, current risk reasons, and the closed-standard target state

#### Scenario: Closed-target and policy fixtures reject invalid cases

- **WHEN** temporary fixture trees contain an incomplete standard tier targeting 100 %, a low tier targeting 100 %, duplicate/unresolved residual annotations, or stale/lowered floors
- **THEN** the real gates exit non-zero with capability/scope diagnostics and read-only behavior, while valid closed-standard and fully bound standard fixtures pass

#### Scenario: Existing scenario-map and risk self-tests cover the closed-standard rule

- **WHEN** `cmake/gen_scenario_map.py --self-test` and the traceability risk, floor-ratchet, soundness and quality-gates docs tests run
- **THEN** all pass with fixtures covering closed-standard target acceptance, incomplete-standard rejection, low-target rejection and idempotent updates

#### Scenario: ADR, docs and quality summary record closure

- **WHEN** ADR 0146, the capability deltas, `docs/agents/quality-gates.md`, the generated quality summary, `CHANGELOG.md` and risk reasons are inspected
- **THEN** they record the 14-capability/250-scenario closure, semantic audit and spec-drift dispositions, the closed-standard target decision, gate commands and rejected alternatives, and the generated summary is refreshed with `check_quality_gates_docs.py --write`
