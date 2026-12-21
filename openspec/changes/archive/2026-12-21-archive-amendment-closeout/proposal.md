# Proposal

## Why

One archived-change fact mismatch remains after `quick-hygiene-closeout-wave2`:

```
python3 cmake/check_architecture_docs.py --root . --check-change-facts \
  openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings
```

fails with two mismatches:

- `scenarios`: expected after 4 350, actual **4 351** (the follow-up
  `quick-hygiene-closeout-wave2` added the duplicate-heading uniqueness
  scenario);
- `archived_changes`: expected after 348, actual **349** (the follow-up itself
  archived after it).

There is no `amendment.md` in that archive. By contrast,
`2026-12-21-test-cycle-performance` already carries a valid amendment covering
its later `scenarios`/`archived_changes` drift, and
`2026-12-21-quick-hygiene-closeout-wave2` matches exactly. The process rule in
`docs/agents/quality-gates.md` (`Archive facts verification`) currently
describes amendment format but does not explicitly require re-checking the
immediately preceding archived change at each close-out, which is how this tail
was missed.

Baseline on clean `HEAD a744df3` (2026-12-21): 19 modules, 620 headers (567
public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525
requirements, 4 351 scenarios, 67 ADRs, 349 archived changes; no active changes.

## What Changes

- **Add an append-only `amendment.md` to archived
  `2026-12-21-disambiguate-remaining-scenario-headings`** with:
  - `Date: 2026-12-21`;
  - a `Status:` line describing the append-only correction;
  - structured start-of-line fact entries `scenarios: 4351` and
    `archived_changes: 349`;
  - prose that this change closed with `scenarios 4350` / `archived_changes
    348`, and the follow-up `quick-hygiene-closeout-wave2` added the
    duplicate-heading uniqueness scenario and archived, raising the tree totals
    to 4 351 scenarios / 349 archived changes; all other archived facts remain
    unchanged (modules 19, headers 620 = 567 + 53, `source_cpp` 249, CLI tools
    20, capabilities 198, requirements 1 525, ADRs 67).
  Add an exact `amendment.md` reference and a short post-archive note to that
  archive's `proposal.md`, `design.md` and `tasks.md`; do not rewrite its
  historical implementation text. Verify
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings`
  passes (reports the amended keys and exits 0).
- **Add the close-out process rule to `docs/agents/quality-gates.md`
  (`Archive facts verification`)** as item 7: before/at archiving a new change,
  run `--check-change-facts` on the immediately preceding archived change(s)
  whose `expected-facts.tsv` is affected by the new archive (at minimum the
  previous archive, plus any recent archive whose `scenarios`/`requirements`/
  `archived_changes` after-values moved); if a drift exists, add an append-only
  `amendment.md` in the same commit as the new archive, reference it from the
  old change's `proposal.md`/`design.md`/`tasks.md`, and verify both archives
  with `--check-change-facts`. Never leave a stale previous archive tail or
  rely on the fast `scripts/run-quality-gates.sh` to detect it (it intentionally
  does not run archived checks).
- **Record the close-out in `CHANGELOG.md`** and run the static/docs/archive
  gates. No production, test, CMake, spec, ratchet, map, coverage-exclusion,
  compile-budget or new-ADR changes; `.openspec.yaml` sets `skip_specs: true`
  because this is an archive/docs/process-only correction.

## Capabilities

### Modified Capabilities

None. The change only adds an archive amendment, its references, a documented
close-out rule and changelog; no OpenSpec requirement or scenario text changes.
`.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Files:**
  `openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings/{amendment.md,proposal.md,design.md,tasks.md}`,
  `docs/agents/quality-gates.md`, `CHANGELOG.md`.
- **No production/test/build edits:** no `include/`, `src/`, `tools/`,
  `tests/`, `openspec/specs/`, CMake, targets, coverage exclusions, compile
  budgets, scenario-map rows or ratchet floors change.
- **Gates:** `openspec validate archive-amendment-closeout --strict`;
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings`
  (after amendment) and for `2026-12-21-test-cycle-performance` and
  `2026-12-21-quick-hygiene-closeout-wave2`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `openspec validate --archived --strict`
  (349 passed / 0 failed before this change is archived). No C++/test changes
  expected; if any appear unexpectedly, stop and run the canonical eight-cell
  matrix before archiving.
- **Expected facts after archive (baseline current):** all facts unchanged
  (modules 19, headers 620 = 567 + 53, `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 525, scenarios 4 351, ADRs 67) except
  `archived_changes 349 → 350`.

**Post-archive amendment:** later `scenario-traceability-wave3` totals are `adrs` 68 and `archived_changes` 351; see [amendment.md](amendment.md).
