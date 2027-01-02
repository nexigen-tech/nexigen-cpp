# Proposal

## Why

Critical and standard traceability are closed at 100 %, but the first low-tier
priority cluster — **quality — still carries 371 unbound scenarios across 20
capabilities**. The apparent 14 zero-bound quality capabilities (216 scenarios)
cover only part of the debt: six partially bound quality capabilities
(`quality/definition-of-done`, `quality/architecture-facts`,
`quality/module-layering`, `quality/code-structure`, `quality/header-cost`,
`quality/public-surface`) hold the remaining **155** residual scenarios.
Closing all 20 quality capabilities is the agreed first wave of the low-tier
closure path: **434 / 434 = 100.00 %** for quality low-tier, lifting the
existing corpus to **5 446 / 5 953 = 91.48 %** globally and **593 / 1 100 =
53.91 %** for `tier:low` (floor 53.90), with **507** low-tier scenarios left
for later waves and no `tier:low` target-100 policy change.

The work must be more than annotation. Many quality capabilities are
machine-checkable gate contracts with existing selftests, while process/policy
specs (`quality/definition-of-done`, `quality/architecture-facts`,
`quality/module-layering`, `quality/coverage`, `quality/target-ownership`)
have latent spec drift, broad/misaligned owners and real assertion gaps. Like
the standard residual closure (ADR 0146), this wave requires an assertion-level
semantic audit, existing-test-first binding, focused tests only for uncovered
behavior, explicit reviewed MODIFIED deltas where specs drifted and minimal
focused fixes for any real defect. The build-free CMake index also does not
currently resolve every quality probe/negative-link owner generated in CMake
loops (for example three `nexigen_telemetry_core_builtin_*_link_probe` owners
in `quality/target-ownership`); owner binding must be sound and fail-closed.

Baseline on clean `HEAD 3b273fa9` (`2027-01-02`): 18 modules, 534 headers (480
public + 54 `detail/`), 276 `source_cpp`, 22 CLI tools, 252 capabilities,
1 934 requirements, 5 953 scenarios, 145 ADRs, 441 archived changes; ledger
3 352 rows; `header_ratio` ceiling `0.8617594254937163` (480/557);
`quality/build-budget.tsv` unchanged; traceability global `5 075 / 5 953 =
85.25 %`, `tier:critical` 2 699/2 699 = 100 %, `tier:standard` 2 154/2 154 =
100 %, `tier:low` 222/1 100 = 20.18 %, residual 878 across 47 low
capabilities. Baseline matrix `build-matrix/test-matrix-summary.tsv` is
**8/8 PASS** (wall sum 1 579 s), both coverage tiers are green (non-COM
96.9/86.3 %, COM 95.6/83.3 %), release-bar is 8 PASS / 0 FAIL / 4 SKIP
(nightly artifacts absent), and report-only `7/10` test-cycle scopes are OVER
(non-scoring; never weaken assertions, budgets or scheduling to hide it).

## What Changes

- **Close the 20 quality low-tier residual capabilities (371 scenarios):**
  - **14 zero-bound quality gate capabilities (216 scenarios):**
    `quality/coverage` (30), `quality/link-graph` (27),
    `quality/safety-traceability` (23), `quality/latency` (20),
    `quality/target-ownership` (18), `quality/viewer-common` (16),
    `quality/docs-drift` (15), `quality/storage-format-benchmark` (14),
    `quality/tidy-baseline` (13), `quality/json-out-of-line` (12),
    `quality/detail-privacy` (10), `quality/shim-retirement` (9),
    `quality/reproducible-builds` (5), `quality/docs-export` (4).
  - **6 partially bound quality capabilities (155 scenarios):**
    `quality/definition-of-done` (55 residual; 32/87 baseline),
    `quality/architecture-facts` (31; 8/39), `quality/module-layering` (27;
    4/31), `quality/code-structure` (17; 6/23), `quality/header-cost` (16;
    9/25), `quality/public-surface` (9; 4/13).
- **Semantic audit + existing-test-first binding:** audit every residual
  WHEN/THEN against the actual assertion; annotate existing gate/selftest
  assertions first; add focused tests in existing test sources/executables
  only for real gaps; record the per-capability existing-vs-focused closure
  audit in ADR 0147; add explicit reviewed MODIFIED spec deltas where drift is
  confirmed (candidate areas: stale `quality/target-ownership` accepted
  transition prose, `quality/module-layering` baseline wording,
  `quality/coverage` broad owner rows); fix any real product/gate defect
  minimally with a focused test and ADR record; never delete or rename
  requirements/scenarios, never weaken assertions, skips, test order, CTest
  metadata or CLI behavior.
- **Sound quality owner binding:** ensure every annotated quality scenario
  resolves to exactly one registered CTest owner through the build-free
  CMake index or an explicit validated `ci:` evidence id. Resolve or map the
  loop-generated probe/negative-link owner gaps (for example
  `quality/target-ownership`'s three built-in link probes) in
  `cmake/gen_scenario_map.py` with fixture tests, or move focused assertions to
  already-indexed test executables and update `quality/traceability.tsv`; no
  unresolved, ambiguous or duplicate annotation is accepted.
- **Shared low-tier guardrail and floors:** add new capability
  `quality/low-tier-traceability` (5 requirements / 20 scenarios) and a
  `quality/definition-of-done` delta (1 requirement / 2 scenarios), both
  bound by `tests/quality/low_tier_traceability_test.py` (22 `@scenario`
  annotations, ≤1 500 lines, both Python CTest branches as
  `nexigen_low_tier_traceability_test`, `LABELS "quality"`, timeout 300,
  `SKIP_RETURN_CODE 77`). Raise all 20 quality low risk rows to floor `100.0`
  with current `N/N scenarios bound` reasons referencing ADR 0147; raise
  global and `tier:low` floors to truncated measured shares pre-archive
  (global 91.48; low 53.90; `tier:low` target remains floor-only below 100),
  and post-archive after the 22 new guardrail scenarios merge (global 91.51;
  low 53.99; quality low 436/436 = 100 %; standard 2 174/2 174 = 100 % with
  the new standard guardrail capability; critical unchanged). No floor is
  lowered, no capability is re-tiered, and `tier:low` target 100 stays
  rejected in this change.
- **Spec/guardrail truth updates:** add the low-tier quality closure
  requirement to `quality/definition-of-done`; update
  `quality/standard-residual-traceability`'s scenario wording so the addition
  of the 20-scenario standard guardrail capability does not leave a stale
  `2 154 / 2 154` total; add explicit MODIFIED deltas for any quality spec
  drift confirmed by the audit. Update existing quality fixture expectations
  for the new facts and totals without weakening fail-closed checks.
- **Docs/records/evidence:** ADR 0147, ADR index, CHANGELOG, active
  architecture/quality-gates/README/project docs, generated facts and quality
  summary, archive-fact corrections ledger, and fresh sequential verification
  evidence. Expected post-archive facts: capabilities `252 -> 253`,
  requirements `1 934 -> 1 940` (5 + 1), scenarios `5 953 -> 5 975`
  (20 + 2), ADRs `145 -> 146`, archived changes `441 -> 442`; modules 18,
  headers 534 (480 public + 54 detail), `source_cpp` 276 and CLI 22 stay
  unchanged.
- **Out of scope:** no closure of the remaining 507 low-tier scenarios
  (logview, examples, hw low, videoview, small clusters); no closed-low
  target-100 policy change (deferred to the final low-tier closure wave); no
  re-tiering; no public/installed API, header, module, schema, platform
  contract or build-budget change; no floor/budget/coverage lowering; no CTest
  name/command/timeout/label change beyond the new guardrail test and additive
  focused tests; no parallel heavy builds/tests.

## Capabilities

### New Capabilities

- `quality/low-tier-traceability`: closes the 20 quality low-tier residual
  capabilities (371 scenarios), enforces assertion-level semantic audit and
  existing-test-first integrity, sound owner binding, ratcheted quality/
  global/`tier:low` floors below the low target-100 ceiling, and fail-closed
  closure/owner/floor fixtures as the shared guardrail model for later
  low-tier waves.

### Modified Capabilities

- `quality/definition-of-done`: adds the requirement that the quality
  low-tier residual binding is complete and remains defended by floors,
  risk reasons, guardrail fixtures and fresh evidence.
- `quality/standard-residual-traceability`: updates the closed-standard
  closure scenario wording so adding the new 20-scenario standard guardrail
  capability keeps the standard-tier total truthful instead of citing stale
  `2 154 / 2 154` counts.

## Impact

- **Performance, latency, memory:** zero production hot-path, latency or
  runtime-allocation impact (`0 ns`, `0 bytes`) for the traceability work.
  Changes are test/gate/spec/registry/documentation-only; if the semantic audit
  finds a real product or gate defect, only a minimal focused fix with a
  matching test is permitted and recorded in ADR 0147. No public/installed
  header or API change is expected (480 public / 534 total headers unchanged).
  Python fixture tests add lightweight CTest time only; full matrix/coverage
  remain sequential with `-j 64`, and report-only wall-time `OVER` diagnostics
  are recorded without weakening budgets or tests.
- **Code/tests:** annotations/focused tests in existing quality gate and
  selftest sources; new `tests/quality/low_tier_traceability_test.py`;
  possible `cmake/gen_scenario_map.py`/`quality/traceability.tsv` owner-index
  support for generated probe tests; update `tests/CMakeLists.txt` only for
  the new guardrail registration; candidate MODIFIED delta specs for confirmed
  drift. Existing CTest names, assertions, skips and metadata stay intact
  except additive tests and the new guardrail test.
- **Registries/policy:** `quality/scenario-map.tsv`,
  `quality/traceability-risk.tsv`, `quality/traceability.tsv`,
  `quality/ratchet.tsv`, generated summary/facts, ADR 0147/index,
  CHANGELOG and archive ledger; no `tier:low` policy change in this wave.
- **Evidence:** run static gates, updated/new quality fixtures, both coverage
  tiers and the canonical eight-cell matrix sequentially, record current
  report-only `OVER` diagnostics beside the scoring result, and update active
  docs/facts plus archive closeout records.
