# Design

## Context

Baseline `HEAD 54045e3` (2026-12-21) is clean with no active changes. Facts:
modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249, CLI tools
20, capabilities 198, requirements 1 525, scenarios 4 350, ADRs 67, archived
changes 348. Scenario map has 433 data rows / 433 unique annotations; global
share 433 / 4 350 = 9.95 % (floor 9.95), residual 3 917; 61 ratchet gates.
There are **0 duplicate scenario headings** across all capabilities.

Two bookkeeping debts are visible:
- Active docs still state `433 / 4 348 = 9.96 %` / residual `3 915`
  (`docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-overview*.md`, `docs/project-brief.md`,
  `quality/traceability.tsv`), because `test-cycle-performance` added one
  requirement and two scenarios without updating every prose copy.
- Archived `2026-12-21-test-cycle-performance` fails
  `--check-change-facts` on `archived_changes` (expected 347, actual 348)
  because `disambiguate-remaining-scenario-headings` archived after it; it has
  no `amendment.md`.

In addition, `cmake/gen_scenario_map.py` currently parses heading lists with
duplicates and only deduplicates annotation rows; it does not reject duplicate
`Scenario:` headings inside a capability.

## Goals / Non-Goals

**Goals:**

- Add a structured `archived_changes: 348` amendment to archived
  `test-cycle-performance` and reference it, so `--check-change-facts` passes.
- Enforce duplicate scenario-heading rejection in `gen_scenario_map.py`
  (`--root .` and `--check`) with self-test coverage and the normative
  `quality/definition-of-done` scenario; total scenarios become 4 351.
- Sync active docs and `quality/traceability.tsv` to the final state
  (4 351 scenarios, 433 / 4 351 = 9.95 %, residual 3 918); regenerate the
  Russian `.doc`.
- Keep `quality/scenario-map.tsv` at 433 data rows and all 61 ratchet rows
  unchanged (share 9.9517 % remains above floor 9.95).

**Non-Goals:**

- No production/test/CMake/coverage/compile-budget changes; no new ADR.
- No rewrite of historical ADRs 0063–0067; they remain dated records.
- No new annotation bindings, no ratchet floor changes, no new module rows.
- No heavy coverage/matrix rerun unless unexpected C++/test files appear.

## Decisions

### D1. Duplicate-heading gate in `cmake/gen_scenario_map.py`

In `build()` (or a helper called there), after `known = scenarios(root)` loop
over capabilities and count scenario names (e.g. `Counter`); for every name
with count > 1 append an error:

```
scenario: duplicate scenario heading <capability>#<heading> (<count> occurrences)
```

Errors feed both `--root .` regeneration and `--check` and cause exit 1 before
the success line; the map schema (`capability, scenario, test, source, line`)
and existing checks stay unchanged. Extend `--self-test`:

1. save the fixture `core/result` spec;
2. append a duplicate `#### Scenario: Success is representable` heading;
3. call `evaluate(root, check=False)` and require the duplicate error names
   `core/result#Success is representable` and occurrence count `2`;
4. restore the fixture and confirm the existing pass cases still pass.
Also update the self-test success message to mention duplicate headings.

### D2. Spec delta for uniqueness

Modify `Capabilities are bound to tests and scenario binding ratchets` in
`specs/quality/definition-of-done/spec.md`: append the sentence
"Scenario headings SHALL be unique within each capability; a duplicate
`Scenario:` heading SHALL fail the scenario-map gate naming the capability,
heading and occurrence count." Keep all five existing scenarios verbatim and
add `Duplicate scenario heading fails` (`WHEN` a capability spec contains two
`Scenario:` headings with the same title; `THEN` the gate exits non-zero naming
capability, heading and count). This adds one scenario (4 350 → 4 351) without
changing requirements (1 525) or capabilities (198).

### D3. Docs and archive amendment

- Create `openspec/changes/archive/2026-12-21-test-cycle-performance/amendment.md`
  with `Date: 2026-12-21`, `Status: Append-only correction record ...`, a
  structured start-of-line entry `archived_changes: 348`, and prose stating
  that all other archived facts are unchanged (modules 19, headers 620 = 567 +
  53, `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 525,
  scenarios 4 350, ADRs 67). Add an exact `amendment.md` reference and
  post-archive note to its `proposal.md`, `design.md` and `tasks.md` (near the
  expected-facts lines). Run `check_architecture_docs.py --check-change-facts`
  on that archive.
- Update active traceability prose to final values (after the new scenario):
  **4 351 scenarios, 433 / 4 351 = 9.95 % (9.9517 %), residual 3 918**:
  - `docs/agents/quality-gates.md` scenario-binding section: wave-2 paragraph
    stats (`433 / 4 351`, floor 9.95, residual 3 918), duplicate-free note
    (`4 351 scenario headings`), and a sentence that duplicate headings within
    one capability fail `gen_scenario_map.py --check` (self-test covered);
  - `docs/architecture.md` traceability row, `docs/project-overview.md`,
    `docs/project-overview-rus.md` (all traceability occurrences + weakness
    summary), `docs/project-brief.md` traceability paragraph;
  - `quality/traceability.tsv` `quality/definition-of-done` note (433 / 4 351,
    9.95 %, residual 3 918, duplicate-heading gate).
  Leave historical ADRs 0063–0067 unchanged.
- Regenerate `docs/project-overview-rus.doc` via
  `python3 scripts/regenerate-rus-docs.py`.
- Add `CHANGELOG.md` entry `## Unreleased — quick-hygiene-closeout-wave2`.

### D4. Verification

- `openspec validate quick-hygiene-closeout-wave2 --strict`.
- `python3 cmake/gen_scenario_map.py --self-test`; `--root . --check`
  (433 bindings, share 9.95 %, all floors green; 0 duplicate headings).
- `python3 cmake/check_ratchet.py --root .` (61 gates),
  `check_traceability.py`, `check_architecture_docs.py --root .`,
  `check_docs_links.py`, `check_vocabulary.py`,
  `check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`.
- `--check-change-facts` on archived `test-cycle-performance` (amended) and
  after archive on `quick-hygiene-closeout-wave2`; `openspec validate
  --archived --strict` (348 passed / 0 failed before archive).
- No C++/test/CMake changes; no heavy coverage/matrix rerun unless such files
  appear unexpectedly. Archive, refresh facts with `check_architecture_docs.py
  --root . --write` twice clean; expected after: scenarios 4 351, archived
  changes 349, all other facts unchanged.

**Post-archive amendment:** the later `archive-amendment-closeout` archive raised `archived_changes` to 350; see [amendment.md](amendment.md).
