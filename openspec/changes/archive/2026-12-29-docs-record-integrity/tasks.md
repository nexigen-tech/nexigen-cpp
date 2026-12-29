# Tasks

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline `HEAD b2fba659`: facts 18 modules, 534 headers
  (480 public + 54 detail), 274 `source_cpp`, 22 CLI, 247 capabilities, 1 903
  requirements, 5 840 scenarios, 132 ADRs, 424 archived changes; strict specs
  247/0 and archived 424/0; `quality/archive-fact-corrections.tsv` has 894 data
  rows including 92 `retire-nexigen-hub-preflight`; archived
  `retire-nexigen-hub/expected-facts.tsv` has before=post-change; record exact
  baseline from `git show 676b5ea0:openspec/changes/retire-nexigen-hub/expected-facts.tsv`.
  Verify with `python3 cmake/check_architecture_docs.py --root .
  --show-facts`, `check_architecture_docs.py --root .` and the inventory grep
  for stale active prose (`1652`, `9 из 10`, current `494`/`548` in
  `TODO.md`/traceability files).
- [x] 0.2 Inventory active/archived records for the targeted repair: verify the
  only archived expected-facts baseline to repair is
  `2026-12-29-retire-nexigen-hub`, all 802 remaining ledger successors resolve
  to active/archived names, and all other archived files/ADRs/specs are frozen.
  Verify with `git status --short` clean and a read-only script reporting zero
  invalid successors after deleting only the 92 preflight rows.

## 1. Archived baseline repair and ledger cleanup

- [x] 1.1 Restore the `before` column in
  `openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv`
  to 19/548/494/54/283/23/250/1942/5956/131/423 and keep its `after` column at
  18/534/480/54/274/22/247/1903/5840/132/424; document the repair and creation
  commit in ADR 0134. Verify `check_architecture_docs.py --root .` and
  `--check-change-facts openspec/changes/archive/2026-12-29-retire-nexigen-hub`
  exit 0, `openspec validate --archived --strict` passes, and no other archived
  file changed (`git diff --stat openspec/changes/archive` shows only the
  authorized expected-facts file).
- [x] 1.2 Remove the 92 `retire-nexigen-hub-preflight` rows from
  `quality/archive-fact-corrections.tsv` while retaining all earlier rows and
  the final 92 `retire-nexigen-hub` rows; after cleanup expect 802 data rows
  and eight resolvable successor slugs. Update parser/helper logic in
  `cmake/archive_fact_corrections.py` and
  `cmake/record_archive_fact_corrections.py` so a row/successor is valid only
  when it resolves to an active change directory under `openspec/changes/` or
  an archived change name/suffix; unknown/preflight successors fail closed with
  path/line/successor diagnostics. Update `tests/quality/archive_fact_corrections_test.py`
  fixtures/tests and self-tests for active/archived/unknown/preflight cases;
  verify ledger parses, `archive-fact-corrections: ok` and helper self-tests
  pass with no new duplicate/latest-row behavior changes.

## 2. Active prose, risk/traceability and docs truth sync

- [x] 2.1 Update `TODO.md` residual-risk section to post-ADR-0133 evidence:
  mention ADR 0133 in the heading/context, state 5 of 10 scopes OVER with
  matrix wall sum 1213 s and current over-budget scopes (`debug-com` 229/166,
  `release-com` 221/163, `tsan-com` 260/203, `asan-com` 267/195,
  `coverage-com` 384.27/327), keep 48-header header-cost note and other
  residual items unchanged. Verify `grep` finds no current `9 из 10`/`1652 s`
  claim in `TODO.md` and `check_docs_links.py` passes.
- [x] 2.2 Update `quality/traceability-risk.tsv` reasons for
  `quality/public-surface-compression`, `quality/public-surface-retirement` and
  `quality/public-surface-exception-closure` to 480 public / 534 total, and
  update the `quality/public-surface` note in `quality/traceability.tsv` from
  `at-most-494` to `at-most-480`; do not change tiers, floors, row counts or
  ordering. Verify targeted grep has zero current `494`/`548` claims in these
  registries and `check_traceability.py`/`check_ratchet.py` pass with existing
  247 capabilities/risk floors/68 gates (before adding the new capability).
- [x] 2.3 Update active docs for the new evidence: `docs/agents/quality-gates.md`
  archive-facts section (802-row ledger, successor rule, ADR 0134 baseline
  repair), `docs/agents/architecture-rules.md` refinement log,
  `docs/adr/README.md` (ADR 0134), `AGENTS.md`/`openspec/config.yaml`/`README.md`/
  `CHANGELOG.md` current policy text. Do not edit unrelated historical ADRs or
  archived specs; verify `check_docs_links.py`, `check_quality_gates_docs.py`,
  `spec_consistency_test.py` and `check_architecture_docs.py` pass.

## 3. Capability, ADR and tests

- [x] 3.1 Add `docs/adr/0134-documentation-record-integrity.md` (Accepted,
  2026-12-29) recording the baseline repair/creation commit, 92-row preflight
  cleanup, successor-resolution rule, active-prose sync, rejected alternatives
  and verification; add index/refinement-log entries. Verify ADR completeness/
  index and `check_architecture_docs.py` pass.
- [x] 3.2 Apply the spec deltas to main specs:
  `openspec/specs/quality/documentation-integrity/spec.md` (5 requirements /
  20 scenarios) and the MODIFIED requirements in
  `openspec/specs/quality/tooling-closeout-efficiency/spec.md`; add
  `tests/quality/documentation_integrity_test.py` (≤500 lines, exactly 20
  `@scenario quality/documentation-integrity#...` annotations, stdlib-only,
  temp fixtures for baseline rewrite rejection, successor parser/helper
  negatives, ledger cleanup, prose/prose current numbers, ADR/facts) and
  register `nexigen_documentation_integrity_test` in both Python branches of
  `tests/CMakeLists.txt` with quality label, timeout 120, skip-77. Update
  active tests/fixtures expecting the 802-row ledger or old TODO/risk counts
  (including `retire_nexigen_hub_test.py`, archive/traceability/docs tests).
  Verify the new test passes, line/annotation counts hold, and CTest discovers
  one new test per branch.
- [x] 3.3 Update `quality/traceability.tsv` / `quality/traceability-risk.tsv`
  with `quality/documentation-integrity` (standard 100.0, 20/20), regenerate
  `quality/scenario-map.tsv`, run `gen_scenario_map.py --update-floors --root .`
  without lowering any floor, update generated quality summary/facts regions,
  and verify after archive facts are 18/534/480/54/274/22/248/1908/5860/133/425
  with risk rows 248 (critical=103;standard=95;low=50) and 68 ratchet gates.
  Also update `docs/agents/quality-gates.md` current summary prose and
  `tests/quality/quality_gates_docs_gate_test.py`/related quality fixtures as
  needed. Verify `check_traceability.py`, `check_ratchet.py`,
  `gen_scenario_map.py --check`, `check_quality_gates_docs.py` pass.

## 4. Verification and closeout preparation

- [x] 4.1 Run all fast static/quality checks sequentially:
  `scripts/run-quality-gates.sh`, `openspec validate docs-record-integrity
  --strict`, `openspec validate --specs --strict`, `openspec validate --archived
  --strict`, `check_architecture_docs.py --root . --check-change-facts` for the
  active/archived target, `archive_fact_corrections`/`record_archive_fact_corrections`
  self-tests, `tests/quality/documentation_integrity_test.py`,
  `tests/quality/retire_nexigen_hub_test.py`, `tests/quality/archive_fact_corrections_test.py`,
  `tests/quality/architecture_docs_gate_test.py` and docs/summary gates. Verify
  all exit zero; no production source/header/build target/schema/budget/floor
  changed.
- [x] 4.2 Compile and pass 100% of unit tests sequentially with `-j 64` in
  Debug, Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and
  COM-free configurations via `scripts/validate.sh --tier ci` and the canonical
  eight-cell `scripts/run-test-matrix.sh -j 64` (never parallel heavy builds).
  Verify zero failures and only pre-existing named skips, no test/CMake coverage
  regression, and the new Python CTest count delta.
- [x] 4.3 Run both coverage tiers sequentially (`scripts/validate.sh --tier
  coverage` and `--tier coverage-com`) and confirm all existing coverage floors
  pass without lowering; verify `check_ratchet.py`, scenario map, header/closure/
  JSON/contract/config/schema/host-fact gates and static summary remain green.
  No remaining include/ header changed; if any Doxygen comment in
  `include/nexigen/` is touched update `/// @brief @param @return @tparam`
  accordingly (expected none). No Mermaid diagram change is expected because
  module/header/edge counts are unchanged; then run `graphify update .`.
- [x] 4.4 Inspect final tracked change set (only intended docs/specs/archive
  one-file baseline repair/ledger cleanup/tooling/test/ADR/facts/summary files),
  confirm no accidental archive or historical ADR changes outside the authorized
  one, and record clean-tree status before the workflow follow-up archive.

## Workflow follow-up

- Archive `docs-record-integrity` after review/verification; stage the fact-
  changing ADR/main-spec/archive updates and exactly one final ledger closeout
  wave in the archive commit:
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor docs-record-integrity --date 2026-12-29`. Confirm the ledger has
  one final snapshot per unresolved archive (expected 802 + 93 = 895 data rows),
  no `retire-nexigen-hub-preflight` rows return, and all successors resolve.
- Run `check_architecture_docs.py --root . --write` (facts regions) and
  `check_quality_gates_docs.py --root . --write` if archive changed facts, then
  strict validations (`--specs --strict`, `--archived --strict`,
  `--check-change-facts openspec/changes/archive/2026-12-29-docs-record-integrity`),
  `check_ratchet.py`, `gen_scenario_map.py --check`, docs links/architecture
  docs and final sequential gates. Confirm final facts
  18/534/480/54/274/22/248/1908/5860/133/425, run `graphify update .`, and
  leave a clean committed worktree.
