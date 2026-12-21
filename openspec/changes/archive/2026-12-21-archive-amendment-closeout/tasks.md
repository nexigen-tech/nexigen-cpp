# Tasks

Archive/docs/process correction only: no production, test, CMake, spec,
coverage-exclusion, compile-budget, scenario-map or ratchet-floor edits. Keep
all historical archived implementation text unchanged except the amendment
reference notes. No new ADR.

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD a744df3`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 525 requirements, 4 351 scenarios, 67 ADRs, 349 archived changes; no active
  changes. Confirm `--check-change-facts` on archived
  `2026-12-21-disambiguate-remaining-scenario-headings` fails with
  `scenarios` expected 4350/actual 4351 and `archived_changes` expected
  348/actual 349 and no amendment; `2026-12-21-test-cycle-performance` passes
  amended and `2026-12-21-quick-hygiene-closeout-wave2` matches.

## 1. Amend archived `disambiguate-remaining-scenario-headings`

- [x] 1.1 Create
  `openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings/amendment.md`
  (append-only) with `Date: 2026-12-21`, `Status:` line, structured
  start-of-line lines `scenarios: 4351` and `archived_changes: 349`, and prose
  that the change closed with `scenarios` 4350 / `archived_changes` 348 and the
  follow-up `quick-hygiene-closeout-wave2` added the duplicate-heading
  uniqueness scenario and archived after it; all other facts unchanged (modules
  19, headers 620 = 567 + 53, `source_cpp` 249, CLI tools 20, capabilities
  198, requirements 1 525, ADRs 67).
- [x] 1.2 Append a short exact `amendment.md` reference note to that archive's
  `proposal.md`, `design.md` and `tasks.md` near the expected-facts/close-out
  text; do not alter historical implementation lines or `expected-facts.tsv`.
- [x] 1.3 Verify `python3 cmake/check_architecture_docs.py --root .
  --check-change-facts openspec/changes/archive/2026-12-21-disambiguate-remaining-scenario-headings`
  exits 0 reporting `amended: scenarios, archived_changes`; also verify
  `2026-12-21-test-cycle-performance` (amended) and
  `2026-12-21-quick-hygiene-closeout-wave2` still pass.

## 2. Close-out process rule and changelog

- [x] 2.1 Append item 7 «Successor archive check» to
  `docs/agents/quality-gates.md` (`Archive facts verification`, after item 6):
  at each archive run `--check-change-facts` on the immediately preceding
  archived change(s) whose `after` facts are affected (at minimum the previous
  archive; also any recent archive whose `scenarios`/`requirements`/
  `archived_changes` after-values moved); if drift exists, add an append-only
  `amendment.md` with `Date:`, `Status:`, structured `<fact>: <actual>` lines
  for every mismatched key and exact `amendment.md` references in the old
  change's `proposal.md`/`design.md`/`tasks.md` in the same commit as the new
  archive; verify with `--check-change-facts`. Note the fast
  `scripts/run-quality-gates.sh` does not check archived facts explicitly, so
  close-out must do it.
- [x] 2.2 Add `## Unreleased — archive-amendment-closeout` to `CHANGELOG.md`
  recording the amendment (`scenarios: 4351`, `archived_changes: 349`), the
  new process rule, unchanged code/spec/map/ratchet/facts (except
  `archived_changes 349 → 350` on archive), and verification.

## 3. Verification and archive

- [x] 3.1 Run sequentially: `python3
  cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  archive-amendment-closeout --strict`, and `openspec validate --archived
  --strict` (349 passed / 0 failed before this change is archived).
- [x] 3.2 Confirm `git diff --name-status` contains only the amended archive
  files, `docs/agents/quality-gates.md`, `CHANGELOG.md` and this change's
  artifacts (no `include/`, `src/`, `tools/`, `tests/`, CMake, specs,
  coverage-exclusion/compile-budget/ratchet/map edits). If any C++/test/CMake
  file appears unexpectedly, stop and run the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` before archiving.
- [x] 3.3 Run `graphify update .`, archive the change, run `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean) and
  verify facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools
  20, capabilities 198, requirements 1 525, scenarios 4 351, ADRs 67 unchanged;
  archived changes 349 → 350. Run `--check-change-facts` on archived
  `archive-amendment-closeout` (after matches) and re-confirm the three
  preceding archives (amended/matching). Confirm `openspec list` empty and
  `git status` clean after commit.

**Post-archive closure:** archived as `2026-12-21-archive-amendment-closeout`
at 350 archived changes; all four final `--check-change-facts` runs pass
(`archive-amendment-closeout` after matches; the three preceding archives
carry append-only amendments recording `archived_changes: 350`).

**Post-archive amendment:** later `scenario-traceability-wave3` totals are `adrs` 68 and `archived_changes` 351; see [amendment.md](amendment.md).
