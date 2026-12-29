# Design

## Context

See `proposal.md` — Why. Current archived state after `retire-nexigen-hub`
(`HEAD b2fba659`, ADR 0133): 18 modules, 534 headers (480 public + 54 detail),
274 `source_cpp`, 22 CLI tools, 247 capabilities, 1 903 requirements, 5 840
scenarios, 132 ADRs, 424 archived changes; no active OpenSpec changes; working
tree clean; strict specs 247/0, archived 424/0, architecture-docs and docs-links
green.

Residual documentation/specification/ADR debts found by the architecture
review:

1. `openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv`
   has post-change `before` values (`18/534/480/54/274/22/247/1903/5840/132/423`)
   instead of the baseline from its creation commit `676b5ea0`
   (`19/548/494/54/283/23/250/1942/5956/131/423`); `after` is correct
   (`18/534/480/54/274/22/247/1903/5840/132/424`). The archived record hides
   the retirement delta and makes `--check-change-facts` pass trivially.
2. `quality/archive-fact-corrections.tsv` has 894 data rows, including 92
   `retire-nexigen-hub-preflight` rows whose successor resolves to neither an
   active change nor an archived change name; those rows are superseded by the
   92 `retire-nexigen-hub` final rows. Parser validation validates only slug
   syntax, not successor existence; the remaining 802 rows have eight valid
   successors.
3. Active quality prose still contains pre-ADR-0133 current-state numbers:
   - `TODO.md` residual-risk section says 9/10 scopes OVER and matrix wall sum
     `1652 s` (actual `report_test_cycle.py` after hub removal: 5/10 OVER, wall
     sum `1213 s`, overbudget `debug-com 229/166`, `release-com 221/163`,
     `tsan-com 260/203`, `asan-com 267/195`, `coverage-com 384.27/327`);
   - `quality/traceability-risk.tsv` rows for
     `quality/public-surface-compression`,
     `quality/public-surface-retirement` and
     `quality/public-surface-exception-closure` say current 494 public / 548
     total (actual 480/534);
   - `quality/traceability.tsv` note for `quality/public-surface` says
     `at-most-494` (actual `at-most-480`);
   - historical snapshots in active old capability specs/ADRs and the archived
     change remain frozen by policy; only current/editorial prose is corrected.

## Goals / Non-Goals

**Goals:**

- Restore the one archived expected-facts baseline with an ADR-backed explicit
  repair and a regression guard, leaving every other historical record
  byte-identical.
- Make `quality/archive-fact-corrections.tsv` fail-closed on unresolved
  successors, remove its 92 superseded preflight rows, preserve append-only
  history/final snapshots/latest-row precedence, and keep both helper and
  parser in sync.
- Bring `TODO.md` and active traceability risk/notes to current post-hub truth
  without changing floors/rows/budgets.
- Add ADR 0134, capability `quality/documentation-integrity` (5 requirements /
  20 scenarios) and a dedicated ≤500-line test/CTest; close out records cleanly
  with exactly one final ledger wave.

**Non-Goals:**

- No production C++ header/source/target/runtime/COM/observer/tool change; no
  schema/platform/config contract change; no public-surface/budget/ratchet
  floor lowering or raising; no new build target or module.
- Do not rewrite old capability specs or ADRs that intentionally record
  historical counts; do not rewrite any other archived expected-facts file.
- Do not redesign the archived-fact current-tree model or compact unrelated
  historical ledger rows (87 historical duplicate keys remain allowed by the
  existing latest-row rule); only remove the proven invalid preflight rows.

## Decisions

### D1. Baseline restoration is an explicit one-time ADR-backed record repair

Restore only the `before` column of
`openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv` to
the original creation commit values: modules 19, headers_total 548,
headers_public 494, headers_detail 54, source_cpp 283, cli_tools 23,
capabilities 250, requirements 1942, scenarios 5956, adrs 131, archived_changes
423. Keep the `after` values unchanged at 18/534/480/54/274/22/247/1903/5840/132/424.
No other archive is edited; ADR 0134 records the offense, exact old/new values,
the creation commit `676b5ea0`, and why future before-column rewrites are
rejected by the new capability test. The existing archived-after check remains
strict and unchanged; a new `tests/quality/documentation_integrity_test.py`
guard asserts the exact table and rejects a temporary fixture whose before
column is rewritten to post-change values.

Alternative considered: leave the archived file mutated and add a commentary
amendment. Rejected because the archive is the authoritative table and a note
cannot restore the lost delta; editing all archives is rejected because only
this file was written incorrectly.

### D2. Ledger cleanup and successor-resolution rule

`quality/archive-fact-corrections.tsv` goes from 894 to 802 data rows by
deleting the 92 contiguous `retire-nexigen-hub-preflight` rows (all with
successor that resolves to no active/archived change). Keep all earlier rows and
the final 92 `retire-nexigen-hub` rows (18/534/480/54/274/22/247/1903/5840/132/424);
after cleanup all eight successors resolve to archived changes. Add a
successor-resolution check to `cmake/archive_fact_corrections.py` parser and
reuse it from `cmake/record_archive_fact_corrections.py` and
`check_architecture_docs.py`:
a successor is valid when a directory `openspec/changes/<successor>` exists
(active) or an archive directory name equals `<successor>` or ends with
`-<successor>`. Invalid/preflight successors fail closed naming ledger path,
line and successor. Keep exact-duplicate row rejection and latest-row-wins
semantics; update tests/fixtures to create matching active/archive directories
where required and add negative cases for unknown/preflight successors. The
one-time cleanup is authorized by ADR 0134; subsequent writes remain append-only.

Alternative considered: leave preflight rows and only document them. Rejected:
they are unresolvable stray snapshots, increase ledger size 11.5 % and keep the
record-integrity defect visible; deleting all historical ledger rows is rejected
because audit history must remain append-only after this cleanup.

### D3. Active prose truth sync (no historical rewrite)

Update exactly the active records with stale current-state numbers:

- `TODO.md`: retitle/rescope residual section context to include ADR 0133,
  update the report-only test-cycle item to `5 из 10 scopes OVER`, matrix wall
  sum `1213 s`, and the five current over-budget scopes (`debug-com 229/166`,
  `release-com 221/163`, `tsan-com 260/203`, `asan-com 267/195`,
  `coverage-com 384.27/327`); keep header-cost 48-row number and other residual
  items intact.
- `quality/traceability-risk.tsv`: update the three public-surface capability
  reasons from `494 public / 548 total` to `480 public / 534 total` (and
  historical ADR summary wording to “now closed to 480/534”);
  `quality/traceability.tsv`: update the public-surface note to `at-most-480`.
- `docs/agents/quality-gates.md`: update archive-facts/ledger prose to state
  802 rows, the successor-resolution rule and the ADR 0134 baseline repair;
  keep the stale `quality/release-bar.tsv` disclaimer, current 48-header cost
  and test-cycle prose unchanged. Update `docs/adr/README.md`,
  `docs/agents/architecture-rules.md`, `AGENTS.md`, `openspec/config.yaml`,
  `README.md`/CHANGELOG as needed for ADR 0134 and the new capability.
- Historical specs/ADRs/archives and 87 pre-existing ledger duplicate-key
  snapshots stay untouched; no old capability requirements are edited.

### D4. ADR 0134 and capability test

Add `docs/adr/0134-documentation-record-integrity.md` (Accepted, 2026-12-29)
with context, baseline repair table, ledger cleanup, successor rule, active
prose sync, alternatives rejected (keep mutated baseline, leave preflight
rows, blanket archive rewrite, weaken archived check), and verification.
Add capability `quality/documentation-integrity` (5 requirements / 20 scenarios)
and `tests/quality/documentation_integrity_test.py` (≤500 lines, exactly 20
`@scenario quality/documentation-integrity#...` annotations, stdlib only,
temporary fixtures for baseline-rewrite rejection, successor parser/write
negatives, ledger cleanup and prose checks), registered as
`nexigen_documentation_integrity_test` in both Python CTest branches with
`quality` label, timeout 120 and `SKIP_RETURN_CODE 77`. Add traceability/risk
rows (standard 100.0, 20/20) and regenerate scenario map/floors.

### D5. Facts and single-pass closeout

Documentation/tooling-only changes do not modify any module, header, source,
CLI count or budget/coverage floor. New capability/ADR/archive change only
`capabilities 247→248`, `requirements 1903→1908`, `scenarios 5840→5860`,
`adrs 132→133`, `archived_changes 424→425`; after-archive facts are therefore
18/534/480/54/274/22/248/1908/5860/133/425. Risk rows become 248
(critical=103;standard=95;low=50); `quality/ratchet.tsv` keeps 68 gates with
global/tier traceability floors raised by script to the new measured shares
(4045+20=4065 bound side; script computes exact truncated values) and no floor
lowered.

To avoid another preflight ledger wave, stage fact-changing archive/ADR/main
spec files in the archive closeout commit: implementation commit may update
code/tooling/tests/docs that do not change canonical facts, while ADR/main-spec
sync + archive + one `record_archive_fact_corrections --write --successor
docs-record-integrity --date 2026-12-29` wave happen in the same final commit
(93 unresolved old archives append one snapshot each; no
`docs-record-integrity-preflight` successor/rows). If an intermediate commit is
unavoidable, do not use an unresolvable successor; the final closeout must still
contain exactly one wave for this successor. Expected ledger after cleanup and
closeout: 802 + 93 = **895 data rows**.

### D6. No runtime/concurrency/layout changes

No production C++ code, headers, libraries or binaries are changed; there are
no new atomics, shards, `alignas(64)` layouts or `std::memory_order` choices.
The change is documentation, archive metadata, Python validation/test tooling
only; latency/allocation/memory impact is zero and runtime hot paths are
untouched.

## Risks / Trade-offs

- **Editing an archived file** → Only one `expected-facts.tsv` baseline is
  repaired under ADR 0134; tests assert all other archive files and archived
  validation stay unchanged; after-check semantic is not weakened.
- **Removing ledger rows** → Only the 92 unresolvable preflight rows are removed
  (894→802); final rows and all historical audit rows stay in order; parser
  successor rule prevents recurrence; exact duplicates/latest precedence remain.
- **Successor rule could block legitimate active closeout** → Active change
  directory and archived suffix both accepted; helper self-test and fixture
  tests cover both; archive commit stages main-spec/ADR facts with final ledger
  rows.
- **Facts drift again** → Use one closeout wave at archive commit; regenerate
  facts regions/summary with `--write` after archive; verify
  `--check-change-facts` and all strict validations.
- **Active prose guards brittle** → New test checks exact documented values and
  known stale tokens in targeted active files, not arbitrary historical texts;
  docs links/quality summary gates remain authoritative.

## Migration Plan

1. From clean `b2fba659`, confirm baseline facts and capture the archived
   `retire-nexigen-hub` creation-commit baseline values.
2. Apply D1 baseline restoration and D2 ledger parser/helper successor
   validation + cleanup; update ledger parser/helper tests/fixtures.
3. Apply D3 prose/risk/TODO/docs sync; add ADR 0134, new capability spec,
   documentation-integrity test and CTest; update traceability/risk/scenario
   map/floors.
4. Run static gates/strict validations and targeted tests; commit
   fact-stable implementation files first if needed, then stage ADR/main-spec
   sync, archive, and one final ledger closeout wave in the final commit.
5. Verify final facts 18/534/480/54/274/22/248/1908/5860/133/425, run sequential
   `-j 64` CI/matrix/coverage verification, `graphify update .`, and confirm
   clean tree; rollback is `git revert` (no runtime/data migration).

## Open Questions

None; scope is limited to documentation/record integrity and tooling/tests, with
runtime, APIs, schemas, budgets and historical non-target records explicitly
unchanged.
