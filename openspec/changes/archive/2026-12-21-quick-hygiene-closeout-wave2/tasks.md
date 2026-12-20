# Tasks

Spec/tooling/docs/archive bookkeeping only: no production, test, CMake,
coverage-exclusion, compile-budget or ratchet-floor edits. Keep all existing
scenario annotations and the 433-row scenario map unchanged. No new ADR.

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD 54045e3`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 525 requirements, 4 350 scenarios, 67 ADRs, 348 archived changes; no active
  changes. Scenario map is 433 data rows / 433 unique annotations; global share
  433 / 4 350 = 9.95 % (floor 9.95), residual 3 917; 61 ratchet gates; duplicate
  heading scan = 0. Confirm archived `2026-12-21-test-cycle-performance` fails
  `--check-change-facts` with `archived_changes: expected after 347, actual
  348` and has no `amendment.md`.

## 1. Duplicate-heading rejection gate and spec delta

- [x] 1.1 In `cmake/gen_scenario_map.py`, add duplicate-heading detection over
  the parsed `capability -> [scenario names]` map (e.g. via a helper called by
  `build()`): for each duplicate name in a capability append error
  `scenario: duplicate scenario heading <capability>#<heading> (<count>
  occurrences)`; both `--root .` and `--check` must exit 1 on it. Keep map
  schema and existing validation untouched. Extend `--self-test` to duplicate
  `core/result#Success is representable` in a temporary fixture, assert the
  error includes capability/heading/count, restore the fixture and verify all
  existing self-test cases still pass; update the success message to mention
  duplicate headings.
- [x] 1.2 Add the MODIFIED requirement delta at
  `openspec/changes/quick-hygiene-closeout-wave2/specs/quality/definition-of-done/spec.md`
  (`Capabilities are bound to tests and scenario binding ratchets`): append
  uniqueness sentence and `Duplicate scenario heading fails` scenario while
  copying the five existing scenarios verbatim. Run `openspec validate
  quick-hygiene-closeout-wave2 --strict`; main spec still has 1 525
  requirements and gains one scenario (4 350 → 4 351 after sync/archive).
- [x] 1.3 Run `python3 cmake/gen_scenario_map.py --self-test` and `--root .
  --check`: expect 433 bound scenarios, 9.95 % share (433 / 4 351 = 9.9517 %
  after spec update), all scopes within floors, zero unknown/duplicate
  headings; `quality/scenario-map.tsv` remains 433 data rows (header + 433);
  `quality/ratchet.tsv` remains 61 gates unchanged.

## 2. Archive amendment and documentation sync

- [x] 2.1 Create `openspec/changes/archive/2026-12-21-test-cycle-performance/amendment.md`
  (append-only): include `Date: 2026-12-21`, a `Status:` line, a structured
  line `archived_changes: 348`, and prose that the archived change closed with
  `archived_changes 346 → 347` and the follow-up
  `disambiguate-remaining-scenario-headings` raised the tree total to 348; all
  other archived facts remain unchanged (modules 19, headers 620 = 567 + 53,
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 525,
  scenarios 4 350, ADRs 67). Add an exact `amendment.md` reference and a short
  post-archive note near the expected-facts section of that archive's
  `proposal.md`, `design.md` and `tasks.md`; do not alter historical
  implementation text otherwise. Verify `python3
  cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/archive/2026-12-21-test-cycle-performance` passes.
- [x] 2.2 Sync active traceability prose to final counts **4 351 scenarios /
  433 / 4 351 = 9.95 % / residual 3 918** (do not rewrite historical ADRs
  0063–0067):
  - `docs/agents/quality-gates.md` scenario-binding section: update wave-2
    paragraph and duplicate-free note to 4 351/9.95/residual 3 918; add that
    duplicate `Scenario:` headings within one capability now fail
    `gen_scenario_map.py --check` (self-test covered);
  - `docs/architecture.md` traceability row;
  - `docs/project-overview.md` Traceability row;
  - `docs/project-overview-rus.md` all traceability occurrences (table rows,
    weakness paragraph, section «Ближайшая цель»);
  - `docs/project-brief.md` Traceability paragraph;
  - `quality/traceability.tsv` `quality/definition-of-done` note (433 / 4 351,
    residual 3 918, duplicate-heading gate); keep tests list intact.
- [x] 2.3 Regenerate `docs/project-overview-rus.doc` with `python3
  scripts/regenerate-rus-docs.py`; add `## Unreleased —
  quick-hygiene-closeout-wave2` to `CHANGELOG.md` recording the archive
  amendment, duplicate-heading gate + spec scenario, doc sync to 4 351/9.95 %
  and unchanged map/ratchet/ADRs.

## 3. Verification, archive and facts

- [x] 3.1 Run sequentially: `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  quick-hygiene-closeout-wave2 --strict`, and `openspec validate --archived
  --strict` (348 passed / 0 failed before this change is archived).
- [x] 3.2 Check `git diff --name-status` contains only `cmake/gen_scenario_map.py`,
  the amended archive files, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-overview*.md` (+ `.doc`),
  `docs/project-brief.md`, `quality/traceability.tsv`, `CHANGELOG.md` and this
  change's artifacts (no `include/`, `src/`, `tools/`, `tests/`, CMake,
  coverage-exclusion/compile-budget/ratchet/map-row edits). If any
  C++/test/CMake file appears unexpectedly, stop and run the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` before archiving.
- [x] 3.3 Run `graphify update .`, archive the change, run `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean) and
  verify facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools
  20, capabilities 198, requirements 1 525, ADRs 67 unchanged; scenarios
  4 350 → 4 351, archived changes 348 → 349. Run `--check-change-facts` on
  archived `test-cycle-performance` (amended) and on archived
  `2026-12-21-quick-hygiene-closeout-wave2`. Confirm `openspec list` empty and
  `git status` clean after commit.

**Post-archive amendment:** the later `archive-amendment-closeout` archive raised `archived_changes` to 350; see [amendment.md](amendment.md).
