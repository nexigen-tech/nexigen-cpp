# Proposal

## Why

Two small governance/cleanup gaps remain after `test-cycle-performance` and
`disambiguate-remaining-scenario-headings`:

1. **Stale traceability prose and an unamended archive.**
   - Active docs still quote the pre-`test-cycle-performance` denominator:
     `433 / 4 348 = 9.96 %`, residual `3 915`, in
     `docs/agents/quality-gates.md` (wave-2 paragraph),
     `docs/architecture.md`, `docs/project-overview.md`,
     `docs/project-overview-rus.md`, `docs/project-brief.md` and
     `quality/traceability.tsv`. Current facts are 4 350 scenarios
     (`scenarios: 4350`); after adding the uniqueness scenario below the final
     value is 4 351.
   - `python3 cmake/check_architecture_docs.py --root . --check-change-facts
     openspec/changes/archive/2026-12-21-test-cycle-performance` fails with
     `archived_changes: expected after 347, actual 348` because the follow-up
     disambiguation change archived after it; no `amendment.md` exists.
2. **Duplicate-heading uniqueness is not mechanically enforced.** The duplicate
   scan is clean (`0 duplicate scenario headings` across 4 350 keys), but
   `cmake/gen_scenario_map.py --check` still accepts duplicate `Scenario:`
   headings in one capability and silently counts/deduplicates them. A small
   gate self-test will prevent the problem fixed by ADR 0067 from returning.

Baseline on clean `HEAD 54045e3` (2026-12-21): 19 modules, 620 headers (567
public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525
requirements, 4 350 scenarios, 67 ADRs, 348 archived changes; no active changes.
`quality/scenario-map.tsv` has 433 data rows / 433 unique annotations
(433 / 4 350 = 9.95 %, floor 9.95, residual 3 917); `quality/ratchet.tsv` has
61 accepted gates.

## What Changes

- **Sync active documentation and traceability metadata to the final counts.**
  After adding the uniqueness scenario, the authoritative totals are 1 525
  requirements, **4 351 scenarios**, bound **433 / 4 351 = 9.95 %** (9.9517 %,
  floor 9.95), residual **3 918**, 67 ADRs, 349 archived changes. Update:
  - `docs/agents/quality-gates.md` scenario-binding section: wave-2/current
    stats (`433 / 4 351 = 9.95 %`, residual 3 918), duplicate-free note
    (4 351 headings), and the new duplicate-heading rejection rule;
  - `docs/architecture.md` traceability row, `docs/project-overview.md`,
    `docs/project-overview-rus.md` (+ regenerate paired `.doc`),
    `docs/project-brief.md` current traceability prose;
  - `quality/traceability.tsv` `quality/definition-of-done` note (433 / 4 351,
    residual 3 918, duplicate-heading gate).
  Historical ADRs 0063–0067 stay unchanged as dated records.
- **Add an append-only amendment to archived `test-cycle-performance`.**
  Create `openspec/changes/archive/2026-12-21-test-cycle-performance/amendment.md`
  with `Date:`, `Status:` and a structured `archived_changes: 348` fact entry
  (all other archived facts unchanged: modules 19, headers 620 = 567 + 53,
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 525,
  scenarios 4 350, ADRs 67); reference exact `amendment.md` from its
  `proposal.md`, `design.md` and `tasks.md`. Re-run `--check-change-facts` on
  that archived change.
- **Reject duplicate scenario headings mechanically in
  `cmake/gen_scenario_map.py`.** In `build()` (or a shared parser helper), scan
  the parsed `scenario -> names` map and emit an error naming the capability,
  heading and occurrence count when a capability has duplicate
  `Scenario:` headings; fail both `--root .` and `--check` runs. Extend
  `--self-test` with a temporary duplicate-heading fixture (restore it after)
  and assert the error text; keep `quality/scenario-map.tsv` schema and all
  existing validation unchanged. Add the `quality/definition-of-done` MODIFIED
  requirement delta (uniqueness sentence + `Duplicate scenario heading fails`
  scenario; 4 350 → 4 351 scenario headings, 1 525 requirements unchanged).
  Regenerate/verify `quality/scenario-map.tsv` remains 433 rows; all 61 ratchet
  gates stay unchanged (433 / 4 351 = 9.95 % is above floor 9.95).
- **Record the close-out in `CHANGELOG.md`** (markdown-only; no production,
  test, map, ratchet, compile-budget or coverage-exclusion edits; no new ADR:
  the duplicate-heading policy is already recorded in ADR 0067 and this change
  only enforces it and fixes docs/archive bookkeeping).

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: scenario headings are unique per capability
  and duplicate headings fail `gen_scenario_map.py` naming capability, heading
  and count; existing binding/ratchet semantics stay unchanged.

## Impact

- **Files:** `cmake/gen_scenario_map.py`,
  `openspec/changes/quick-hygiene-closeout-wave2/specs/quality/definition-of-done/spec.md`,
  the amended archive
  `openspec/changes/archive/2026-12-21-test-cycle-performance/{amendment.md,proposal.md,design.md,tasks.md}`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ `.doc`),
  `docs/project-brief.md`, `quality/traceability.tsv`, `CHANGELOG.md`.
- **No production/test/build edits:** no `include/`, `src/`, `tools/`,
  `tests/`, CMake targets, coverage exclusions, compile budgets, scenario map
  rows, ratchet floors or `quality/test-cycle-budget.tsv` change.
- **Gates:** `openspec validate quick-hygiene-closeout-wave2 --strict`;
  `python3 cmake/gen_scenario_map.py --self-test` (including duplicate fixture)
  and `--root . --check` (433 bindings, 9.95 %, all scopes within floors,
  duplicate-heading scan 0); `python3 cmake/check_ratchet.py --root .` (61
  gates); `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and
  `--check-change-facts` for archived `test-cycle-performance` and this
  archived change; `check_docs_links.py`, `check_vocabulary.py`,
  `check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`,
  `openspec validate --archived --strict` (348 passed / 0 failed before this
  change is archived). No C++/test changes expected, so no heavy coverage/matrix
  rerun is required; if any C++/test/CMake change appears unexpectedly, stop
  and run the canonical eight-cell matrix before archiving.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 525, ADRs 67 unchanged; scenarios 4 350 → 4 351, archived
  changes 348 → 349.

**Post-archive amendment:** the later `archive-amendment-closeout` archive raised `archived_changes` to 350; see [amendment.md](amendment.md).
