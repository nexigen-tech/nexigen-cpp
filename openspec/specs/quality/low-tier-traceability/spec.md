# quality/low-tier-traceability Specification

## Purpose

Closes the 20 quality low-tier residual capabilities (371 scenarios) through
an assertion-level semantic audit, sound test-owner binding and ratcheted
floors, providing the shared guardrail model for later low-tier closure waves.

## Requirements

### Requirement: Quality low-tier residual scenarios are fully bound after closure

After closure every quality low-tier capability that carried residual scenarios at baseline (20 capabilities, 371 scenarios) SHALL bind every spec scenario through assertion-level `@scenario` annotations, so `quality/scenario-map.tsv` holds each scenario once, each row records floor `100.0`, quality low-tier reaches 434/434 pre-archive and 436/436 after guardrail scenarios, and remaining low residual stays 507.

#### Scenario: All twenty quality low-tier capabilities bind every scenario

- **WHEN** the closure check computes the baseline quality low-tier inventory from specs, the risk registry and the scenario map
- **THEN** all 20 capabilities have `bound == total`, covering all 371 baseline residual scenarios and 434 total scenarios pre-archive, floor `100.0`, zero unbound scenarios, quality low-tier `100.00 %` (434/434 pre-archive; 436/436 after guardrail scenarios), and `tier:low` reports 593/1 100 = 53.91 % pre-archive and 595/1 102 = 53.99 % after archive

#### Scenario: Baseline quality residual inventory is completely closed

- **WHEN** the 20 baseline quality low-tier capability paths are inspected after archive
- **THEN** each has floor `100.0` and no baseline quality low-tier capability remains partially bound, including the six partial capabilities and `quality/definition-of-done` at 89/89 after its two new scenarios archive

#### Scenario: Duplicate or unresolved quality annotation fails

- **WHEN** a quality low-tier scenario annotation is unresolved, ambiguous, duplicate or names an absent scenario
- **THEN** `cmake/gen_scenario_map.py --check` and the closure fixture exit non-zero naming the capability, scenario and offending source/line

#### Scenario: Unbound quality scenario regression fails the ratchet

- **WHEN** a bound quality low-tier scenario loses its annotation or a new low-tier quality scenario is added without a binding
- **THEN** the scenario-map and floor gates exit non-zero naming the capability, measured share and affected floor scope

### Requirement: Semantic audit and existing-test-first preserve quality spec truth

Each residual quality scenario SHALL be audited against its WHEN/THEN and verifying assertion before binding. Existing gate/selftest assertions are annotated first; focused tests are added only for gaps; pre-existing assertions, skips, order, CTest metadata and CLI behavior stay intact; drifted specs get explicit reviewed deltas with matching tests; generated owners MUST resolve soundly.

#### Scenario: Assertion-level audit precedes binding

- **WHEN** all 371 quality low-tier residual scenarios are audited against their registered test owners
- **THEN** every annotation sits beside an assertion exercising its WHEN/THEN, ADR 0147 records the per-capability existing-test versus focused-test disposition and any spec drift, and no scenario is bound without evidence

#### Scenario: Uncovered scenarios receive focused tests

- **WHEN** a quality low-tier residual scenario has no existing assertion covering its WHEN/THEN behavior
- **THEN** a focused test with real assertions is added to an existing test executable or source where possible, annotated with the scenario, and listed in the ADR 0147 closure audit without pushing any test file above 1 500 lines

#### Scenario: Generated quality owners resolve soundly and fail closed

- **WHEN** a quality scenario's registered test owner is generated in CMake loops or macros, as with the built-in link probes, or a quality annotation has no uniquely resolved CTest owner
- **THEN** the build-free CMake index resolves the concrete owner or the assertion lives in an already-indexed registered test, `quality/traceability.tsv` lists the used owners, ambiguous or unresolved owners fail closed, and fixture tests prove both outcomes

#### Scenario: Test assertions and CTest configuration stay intact

- **WHEN** baseline and post-change quality test sources and CMake files are compared
- **THEN** every pre-existing assertion/check, skip policy, test order, CTest name, command, timeout, label and CLI behavior is preserved; only additive tests, annotations and supporting includes are allowed, and `cmake/test-size-budget.tsv` stays at ceiling 0

#### Scenario: Drifted quality specs are corrected explicitly

- **WHEN** a quality low-tier scenario's spec text disagrees with current gate or repository behavior
- **THEN** an explicit MODIFIED OpenSpec delta with rationale and matching tests records the correction, and no requirement or scenario is deleted or renamed solely to reach 100 %

### Requirement: Quality low-tier floors and risk reasons are ratcheted

After closure `quality/traceability-risk.tsv` SHALL record floor `100.0` for each of the 20 quality low-tier capabilities with a current `N/N scenarios bound` reason citing ADR 0147, and `quality/ratchet.tsv` SHALL raise global and `tier:low` floors to truncated measured shares without lowering any floor. The guardrail binds at `100.0`; `tier:low` stays floor-only below 100 %; critical and standard policy stay intact.

#### Scenario: Quality capability floors and reasons are current

- **WHEN** the risk rows for the 20 baseline quality low-tier capabilities are inspected after archive
- **THEN** each has floor `100.0` and a reason reporting the current `N/N` bound share and referencing ADR 0147, including `quality/definition-of-done` at 89/89 and the new `quality/low-tier-traceability` guardrail at 20/20 with tier standard and floor `100.0`

#### Scenario: Global and low-tier floors record quality closure

- **WHEN** the `traceability.scenario` rows in `quality/ratchet.tsv` are inspected after archive
- **THEN** the global, `tier:low` and any affected module floors equal their truncated measured shares, `tier:low` remains floor-only below 100 % target, `tier:critical` keeps `100.0 / 100.0 / 2027-12-31`, and `tier:standard` stays `100.0 / 100.0` under the closed-standard rule with 2 174/2 174 scenarios

#### Scenario: No existing floor is lowered and tier policy is unchanged

- **WHEN** `check_ratchet.py` compares the pre-change baseline with the post-archive floor rows
- **THEN** every changed floor is raised or unchanged, no ADR override lowers a floor, no low capability is re-tiered, and `tier:low` target `100.0` is still rejected by `cmake/gen_scenario_map.py --check`

#### Scenario: Update-floors is idempotent and keeps low target below 100

- **WHEN** `cmake/gen_scenario_map.py --root . --update-floors` runs twice after archive
- **THEN** the first run raises stale global and `tier:low` floors (91.51 and 53.99) while keeping `tier:low` target equal to its floor below 100, the closed standard and critical rows unchanged, and the second run reports zero changes without modifying registries

### Requirement: Low-tier closure guardrail fixtures prove quality state and fail closed

The shared low-tier guardrail `quality/low-tier-traceability` (20 scenarios) plus the `quality/definition-of-done` delta (2 scenarios) SHALL be bound by `tests/quality/low_tier_traceability_test.py`. The fixture SHALL prove repository quality closure and reject invalid annotations, owners, stale or lowered floors and low target 100 with read-only diagnostics.

#### Scenario: Closure fixture checks repository quality closure state

- **WHEN** `tests/quality/low_tier_traceability_test.py` runs against the repository
- **THEN** it verifies all 20 quality low-tier capabilities at floor `100.0` (371 baseline residual scenarios; 434/434 pre-archive low-tier quality; 436/436 post-archive), current risk reasons, global and `tier:low` floors, critical and closed-standard invariants, the 22 new guardrail scenarios bound, and ADR 0147 audit evidence

#### Scenario: Annotation and owner fixtures fail closed

- **WHEN** temporary fixture trees contain duplicate, unresolved, ambiguous or absent quality annotations or an unregistered generated probe owner
- **THEN** the real scenario-map gate and the closure fixture exit non-zero naming the capability, scenario, source/line or candidate owners, while a unique indexed owner fixture passes read-only

#### Scenario: Floor and low-policy fixtures fail closed

- **WHEN** temporary fixture trees contain a stale raised floor, a lowered risk/ratchet floor, a quality capability below floor, or `tier:low` target `100.0`
- **THEN** `cmake/gen_scenario_map.py --check`, `check_ratchet.py` and the closure fixture exit non-zero with scope/capability diagnostics, read-only behavior and no registry rewrite

#### Scenario: Guardrail test is registered in both Python CTest branches

- **WHEN** `tests/CMakeLists.txt` registers the closure fixture in both Python branches
- **THEN** `nexigen_low_tier_traceability_test` carries 22 `@scenario` annotations for the new capability and definition-of-done delta, stays at most 1 500 lines, uses `LABELS "quality"`, timeout 300 and `SKIP_RETURN_CODE 77`, and passes with every other quality fixture

### Requirement: ADR, docs, facts and verification evidence record quality closure

ADR 0147 SHALL record the closure inventory, per-capability audit, drift and defect dispositions, owner resolution, floors and rejected alternatives; `docs/agents/quality-gates.md`, active architecture, README, project docs, `CHANGELOG.md`, facts and summary SHALL be refreshed. Fresh sequential static, both coverage-tier and eight-cell matrix evidence SHALL be recorded without lowering floors or budgets.

#### Scenario: ADR and docs record quality closure and rejected alternatives

- **WHEN** ADR 0147, its ADR index row, `CHANGELOG.md`, `docs/agents/quality-gates.md` and active documentation are inspected
- **THEN** they record the 20-capability/371-scenario closure and audit table, owner-index decision, quality floors, deferred closed-low policy decision, rejected alternatives, gate commands and post-archive facts

#### Scenario: Facts and quality summary reflect post-archive quality closure

- **WHEN** the generated facts regions and numeric quality summary are refreshed after archive
- **THEN** facts report 18 modules, 534 headers (480 public + 54 detail), 276 `source_cpp`, 22 CLI tools, 253 capabilities, 1 940 requirements, 5 975 scenarios, 146 ADRs and 442 archived changes, with quality low-tier `436/436 = 100.00 %`, standard `2 174/2 174 = 100.00 %`, global `5 468/5 975 = 91.51 %`, low `595/1 102 = 53.99 %` and `tier:low` floor/target `53.99/53.99/-`

#### Scenario: Verification evidence is fresh and does not weaken gates

- **WHEN** static gates, both coverage tiers and the canonical eight-cell matrix run sequentially on the final tree
- **THEN** all enforced cells, gates and tiers pass with zero failures and only pre-existing named skips, report-only wall-time `OVER` diagnostics are recorded non-scoring, no coverage/ratchet/test-size budget or floor is lowered, and no production/public-surface change exists beyond any minimal defect fix recorded in ADR 0147
