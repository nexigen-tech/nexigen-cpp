# Design

## Context

See `proposal.md` — Why. Current `HEAD 9aeecdca` (ADR 0134) has 18 modules,
534 headers (480 public + 54 detail), 274 `source_cpp`, 22 CLI, 248
capabilities, 1,908 requirements, 5,860 scenarios, 133 ADRs, 425 archived
changes; no active changes; static gates and strict validations pass. Two
record-integrity defects remain:

- `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
  has `before` `248/1908/5860/133/424` instead of original pre-change
  `247/1903/5840/132/424` (structural facts `18/534/480/54/274/22` were
  unchanged and already correct); `after` is correct `248/1908/5860/133/425`.
- `tests/quality/documentation_integrity_test.py` (496 lines, 20 annotations)
  fails 1 of 20 after archive: `test_other_historical_archives_stay_frozen`
  runs `git diff --name-only b2fba659 -- openspec/changes/archive`, which now
  lists every file added in `2026-12-29-docs-record-integrity/`, not only the
  previously authorized `retire-nexigen-hub/expected-facts.tsv` modification.
  The recorded matrix summary (190/340 tests, 1,213 s) predates the archive
  commit, so current `HEAD` has no fresh full-matrix PASS evidence.

## Goals / Non-Goals

**Goals:**

- Restore the archived `docs-record-integrity` baseline `before` column and
  record the one-time repair in ADR 0135 without altering its `after` facts or
  any other archive.
- Fix the post-archive guard test with a modified-files-only archive diff,
  assert both repaired archive baseline tables, update current facts/ledger
  expectations, and keep the test ≤500 lines with exactly 20 annotations and
  both CTest registrations green after archive.
- Synchronize `quality/documentation-integrity` main spec, ADR index/docs/
  quality-gate prose and generated facts; refresh the sequential matrix at
  final `HEAD` and record one clean final ledger wave (895 → 989 rows, no
  preflight).
- No production C++/header/source/target/runtime/schema/contract/budget/floor
  changes; all structural facts stay unchanged.

**Non-Goals:**

- Do not redesign archive-fact checking or weaken after/amendment/ledger
  validation; do not delete historical ledger rows or change successor policy.
- Do not add a new capability or requirements/scenarios (existing
  `quality/documentation-integrity` 5 requirements / 20 scenarios stays).
- Do not fix unrelated engineering debt (stale `quality/release-bar.tsv`,
  report-only test-cycle overruns, 12th namespace exception) in this change.

## Decisions

### D1. Restore the archived `docs-record-integrity` baseline with ADR 0135

Edit only `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
`before` rows for the four values that were rewritten: capabilities 248→247,
requirements 1908→1903, scenarios 5860→5840, adrs 133→132; keep modules 18,
headers 534/480/54, source_cpp 274, cli_tools 22, archived_changes 424 and the
whole `after` column (18/534/480/54/274/22/248/1908/5860/133/425). Add
`docs/adr/0135-repair-record-integrity-closeout.md` (Accepted, 2026-12-29)
containing the exact corrected table, why the failure occurred (active
before-column rewrite enforced by current active facts gate), the post-archive
test bug/fix, the verification rerun, rejected alternatives (ignore baseline,
loosen archived after check, rewrite all archives), and the read-only guard
that prevents silent recurrence in this capability's test. No other archive
file changes. Alternative: leave `before` as post-change and add commentary —
rejected because the archived table is the authoritative delta record.

### D2. Fix the post-archive test without weakening archive freeze

In `tests/quality/documentation_integrity_test.py`:

- `test_other_historical_archives_stay_frozen` changes
  `git diff --name-only b2fba659 -- openspec/changes/archive` to
  `git diff --name-only --diff-filter=M b2fba659 -- openspec/changes/archive`
  so newly added archive directories (including this change's own archive)
  are ignored while modifications/deletions of pre-existing archived records
  remain caught. It still expects exactly the authorized
  `2026-12-29-retire-nexigen-hub/expected-facts.tsv` modification.
- Add assertions for the archived `docs-record-integrity` before/after table
  (before 18/534/480/54/274/22/247/1903/5840/132/424; after
  .../248/1908/5860/133/425), and retain the baseline rewrite fixture rejection
  for both repaired archives (parametrized/loop over the two tables).
- Update current facts assertions to `adrs=134`, `archived_changes=426 when
  archived else 425`; update ledger expectations to 989 rows with 93
  `docs-record-integrity`, 94 `fix-record-integrity-closeout` and 92
  `retire-nexigen-hub` rows (all other counts/floors unchanged).
- Keep the file ≤500 lines and exactly 20 `@scenario
  quality/documentation-integrity#...` annotations (condense helper lines if
  needed while preserving all assertions); keep both Python CTest branches,
  quality label, timeout 120, skip-77. Update `docs/agents/quality-gates.md`
  archive-facts prose to note the second repaired baseline and new ledger count.

Alternative: delete the freeze test or filter only own archive — rejected
because deleting weakens the check and filtering only own name would still
fail on future added archives; `--diff-filter=M` is precise and future-proof.

### D3. Spec and docs synchronization

MODIFY the existing `quality/documentation-integrity` capability deltas in
place (no new capability; all 5 requirements / 20 scenarios retain exact
headings and counts): requirement 1 covers both repaired baselines and the
`--diff-filter=M` freeze check; requirement 2 records current 989-row ledger
with 93/94 final successor snapshots and zero preflight; requirement 3 keeps
current post-hub/post-ADR-0134 prose and 248/248/68/4065 registry values;
requirement 4 includes ADR 0135 accepted/indexed and passing post-archive test;
requirement 5 records facts 18/534/480/54/274/22/248/1908/5860/134/426 and
fresh matrix verification.

Update ADR index/refinement log, `CHANGELOG.md`, `AGENTS.md`,
`openspec/config.yaml`, `docs/agents/quality-gates.md`, `README.md`/glossary if
facts regions or wording require, and regenerate generated facts regions with
`check_architecture_docs.py --root . --write` plus quality summary with
`check_quality_gates_docs.py --root . --write` if needed. `docs/project-overview-rus.doc`
is regenerated only if its tracked Markdown source changes (architecture facts
regions change with ADR/archived counts); use existing conversion workflow if
required. No Mermaid diagram/module table changes are expected because module
and header facts stay unchanged; verify `check_architecture_docs.py` and docs
links. No include/ header is edited, so no Doxygen updates are expected; if any
touched, follow `/// @brief/@param/@return/@tparam`.

### D4. Facts and single-pass closeout

No production or spec requirement/scenario count changes: capabilities 248,
requirements 1908, scenarios 5860, modules 18, headers 534/480/54, source_cpp
274, CLI 22 stay unchanged. New ADR 0135 changes `adrs` 133→134; archive
changes `archived_changes` 425→426. Risk rows stay 248
(critical=103;standard=95;low=50), ratchet rows 68, scenario map 4065/5860,
and all floors/budgets stay unchanged (no ratchet rows change).

Staging order avoids another preflight wave: keep the implementation commit
fact-neutral (test fix + docs/prose edits that do not add ADR or archive), or
make one final commit containing the ADR/spec sync, archive move, generated
facts, and exactly one ledger closeout wave. At final archive commit:

```
python3 cmake/record_archive_fact_corrections.py --root . --write \
  --successor fix-record-integrity-closeout --date 2026-12-29
```

Current 895 ledger rows comprise 802 retained history + 93
`docs-record-integrity`; 94 existing archived changes with expected-facts now
mismatch `adrs` 134 and `archived_changes` 426 (the new archive's own after
matches), so the helper appends 94 final rows → **989 data rows**, with zero
preflight rows and all successors resolving to archives. Verify one snapshot
per unresolved archive, no duplicate successor/date keys, and historical
archives unchanged except the two authorized baseline repairs (retire already
done in ADR 0134; docs change done here).

### D5. Verification and no runtime impact

No production C++/header/target/binary changes; no concurrent/atomic/layout
code, no `alignas(64)`, shard sizing or `std::memory_order` changes; latency
and memory impact zero. Run full sequential `-j 64` verification after the fix:
`scripts/run-quality-gates.sh`, strict validations, targeted
`documentation_integrity_test.py`, `archive_fact_corrections_test.py`,
`architecture_docs_gate_test.py`, `retire_nexigen_hub_test.py`, `--tier ci`,
both coverage tiers, and `scripts/run-test-matrix.sh -j 64`. If fresh matrix
wall/scope values differ from the current 1213 s baseline, update TODO residual
values and the test's documented tokens/ADR 0135 verification note together so
tests and active evidence match; never rerun partial/stale matrix claims.

## Risks / Trade-offs

- **Edited archive file** → Only one archived baseline is corrected under ADR
  0135; explicit test asserts its before/after values; `--diff-filter=M`
  prevents unrelated archive edits; all other archives remain byte-identical.
- **Git-dependent test** → `--diff-filter=M b2fba659 -- archive` still ignores
  added archives and catches modifications/deletions; if baseline unavailable
  the existing skip remains; failed `test_other_historical_archives_stay_frozen`
  is directly verified in both active/archived states.
- **Fresh matrix changes TODO numbers** → Run full sequential matrix after fix;
  if values change, synchronize TODO/test/ADR 0135 evidence (never keep stale
  hardcoded matrix numbers).
- **Ledger growth** → One final wave adds exactly 94 rows (895→989) with
  resolvable successor and zero preflight; no compaction/weakening.
- **Fresh facts drift** → Stage ADR/archive/facts/ledger together; regenerate
  generated facts regions and summary; verify strict/spec/archive checks.

## Migration Plan

1. Confirm clean `9aeecdca` baseline and reproduce the failing
   `test_other_historical_archives_stay_frozen` (1 failure) + restore source
   before values from change artifact/history (`247/1903/5840/132/424`).
2. Repair archived `docs-record-integrity` expected-facts and fix
   `documentation_integrity_test.py` (`--diff-filter=M`, own baseline guards,
   updated facts/ledger counts, ≤500 lines/20 annotations).
3. Add ADR 0135 and sync docs/main spec/generated facts; run static and targeted
   tests, fresh sequential CI/matrix/coverage; if matrix numbers shift update
   TODO/test/ADR evidence.
4. Archive `fix-record-integrity-closeout`, append one final ledger wave
   (94 rows, total 989), verify final facts 18/534/480/54/274/22/248/1908/
   5860/134/426, `graphify update .`, clean committed tree; rollback is revert
   (no runtime/data migration).

## Open Questions

None. Scope is limited to the two documented record-integrity defects and their
verification/tooling records.
