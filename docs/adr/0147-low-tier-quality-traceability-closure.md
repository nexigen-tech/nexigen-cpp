# ADR 0147: Low-tier quality traceability closure and shared guardrail

- **Status:** Accepted
- **Date:** 2027-01-02
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0042, ADR 0048, ADR 0049, ADR 0051, ADR 0091, ADR 0093,
  ADR 0099, ADR 0128, ADR 0142, ADR 0146
- **Change:** `close-low-tier-quality-traceability`

## Context

At clean `HEAD 3b273fa9` (baseline before this change) the repository facts were
18 modules, 534 headers (480 public + 54 `detail/`), 276 `source_cpp`, 22 CLI
tools, 252 capabilities, 1 934 requirements, 5 953 scenarios, 145 ADRs and 441
archived changes; the archive-fact ledger held 3 352 rows.
`quality/build-budget.tsv` recorded `header_ratio 0.8617594254937163`
(480 headers / 557 cpp).

Traceability was `5 075 / 5 953 = 85.25 %`: `tier:critical` 2 699/2 699 =
100.00 %, `tier:standard` 2 154/2 154 = 100.00 %, and `tier:low` 222/1 100 =
20.18 % (floor 20.18, target 20.18, residual 878 across 47 low capabilities).
The quality low-tier cluster was **20 capabilities / 434 scenarios**, of which
63 were bound and **371 residual** across 14 zero-bound gate capabilities (216
scenarios) and six partially bound capabilities (155 scenarios).

The semantic audit found that many quality specs carried process/policy prose
that no longer matched settled gate behavior, owner rows were broad or stale,
and several gate scripts had no registered CTest fixture exercising their
published contract. The build-free `CMakeIndex` also did not scan registered
gate-script/benchmark tests and did not resolve loop-generated link-probe owners.

## Decision

### Close all 20 quality low-tier residual capabilities

All 371 residual scenarios are now bound through assertion-level `@scenario`
annotations in registered tests; quality low-tier reaches `434 / 434 = 100.00 %`
pre-archive and `436 / 436 = 100.00 %` after the guardrail scenarios archive
(including `quality/definition-of-done` at `89 / 89`). All 20 risk rows are
floor `100.0` with current `N/N scenarios bound` reasons referencing this ADR.
`tier:low` stays floor-only: pre-archive `593 / 1 100 = 53.91 %` with floor/target
`53.90 / 53.90 / -`; post-archive `595 / 1 102 = 53.99 %` with floor/target
`53.99 / 53.99 / -`. `tier:critical` remains `100.0 / 100.0 / 2027-12-31`,
closed standard remains `100.0 / 100.0 / -` at 2 174/2 174 after archive, and
the remaining 507 low-tier scenarios outside quality are untouched. The
closed-low target-100 policy decision is deferred to the final low-tier wave;
this change does not change `tier:low` target-100 rejection.

### Per-capability semantic audit

Existing gate/selftest assertions were annotated first; focused tests were
added only for uncovered WHEN/THEN behavior in existing test sources where
possible. No scenario is bound without evidence. Counts are the 371 baseline
residual scenarios; baseline-bound scenarios are excluded.

| Capability | Total | Residual bound | Existing-test annotations | Focused-test scenarios |
|---|---:|---:|---:|---:|
| `quality/architecture-facts` | 39 | 31 | 25 | 6 |
| `quality/code-structure` | 23 | 17 | 5 | 12 |
| `quality/coverage` | 30 | 30 | 11 | 19 |
| `quality/definition-of-done` | 87 | 55 | 15 | 40 |
| `quality/detail-privacy` | 10 | 10 | 8 | 2 |
| `quality/docs-drift` | 15 | 15 | 9 | 6 |
| `quality/docs-export` | 4 | 4 | 0 | 4 |
| `quality/header-cost` | 25 | 16 | 0 | 16 |
| `quality/json-out-of-line` | 12 | 12 | 1 | 11 |
| `quality/latency` | 20 | 20 | 17 | 3 |
| `quality/link-graph` | 27 | 27 | 20 | 7 |
| `quality/module-layering` | 31 | 27 | 21 | 6 |
| `quality/public-surface` | 13 | 9 | 0 | 9 |
| `quality/reproducible-builds` | 5 | 5 | 0 | 5 |
| `quality/safety-traceability` | 23 | 23 | 0 | 23 |
| `quality/shim-retirement` | 9 | 9 | 7 | 2 |
| `quality/storage-format-benchmark` | 14 | 14 | 0 | 14 |
| `quality/target-ownership` | 18 | 18 | 13 | 5 |
| `quality/tidy-baseline` | 13 | 13 | 12 | 1 |
| `quality/viewer-common` | 16 | 16 | 3 | 13 |
| **Total** | **434** | **371** | **167** | **204** |

Focused additions live in existing quality fixtures and focused test methods
(for example `test_size_gate_test.py`, `header_size_gate_test.py`,
`public_surface_compression_test.py`, `quality_gate_runner_test.py`,
`scenario_map_soundness_test.py`, `validate_script_test.py` and the viewer
fixtures); no new test source except the shared guardrail
`tests/quality/low_tier_traceability_test.py`. Every changed test file stays at
or below 1 500 lines and `cmake/test-size-budget.tsv` remains `# ceiling 0`.

### Owner resolution and minimal gate fixes

- `cmake/gen_scenario_map.py` now scans registered CTest gate commands under
  `cmake/`, `scripts/` and `benchmarks/**/tests/` (excluding its own
  literal-fixture source), with self-test coverage. Loop-generated link-probe
  assertions were moved into already-indexed tests and the
  `quality/target-ownership` owner row was updated; annotations resolve to
  exactly one registered CTest owner or validated `ci:` evidence, never zero or
  multiple owners.
- `cmake/Coverage.cmake` now fails closed when an active coverage scope has no
  `coverage.module`/`coverage.module.com` row in `quality/ratchet.tsv`, with a
  fixture removing the `tools-hw` row.
- `cmake/check_build_budget.py` now names the header/cpp counts in the
  `header_ratio` ceiling violation, matching the definition-of-done contract.
- `tests/CMakeLists.txt` registers the layering gate and selftest skip entries
  in the no-Python branch so the "missing interpreter is reported as skipped"
  contract holds without changing the normal CTest metadata.

### Spec-drift deltas

Explicit MODIFIED OpenSpec deltas with audit rationale and matching tests
correct confirmed drift; no requirement or scenario was deleted or renamed:

- `quality/target-ownership` — the 2026-12-11 "accepted transition" paragraph
  is removed; the installed surface includes the `definitions-support.tsv` rows
  (ADR 0051) and the subdivision scenarios are generic move contracts proven by
  a layering fixture (marked forwarding shim, unchanged rank, new-path code and
  compatibility-test-only shim include).
- `quality/coverage` — coverage floors have one ratchet source and local/CI read
  the same file; duplicate floor literals fail a guard naming gate/scope/value
  with a negative fixture for each build/workflow file (design D1 rejected a
  second-source parity checker).
- `quality/json-out-of-line` — direct-carrier target is the measured
  non-convertible floor without a date; the recorded floor values are 6 direct
  carriers and 1.5 % share.
- `quality/code-structure` — `nexigen::core` is a compiled static library with
  JSON definitions in `src/core/` (ADR 0031), not an INTERFACE target; the
  cold-path exemption wording and scenario body reflect that settled state.
- `quality/definition-of-done` — local/CI parity uses one shared configuration
  source, the flake ceiling is "at or below" (equal passes, above fails), the
  all-bound scenario reports per-capability binding through the generated map,
  the private MCAP adapter mirrors the build-mode RTTI flag because it does not
  link `nexigen_options`, and incomplete standard / all low tiers reject target
  100 % while a fully bound closed standard tier may record it (ADR 0146),
  covered by both rejection and closed-standard acceptance assertions.
- `quality/standard-residual-traceability` — stale hardcoded `2 154/2 154`
  wording is replaced so the new 20-scenario standard guardrail capability is
  counted truthfully.

### Shared guardrail, floors and records

Add `quality/low-tier-traceability` (5 requirements / 20 scenarios) and a
`quality/definition-of-done` delta (1 requirement / 2 scenarios), all 22 bound
by `tests/quality/low_tier_traceability_test.py` (≤1 500 lines) in both Python
CTest branches as `nexigen_low_tier_traceability_test` with `LABELS "quality"`,
timeout 300 and `SKIP_RETURN_CODE 77`. It verifies the repository closure state,
floors/reasons, ADR 0147 evidence and fail-closed fixtures for duplicate,
unresolved, ambiguous and absent annotations, owner resolution, stale/lowered
floors, low target-100 rejection, read-only `--check` and
`--update-floors` idempotence/no-lower/no-write behavior.

Floors are ratcheted with `--update-floors` without lowering any row: pre-archive
global `91.48 %` (5 446 / 5 953) and `tier:low` `53.90 %` (measured 53.91 %);
post-archive global `91.51 %` (5 468 / 5 975), `tier:standard` 100.0/100.0
(2 174 / 2 174), `tier:low` 53.99/53.99 (measured 53.99 %, target below 100).
Resulting facts: capabilities 252→253, requirements 1 934→1 940, scenarios
5 953→5 975, ADRs 145→146, archived changes 441→442; modules/headers/source_cpp/
CLI stay 18/534 (480 public +54 detail)/276/22. `quality/ratchet.tsv`,
`quality/traceability-risk.tsv`, `quality/architecture*.md`, README,
`docs/agents/quality-gates.md`, CHANGELOG, paired Russian docs, generated facts
and the quality summary are refreshed; archive closeout records ledger
corrections and verifies post-archive invariants.

### Verification

Sequential commands run on the final tree (2027-01-02) with `-j 64`:
`scripts/run-quality-gates.sh`, all quality fixtures,
`scripts/validate.sh --tier ci --j 64`, canonical eight-cell
`scripts/run-test-matrix.sh -j 64`, both coverage tiers (`--tier coverage`,
`--tier coverage-com`, the latter with a local
`NEXIGEN_ICEORYX2_SOURCE_DIR`), and explicit probe configure/build/tests
(`-DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON`). The matrix is 8/8 PASS
(debug-nocom 73 s, debug-com 253 s, release-nocom 75 s, release-com 249 s,
tsan-nocom 100 s, tsan-com 289 s, asan-nocom 75 s, asan-com 289 s; wall sum
1 403 s) with only the pre-existing named skips (`can_vcan_smoke` and the
COM-off `nexigen_install_surface_test`). Both coverage tiers report
`VALIDATION GREEN` with all floors met (non-COM total 33 875/34 962 lines =
96.9 %, COM total 71 336/74 639 = 95.6 %). The probe tree configures and
builds, and the 10 targeted host-facts/probe/probe-protocol/JSON-conformance
tests pass (six probe tests including `nexigen_probe_build_contract`, three
host-facts gate/tests, and JSON conformance); the full probe-tree CTest keeps
the pre-existing `nexigen_configure_equivalence` difference because its
fixture records the default probe-off configure. Fresh
`report_test_cycle.py` output reports report-only `4/10` wall-time `OVER`
scopes (`debug-nocom`, `release-nocom`, `tsan-nocom`, `asan-nocom`) versus
the `7/10` baseline, non-scoring and never a reason to weaken budgets or
tests. Baseline matrix was 8/8 PASS (wall sum 1 579 s); no assertion, timeout,
skip, floor, coverage or test-size budget was lowered to obtain the green
result.

### Archive closeout

On 2027-01-02 the seven delta specs were synced to
`openspec/specs/quality/` (creating the new `low-tier-traceability` main spec)
and the change was archived as
`2027-01-02-close-low-tier-quality-traceability`. The
`quality/low-tier-traceability` risk row (`standard`, floor `100.0`, 20/20) and
traceability owner row were added, `quality/definition-of-done` recorded
89/89, and `--update-floors` raised global `91.51 %` (5 468 / 5 975),
`tier:low` `53.99` (595 / 1 102, floor-only below 100 %) and kept
`tier:standard` `100.0/100.0` and critical `100.0/100.0/2027-12-31`; a second
run was idempotent. The append-only ledger gained 110 archive-closeout rows
(3 462 → 3 572) and the post-archive facts are
18/534/480/54/276/22/253/1 940/5 975/146/442.

### Deferred decision: closed-low target policy

`tier:low` still rejects target `100.0`; this wave deliberately records the
measured `53.99 %` floor/target pair (below 100 %) and leaves the closed-low
target-100 policy decision to the final low-tier closure wave.

### Rejected alternatives

- *Delete or rename scenarios or weaken assertions to reach 100 %* — rejected;
  the contract stays truthful and all changes are additive bindings/tests.
- *Extend the CMake index for loop-generated probe names instead of relocating
  focused assertions* — rejected as unnecessary scope; moving focused assertions
  into already-indexed tests keeps the scanner sound and fail-closed.
- *Add a second-source local/CI parity checker with duplicated thresholds* —
  rejected; one ratchet/configuration authority plus duplicate-literal guards is
  the settled design.
- *Re-tier low capabilities, lower floors/budgets, or force smaller `-j`
  parallelism* — rejected; floors only rise, test-size ceiling stays 0, and
  heavy verification runs sequentially at `-j 64`.
