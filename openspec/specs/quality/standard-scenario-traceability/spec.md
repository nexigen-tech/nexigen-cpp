# quality/standard-scenario-traceability Specification

## Purpose

Closes standard zero-bound scenario traceability by binding all 658 scenarios
of the 39 baseline standard capabilities, soundly scanning registered tool test
sources, and ratcheting the resulting floors so the closure cannot regress.

## Requirements

### Requirement: All standard zero-bound scenarios are fully bound after closure

After closure every standard capability that had floor `0.0` at baseline
(39 capabilities, 658 scenarios) SHALL bind every spec scenario through
assertion-level `@scenario` annotations, so `quality/scenario-map.tsv` holds
each scenario exactly once, each of those capability rows records floor
`100.0`, and `tier:standard` and global shares equal the truncated measured
shares without lowering any floor.

#### Scenario: All thirty-nine standard zero-floor capabilities bind every scenario

- **WHEN** the closure check computes the standard zero-floor inventory from specs, the risk registry and the scenario map
- **THEN** all 39 capabilities have `bound == total` (658/658), floor `100.0`, zero unbound scenarios, and the standard-tier and global floors equal the truncated measured shares

#### Scenario: Baseline zero-floor inventory is completely closed

- **WHEN** the 39 baseline zero-floor standard capability paths are inspected after archive
- **THEN** each capability has floor `100.0` and no baseline zero-floor standard capability remains at floor `0.0`

#### Scenario: Duplicate or unresolved standard annotation fails

- **WHEN** a standard scenario annotation is unresolved, ambiguous, duplicate or names an absent scenario
- **THEN** `cmake/gen_scenario_map.py --check` and the closure fixture exit non-zero naming the capability, scenario and offending source/line

#### Scenario: Unbound standard scenario regression fails the ratchet

- **WHEN** a bound standard capability scenario loses its annotation or a new scenario is added without a binding
- **THEN** the scenario-map and floor gates exit non-zero naming the capability, measured share and affected floor scope

### Requirement: Existing-test-first annotation preserves test and spec integrity

Newly bound standard zero-bound scenarios SHALL first match an existing
assertion exercising their WHEN/THEN behavior; annotations SHALL sit beside the
test assertion they verify. Pre-existing assertions, check counts, skips, test
order, CTest names, commands, timeouts, labels and CLI handling SHALL be
preserved; only scenarios without a covering assertion receive focused new
tests.

#### Scenario: Existing tests are annotated before new tests are added

- **WHEN** the 39 standard zero-bound capabilities are audited against their registered test suites
- **THEN** scenarios already exercised by existing assertions receive `@scenario` annotations on those test sources, and closure evidence records which scenarios needed new tests

#### Scenario: Uncovered scenarios receive focused tests

- **WHEN** a standard zero-bound scenario has no existing assertion covering its WHEN/THEN behavior
- **THEN** a focused test with real assertions is added to an existing test executable/source where possible, annotated with the scenario, and listed in the closure report

#### Scenario: Test assertions and CTest configuration stay intact

- **WHEN** baseline and post-change test sources and CMake files are compared
- **THEN** every pre-existing assertion/check, skip policy, test order, CTest name, command, timeout, label and CLI behavior is preserved; only additive tests, annotations and supporting includes are allowed

#### Scenario: Standard specs are not weakened to inflate binding

- **WHEN** standard capability requirement and scenario counts and headings are compared with baseline
- **THEN** no requirement or scenario is deleted or renamed solely to reach a bound share; any necessary spec correction is an explicit OpenSpec delta with rationale and matching tests

### Requirement: Tool-local test sources resolve through registered test owners

`cmake/gen_scenario_map.py` SHALL scan `@scenario` annotations in tool-local
test sources outside `tests/` and `tools/*/tests/` when the CMake index
resolves the source to exactly one registered CTest owner, including
`recorder/export` CLI tests; `quality/traceability.tsv` SHALL name the owner.
Annotations in non-test or unregistered tool sources SHALL NOT count, and
ambiguous or unresolved sources SHALL fail closed.

#### Scenario: Registered tool-local test source binds uniquely

- **WHEN** a fixture places an `@scenario` annotation in a tool-local test source owned by exactly one registered CTest test
- **THEN** the scenario-map gate counts the binding and records that test as its owner

#### Scenario: Ambiguous tool-local test owner fails closed

- **WHEN** a tool-local test source is reachable from two registered CTest tests
- **THEN** the scenario-map gate exits non-zero for an ambiguous owner and lists the candidate tests

#### Scenario: Non-test tool source cannot raise the bound share

- **WHEN** a tool production source that is not a registered test source contains an `@scenario` annotation
- **THEN** the annotation is not scanned or counted, the scenario remains unbound and a required floor still fails

#### Scenario: Recorder export CLI owners are bound and listed

- **WHEN** `recorder/export` annotations in `tools/nexigen-export/` are regenerated
- **THEN** all 47 scenarios are bound in `quality/scenario-map.tsv`, their rows name the registered export CLI test owner(s), and `quality/traceability.tsv` lists those owners

### Requirement: Standard closure floors and risk reasons are ratcheted

After closure `quality/traceability-risk.tsv` SHALL record floor `100.0` for
each of the 39 standard zero-floor capabilities with a current `N/N scenarios
bound` reason, and `quality/ratchet.tsv` SHALL record raised global, module and
tier floors equal to truncated measured shares without lowering any floor.
Incomplete `tier:standard` and `tier:low` targets SHALL stay below 100 %; a
closed standard tier SHALL permit target `100.0`, and critical 100 % policy
SHALL stay intact.

#### Scenario: Standard capability floors and reasons are current

- **WHEN** the risk rows for the 39 baseline standard zero-floor capabilities are inspected
- **THEN** each has floor `100.0` and a reason reporting the current `N/N` bound share

#### Scenario: Global, module and tier floors record closure

- **WHEN** the `traceability.scenario` rows in `quality/ratchet.tsv` are inspected after archive
- **THEN** the global, `tier:standard`, `tier:low` and affected module floors equal their truncated measured shares, incomplete standard and low targets stay below 100 %, a closed standard tier records target `100.0` under the residual rule, and the critical floor/target/date remain `100.0 / 100.0 / 2027-12-31`

#### Scenario: No existing floor is lowered

- **WHEN** `check_ratchet.py` compares pre-change baseline and post-archive floor rows
- **THEN** every changed floor is raised or unchanged, and no ADR override lowers a standard, low or critical floor

#### Scenario: Update-floors is idempotent on the closure state

- **WHEN** `cmake/gen_scenario_map.py --root . --update-floors` runs twice after closure
- **THEN** the first run raises stale floors and the second reports zero changes without modifying registries

### Requirement: Closure evidence, fixtures, ADR and documentation prove the result

`tests/quality/standard_scenario_traceability_test.py` SHALL carry 20
`@scenario` annotations, register in both Python CTest branches, and prove
repository closure and fail-closed fixtures; `gen_scenario_map.py --self-test`
and existing risk/floor/soundness/docs tests SHALL cover tool-local scanning
and raised floors; ADR 0142 SHALL record closure.

#### Scenario: Closure fixture checks the repository state

- **WHEN** `tests/quality/standard_scenario_traceability_test.py` runs against the repository
- **THEN** it verifies 39/39 baseline standard zero-floor capabilities at 100 % (658 scenarios), the standard and global floors, the 22 new capability/definition-of-done scenarios bound, and the tool-local export scenarios bound

#### Scenario: Scanner and policy fixtures reject invalid cases

- **WHEN** temporary fixture trees contain ambiguous or unregistered tool-local annotations, duplicate or unresolved standard annotations, or stale or lowered floors
- **THEN** the real gates exit non-zero with capability/owner/scope diagnostics and read-only behavior, while valid fully bound fixtures pass

#### Scenario: Existing scenario-map and risk self-tests cover the new closure

- **WHEN** the scenario-map self-test and traceability risk, floor-ratchet, soundness and quality-gates docs tests run
- **THEN** all pass with tool-local scanning fixtures and closure floor expectations

#### Scenario: ADR, docs and quality summary record closure

- **WHEN** ADR 0142, the capability deltas, `docs/agents/quality-gates.md`, the generated quality summary, `CHANGELOG.md` and risk reasons are inspected
- **THEN** they record the 39-capability/658-scenario closure, existing-test-first policy, tool-local scanner decision, gate commands and rejected alternatives, and the generated summary is refreshed with `check_quality_gates_docs.py --write`
