# Design

## Context

Baseline `HEAD a744df3` (2026-12-21) is clean with no active changes. Facts:
modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249, CLI tools
20, capabilities 198, requirements 1 525, scenarios 4 351, ADRs 67, archived
changes 349.

Recent archives:
- `2026-12-21-test-cycle-performance`: has `amendment.md`; passes
  `--check-change-facts` as `amended: scenarios, archived_changes`.
- `2026-12-21-quick-hygiene-closeout-wave2`: expected after matches actual
  (`after matches`).
- `2026-12-21-disambiguate-remaining-scenario-headings`: fails with
  `scenarios` (expected 4350, actual 4351) and `archived_changes` (expected
  348, actual 349); no `amendment.md` and no reference.

`check_architecture_docs.py` amendment validation requires:
- `amendment.md` present, non-empty;
- a line matching `^Date:\s*\d{4}-\d{2}-\d{2}\s*$`;
- a line matching `^Status:\s*\S`;
- a structured start-of-line fact line `<fact>: <actual>` (optional bullet /
  backticks/bold; underscores or spaces; exact actual integer) for every
  mismatched fact (`scenarios: 4351`, `archived_changes: 349`);
- an exact `amendment.md` token referenced from at least one of the archived
  change's `proposal.md`, `design.md` or `tasks.md`.

## Goals / Non-Goals

**Goals:**

- Make `--check-change-facts` pass for
  `openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings`
  via an append-only amendment recording `scenarios: 4351` and
  `archived_changes: 349`.
- Document the repeat-prevention rule in
  `docs/agents/quality-gates.md` so future archives amend affected previous
  archives in the same commit.
- Keep all historical implementation text and facts unchanged other than the
  amendment/reference notes; no spec/code/test/ratchet/map edits; no new ADR.

**Non-Goals:**

- No production/test/CMake/spec/coverage/compile-budget/scenario-map/ratchet
  changes.
- No new annotation bindings or traceability waves; no rewrite of historical
  ADRs or unrelated archived changes.
- No heavy coverage/matrix rerun (no C++/test changes expected).

## Decisions

### D1. Exact amendment content for `disambiguate-remaining-scenario-headings`

Create `openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings/amendment.md`:

```
# Amendment

Date: 2026-12-21
Status: Append-only correction record; historical implementation text unchanged.

## Post-archive fact correction

This change closed with `scenarios` 4350 and `archived_changes` 348. The
follow-up change `quick-hygiene-closeout-wave2` added the duplicate-heading
uniqueness scenario (main spec scenarios 4350 -> 4351) and archived after it
(archived_changes 348 -> 349), so the archived-facts contract now expects:

scenarios: 4351
archived_changes: 349

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, ADRs 67.
```

Append an exact reference note to the archived change's `proposal.md`,
`design.md` and `tasks.md` near the expected-facts/verification text, e.g.:

`**Post-archive amendment:** later tree totals after `quick-hygiene-closeout-wave2` are `scenarios` 4 351 and `archived_changes` 349; see [amendment.md](amendment.md).`

Do not change `expected-facts.tsv` or historical implementation lines.

### D2. Close-out process rule in `docs/agents/quality-gates.md`

Append item 7 under `Archive facts verification`:

7. **Successor archive check:** at each close-out/archive, run
   `python3 cmake/check_architecture_docs.py --root . --check-change-facts`
   on the immediately preceding archived change(s) whose `after` facts are
   affected by the new archive (at minimum the previous archive, plus any
   recent archive whose `scenarios`/`requirements`/`archived_changes`
   after-values moved). If drift exists, add an append-only `amendment.md` to
   the affected archive with `Date:`, `Status:`, structured `<fact>: <actual>`
   lines for every mismatched key, and an exact `amendment.md` reference from
   its `proposal.md`/`design.md`/`tasks.md`, all in the same commit as the new
   archive; verify both with `--check-change-facts`. The fast
   `scripts/run-quality-gates.sh` ladder deliberately does not invoke archived
   checks, so close-out must run this explicitly and never leave a stale tail.

No new ADR: this is existing amendment policy already recorded in
`quality-gates.md`, made explicit operationally; no thresholds/budgets/policy
semantics change.

### D3. Verification and archive

- `openspec validate archive-amendment-closeout --strict` (`skip_specs`).
- `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings`
  → amended `scenarios, archived_changes`, exit 0; also re-run for
  `2026-12-21-test-cycle-performance` and
  `2026-12-21-quick-hygiene-closeout-wave2`.
- `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`,
  `openspec validate --archived --strict` (349 passed / 0 failed before
  archive).
- No C++/test/CMake changes expected; if any appear unexpectedly, stop and run
  the canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- Archive this change, run `python3 cmake/check_architecture_docs.py --root .
  --write` twice (second clean), check `--check-change-facts` on archived
  `archive-amendment-closeout`; expected all facts unchanged except
  `archived_changes 349 → 350`.

**Post-archive amendment:** later `scenario-traceability-wave3` totals are `adrs` 68 and `archived_changes` 351; see [amendment.md](amendment.md).
