# quality/critical-scenario-traceability Specification

## Purpose

Closes critical scenario traceability to 100 % by binding every critical
scenario to a real test, locking the critical-tier risk policy permanently and
preventing critical prose/spec traceability from regressing.

## Requirements

### Requirement: All critical scenarios are fully bound after closure

After closure every `critical` capability in `quality/traceability-risk.tsv`
SHALL bind 100 % of its spec scenarios through `@scenario` annotations to real
tests, so `tier:critical` measured share is 100.00 % (2 699 / 2 699),
`quality/scenario-map.tsv` holds every critical scenario exactly once, and no
critical capability — including the 49 previously zero-floor capabilities (731
scenarios) — has an unbound scenario.

#### Scenario: All critical capabilities bind every scenario

- **WHEN** the closure check computes critical shares from `openspec/specs/**/spec.md`, `quality/scenario-map.tsv` and `quality/traceability-risk.tsv`
- **THEN** all 103 critical capabilities have `bound == total`, `tier:critical` reports `100.00 %` (2 699 / 2 699), and zero critical scenarios are unbound

#### Scenario: Zero-floor critical capabilities are fully closed

- **WHEN** the 49 critical capabilities whose floor was `0.0` at baseline are inspected
- **THEN** each has floor `100.0` and every one of their 731 scenarios appears exactly once in the scenario map bound to a registered test owner; no critical capability remains at floor `0.0`

#### Scenario: Duplicate or unresolved critical annotation fails

- **WHEN** a critical scenario annotation is unresolved, ambiguous, duplicate or names an absent scenario
- **THEN** `cmake/gen_scenario_map.py --check` and the closure fixture exit non-zero naming the capability, scenario and offending source/line

#### Scenario: New unbound critical scenario fails

- **WHEN** a critical capability spec adds a scenario heading without a corresponding test annotation
- **THEN** the closure check and scenario-map policy gate exit non-zero naming the capability, unbound count and missing scenario

### Requirement: Existing-test-first annotation preserves test and spec integrity

Newly bound critical scenarios SHALL first be matched to an existing test
assertion exercising their WHEN/THEN behavior; annotations SHALL point at that
test source. All pre-existing assertions, check counts, skips, test order,
CTest names, timeouts, labels and CLI handling SHALL be preserved; scenarios
without an existing covering assertion SHALL receive focused new tests.

#### Scenario: Existing tests are annotated before new tests are added

- **WHEN** the 49 zero-floor critical capabilities are audited against their registered test suites
- **THEN** scenarios already exercised by existing assertions receive `@scenario` annotations on those existing test sources, and closure evidence records which scenarios needed new tests instead of creating redundant executables

#### Scenario: Uncovered scenarios receive focused tests

- **WHEN** a critical scenario has no existing test asserting its WHEN/THEN behavior
- **THEN** a focused test with real assertions is added to an existing test executable/source where possible (or a justified new source/target), annotated with the scenario, and listed in the closure report

#### Scenario: Test assertions and CTest configuration stay intact

- **WHEN** baseline and post-change test sources and CMake files are compared
- **THEN** every pre-existing assertion/check, skip policy, test order, CTest name, command, timeout, label and resource lock is preserved; only additive tests, annotations and supporting includes are allowed

#### Scenario: Critical specs are not weakened to inflate binding

- **WHEN** critical capability requirement and scenario counts/headings are compared with baseline
- **THEN** no critical requirement or scenario is deleted or renamed solely to reach 100 %; any necessary spec correction is an explicit OpenSpec delta with rationale and matching tests

### Requirement: Critical tier is permanently locked at 100 percent

`quality/traceability-risk.tsv` SHALL set floor `100.0` for every `critical`
capability, `quality/ratchet.tsv` SHALL record `traceability.scenario
tier:critical` floor `100.0` and target `100.0` dated `2027-12-31`, and
`cmake/gen_scenario_map.py` SHALL reject any critical floor below `100.0` or
unbound critical scenario immediately; a new critical capability SHALL start
fully bound.

#### Scenario: Critical risk floors and tier ratchet are 100 percent

- **WHEN** `quality/traceability-risk.tsv` and `quality/ratchet.tsv` are inspected after closure
- **THEN** all 103 critical capability rows have floor `100.0`, `traceability.scenario tier:critical` has floor `100.0`, target `100.0`, date `2027-12-31`, and measured share `100.00 %`

#### Scenario: Critical floor below 100 fails closed

- **WHEN** a fixture sets a critical risk row floor to `99.99` or `50.0`
- **THEN** `cmake/gen_scenario_map.py` exits non-zero naming the capability, recorded floor and the required `100.0` floor, regardless of the current date

#### Scenario: Unbound critical scenario fails immediately

- **WHEN** a fixture has a critical capability with floor `100.0` but one unbound scenario
- **THEN** the scenario-map gate exits non-zero naming the capability, measured share and unbound count without waiting for `2027-12-31`

#### Scenario: New critical capability must start fully bound

- **WHEN** a fixture adds a new capability classified `critical`
- **THEN** it passes only when every scenario is annotated and its floor is `100.0`; an unbound scenario or floor below `100.0` fails the risk/scenario-map gate

### Requirement: Closure evidence, fixtures and gates prove the result

`tests/quality/critical_scenario_traceability_test.py` SHALL carry 20
`@scenario` annotations, register in both Python CTest branches, and prove
repository critical closure and fail-closed fixtures; `gen_scenario_map.py
--self-test`, `traceability_risk_test.py`, `traceability_floor_ratchet_test.py`,
`scenario_map_soundness_test.py` and `quality_gates_docs_gate_test.py` SHALL
cover mandatory critical floors; ADR 0128 SHALL record closure.

#### Scenario: Closure fixture checks the repository state

- **WHEN** `tests/quality/critical_scenario_traceability_test.py` runs against the repository
- **THEN** it verifies 103/103 critical capabilities at 100 %, 2 699 critical scenarios bound, all critical floors `100.0`, `tier:critical` floor/target/date, the 49 zero-floor closure inventory, and all 20 new capability scenarios bound

#### Scenario: Policy gate rejects partial critical fixtures

- **WHEN** temporary fixture trees contain a critical floor below `100.0`, an unbound critical scenario, a duplicate critical annotation or a new critical capability with an unbound scenario
- **THEN** the real gate exits non-zero with capability/floor/scenario diagnostics and read-only behavior, while valid fully bound critical and standard/low fixtures pass

#### Scenario: Existing scenario-map and risk self-tests are updated

- **WHEN** `cmake/gen_scenario_map.py --self-test`, `tests/quality/traceability_risk_test.py`, `tests/quality/traceability_floor_ratchet_test.py`, `tests/quality/scenario_map_soundness_test.py` and `tests/quality/quality_gates_docs_gate_test.py` run
- **THEN** all pass with critical fixtures using floor `100.0` (partial-floor fixture cases moved to `standard` where appropriate) and include the new rejection cases

#### Scenario: Documentation and ADR record the closure and policy

- **WHEN** ADR 0128, the capability delta specs, `docs/agents/quality-gates.md`, generated quality summary, `quality/definition-of-done`, CHANGELOG and risk reasons are inspected
- **THEN** they record the 49-zero-floor/17-partial inventory, existing-test-first policy, permanent 100 % critical risk policy, gate/test commands and rejected alternatives, and the generated summary is refreshed with `check_quality_gates_docs.py --write`

### Requirement: Traceability, facts and final verification record the closure

`quality/critical-scenario-traceability` SHALL bind 20 scenarios at floor
`100.0`; scenario map/floors, facts and generated quality summary SHALL update
without lowering any existing floor; strict OpenSpec validation, static gates,
quality CTests, sequential Debug/Release/TSan/ASan COM/COM-free matrix and both
coverage tiers SHALL pass with zero failures and no production API/behavior change.

#### Scenario: New capability binds at floor 100

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run after archive closeout
- **THEN** `quality/critical-scenario-traceability` is bound `20/20` at standard floor `100.0`, the new `quality/definition-of-done` requirement scenarios are bound, all existing floors are raised or unchanged, and no floor is lowered

#### Scenario: Facts and quality summary match post-archive state

- **WHEN** `check_architecture_docs.py --show-facts` and `check_quality_gates_docs.py --root .` run after archive
- **THEN** facts read modules 19, headers 553 (500 public + 53 detail), `source_cpp` 283, CLI 23, capabilities 246, requirements 1 922, scenarios 5 878, ADRs 127, archived changes 419; the summary region reports critical `100.00` and the updated bound/total/floor/residual values

#### Scenario: Static gates and quality suites pass

- **WHEN** `openspec validate --specs --strict`, `scripts/run-quality-gates.sh`, docs links, spec consistency, architecture facts, quality-gates summary and the new closure test run
- **THEN** all pass, the risk/scenario-map gates report zero capabilities below floor and zero unbound critical scenarios, and no production header/contract/schema/budget change exists

#### Scenario: Sequential matrix and coverage tiers pass

- **WHEN** `scripts/validate.sh --tier ci --j 64`, the canonical eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage tiers run sequentially
- **THEN** every cell/tier passes with zero failures and only existing named skips, all new tests compile and pass under Debug/Release/TSan/ASan COM/COM-free, and coverage/ratchet floors are preserved
