# Proposal

## Why

The `docs-record-integrity` closeout improved the ledger and active prose, but
left two concrete record-integrity defects at `HEAD 9aeecdca`:

1. `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
   again rewrote its `before` column to post-change values
   (`capabilities 248`, `requirements 1908`, `scenarios 5860`, `adrs 133`,
   `archived_changes 424`) instead of the original pre-change baseline
   (`capabilities 247`, `requirements 1903`, `scenarios 5840`, `adrs 132`,
   `archived_changes 424`); the structural facts `modules 18,
   headers_total 534, headers_public 480, headers_detail 54, source_cpp 274,
   cli_tools 22` were unchanged and are correct. The archived record therefore
   hides the actual delta (`247/1903/5840/132 → 248/1908/5860/133`).
2. `tests/quality/documentation_integrity_test.py`
   (`test_other_historical_archives_stay_frozen`, 1 of 20 tests) now fails at
   `HEAD`: `git diff --name-only b2fba659 -- openspec/changes/archive` includes
   every file of the newly added archive directory
   `2026-12-29-docs-record-integrity`, while the test expects only the repaired
   `retire-nexigen-hub/expected-facts.tsv`. The recorded matrix
   (`build-matrix/test-matrix-summary.tsv`, 190/340 tests) predates the archive
   commit, so its eight-cell PASS evidence is stale for current `HEAD`; all
   Python CTest cells would fail `nexigen_documentation_integrity_test` until
   this is repaired.

Both are documentation/specification/ADR record defects; no production header,
source unit, target, runtime library, schema, contract, budget or floor is
involved.

## What Changes

- **Restore the archived `docs-record-integrity` baseline.** In
  `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
  restore only the `before` facts to `modules 18`, `headers_total 534`,
  `headers_public 480`, `headers_detail 54`, `source_cpp 274`, `cli_tools 22`,
  `capabilities 247`, `requirements 1903`, `scenarios 5840`, `adrs 132`,
  `archived_changes 424`; keep `after` at `18/534/480/54/274/22/248/1908/5860/133/425`.
  Record the one-time repair in ADR 0135; no other archive is changed.
- **Repair and strengthen the documentation-integrity test.** Update
  `tests/quality/documentation_integrity_test.py` so
  `test_other_historical_archives_stay_frozen` uses a modified-files-only
  archive diff (`git diff --diff-filter=M b2fba659 -- openspec/changes/archive`)
  — newly added archive directories are ignored while unauthorized edits to
  pre-existing archives still fail — and assert the restored
  `docs-record-integrity` baseline/after table alongside `retire-nexigen-hub`.
  Update current-fact and ledger expectations for the new verification/facts
  (134 ADRs, 426 archived changes, 989 ledger rows with 93
  `docs-record-integrity` + 94 `fix-record-integrity-closeout` rows, still zero
  preflight) while keeping the test at most 500 lines and exactly 20 scenario
  annotations and both Python CTest branches. Keep the test-cycle/TODO check
  synchronized with the fresh sequential matrix measurement (update the
  documented values/tokens if the rerun differs from 1213 s).
- **Update the existing spec/ADR records without adding a new capability.**
  Modify `quality/documentation-integrity` requirements/scenarios in place
  (baseline preservation covers both repaired archives; post-archive test
  freezes only modified pre-existing archives; ledger/current facts and ADR
  0135 text are current; 20 scenarios/counts unchanged). Add ADR
  `0135-repair-record-integrity-closeout.md` (Accepted, 2026-12-29), update
  `docs/adr/README.md`, `docs/agents/architecture-rules.md`, `CHANGELOG.md`,
  `AGENTS.md`, `openspec/config.yaml` and `docs/project-overview-rus.doc` only
  if its tracked source changes; no new public header, module or capability.
- **Verify and close out once.** After the fix run static gates, strict
  OpenSpec validation, targeted quality/ledger/archive tests, `--tier ci`, both
  coverage tiers and the canonical sequential eight-cell matrix with `-j 64`.
  Stage ADR 0135/spec updates/archive and exactly one final ledger closeout
  wave (`record_archive_fact_corrections.py --root . --write --successor
  fix-record-integrity-closeout --date 2026-12-29`) in the archive commit:
  expected ledger `895 + 94 = 989` data rows, all successors resolvable, zero
  preflight rows. After archive facts are 18 modules, 534 headers (480 public
  + 54 detail), 274 `source_cpp`, 22 CLI, 248 capabilities, 1 908
  requirements, 5 860 scenarios, 134 ADRs and 426 archived changes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/documentation-integrity`: archived baseline preservation now covers
  the restored `docs-record-integrity` baseline; the post-archive guard checks
  modified pre-existing archives only (`--diff-filter=M`) and asserts both
  repaired baseline tables; ledger/current facts, ADR 0135 and the new
  closeout evidence are synchronized without changing the 5 requirements /
  20 scenarios.

## Impact

- **Performance/latency/memory:** none — documentation, archived expected
  facts, Python test/quality records only; zero production C++ header/source/
  target/library/binary change, 0 ns latency impact, zero hot-path allocation
  and zero memory-layout/atomic changes.
- **Archives/tests:** repairs one archived expected-facts `before` column
  (`docs-record-integrity`); fixes one failing Python test in place (still
  ≤500 lines, 20 `@scenario` annotations, same CTest registration); updates
  archive/docs/ADR records and adds ADR 0135. All other archived files stay
  byte-identical.
- **Ledger/facts:** `quality/archive-fact-corrections.tsv` appends 94 final
  closeout rows on archive (895 → **989** data rows, zero preflight, all
  successors resolvable); no new capability; structural facts stay 18/534/
  480/54/274/22, while ADRs `133 → 134` and archived changes `425 → 426`
  change; requirements 1 908, scenarios 5 860, capabilities 248, risk rows
  248, ratchet rows 68 and all budgets/floors remain unchanged.
- **Gates:** `openspec validate fix-record-integrity-closeout --strict`,
  strict specs/archived validation, `check_architecture_docs.py`,
  `check_docs_links.py`, `check_quality_gates_docs.py`,
  `check_ratchet.py`/`gen_scenario_map.py --check`,
  `scripts/run-quality-gates.sh`, targeted quality tests, coverage tiers and
  the canonical sequential eight-cell matrix remain the acceptance bar.
