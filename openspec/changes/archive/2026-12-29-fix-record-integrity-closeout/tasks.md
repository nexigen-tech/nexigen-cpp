# Tasks

## 0. Baseline and reproduction

- [x] 0.1 Confirm clean `HEAD 9aeecdca`: facts 18 modules, 534 headers
  (480 public + 54 detail), 274 `source_cpp`, 22 CLI, 248 capabilities, 1 908
  requirements, 5 860 scenarios, 133 ADRs, 425 archived changes; strict specs
  248/0 and archived 425/0; run `python3 tests/quality/documentation_integrity_test.py`
  and confirm the single failure `test_other_historical_archives_stay_frozen`
  (diff includes newly added `docs-record-integrity` archive files). Verify
  `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
  before column is 18/534/480/54/274/22/248/1908/5860/133/424 instead of
  original 18/534/480/54/274/22/247/1903/5840/132/424.
- [x] 0.2 Inventory all affected records/tests: the one repaired archive file,
  `tests/quality/documentation_integrity_test.py` (496 lines, 20 annotations),
  `openspec/specs/quality/documentation-integrity/spec.md`, ADR index/docs
  quality gates, facts regions, ledger 895 rows/94 expected-facts archives, and
  the current matrix summary timestamp. Verify working tree clean and note no
  production header/source/build target will change.

## 1. Archive baseline repair and guard test fix

- [x] 1.1 Restore only the before column of
  `openspec/changes/archive/2026-12-29-docs-record-integrity/expected-facts.tsv`
  to `18/534/480/54/274/22/247/1903/5840/132/424` while keeping after
  `18/534/480/54/274/22/248/1908/5860/133/425`; add ADR
  `docs/adr/0135-repair-record-integrity-closeout.md` (Accepted, 2026-12-29)
  recording the exact repair, cause, guard fix, fresh verification, rejected
  alternatives and final facts, and update `docs/adr/README.md`/
  `docs/agents/architecture-rules.md` refinement log. Verify
  `check_architecture_docs.py --root . --check-change-facts
  openspec/changes/archive/2026-12-29-docs-record-integrity` exits 0, strict
  archived validation passes, and only this authorized archive file changed.
- [x] 1.2 Fix `tests/quality/documentation_integrity_test.py`:
  `test_other_historical_archives_stay_frozen` uses
  `git diff --name-only --diff-filter=M b2fba659 -- openspec/changes/archive`
  (ignoring newly added archives while still catching modifications/deletions)
  and asserts the exact authorized `retire-nexigen-hub/expected-facts.tsv`
  modification; add/restore assertions for both archived baseline tables
  (`retire-nexigen-hub` and `docs-record-integrity`), update expected current
  facts to `adrs 134` and `archived_changes 426 if archived else 425`, and
  update ledger expectations to 989 rows with 93 `docs-record-integrity` + 94
  `fix-record-integrity-closeout` + 92 `retire-nexigen-hub` rows (zero
  preflight, all successors resolving). Keep the file at most 500 lines with
  exactly 20 `@scenario quality/documentation-integrity#...` annotations and
  both Python CTest branches unchanged; verify the test now passes (after the
  temporary/archive state tests) and line/annotation counts hold.
- [x] 1.3 Update `docs/agents/quality-gates.md` archive-facts/ledger prose for
  the second repaired baseline, 895→989 final ledger row count, successor
  resolution and ADR 0135; update `AGENTS.md`, `openspec/config.yaml`,
  `CHANGELOG.md`, `README.md`/glossaries only where the new ADR/facts/policy
  references require. Verify `check_docs_links.py`,
  `check_quality_gates_docs.py`, `check_architecture_docs.py` and strict
  validations pass.

## 2. Spec synchronization and fresh verification

- [x] 2.1 Apply the MODIFIED `quality/documentation-integrity` delta to
  `openspec/specs/quality/documentation-integrity/spec.md`: both archived
  baseline tables and `--diff-filter=M` freeze rule, current 989-row ledger with
  93/94 successor snapshots and zero preflight, 248/248/68/4065 registry counts,
  ADR 0135 indexed/accepted, post-archive test passing with ≤500 lines/20
  scenarios, and after-archive facts 18/534/480/54/274/22/248/1908/5860/134/426.
  Preserve all 5 requirement headings, 20 scenario headings and requirement
  bodies ≤500 chars; do not change other specs. Verify
  `openspec validate fix-record-integrity-closeout --strict`,
  `openspec validate --specs --strict`, `check_architecture_docs.py`,
  `quality_gates_docs_gate_test.py` and docs links pass.
- [x] 2.2 Run all fast static/quality checks sequentially:
  `scripts/run-quality-gates.sh`, `archive_fact_corrections.py --self-test`,
  `record_archive_fact_corrections.py --self-test`,
  `tests/quality/documentation_integrity_test.py` (both active/archived
  expectations as applicable), `tests/quality/archive_fact_corrections_test.py`,
  `tests/quality/architecture_docs_gate_test.py`,
  `tests/quality/retire_nexigen_hub_test.py`, `tests/quality/spec_consistency_test.py`
  and `tests/quality/quality_gates_docs_gate_test.py`. Verify all exit zero and
  no production/header/build/budget/floor changed.
- [x] 2.3 Compile and pass 100% of unit tests sequentially with `-j 64` in
  Debug, Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and
  COM-free configurations via `scripts/validate.sh --tier ci` and the canonical
  eight-cell `scripts/run-test-matrix.sh -j 64` after the fix (never parallel
  heavy builds). Confirm `nexigen_documentation_integrity_test` is green in
  every cell, zero failures, only pre-existing named skips; refresh
  `build-matrix/test-matrix-summary.tsv` so evidence is fresh for final HEAD.
  If fresh wall/scope values differ from 1213 s/current tokens, update TODO
  residual values, test token assertions and ADR 0135 verification notes
  together, then rerun affected docs/test gates.
- [x] 2.4 Run both coverage tiers sequentially (`scripts/validate.sh --tier
  coverage` and `--tier coverage-com`) and confirm all existing coverage floors
  pass without lowering; verify no Mermaid/module/header diagram change is
  needed (18 modules/534 headers unchanged), no remaining `include/` header
  changed (so no Doxygen edits expected; if any touched update
  `/// @brief/@param/@return/@tparam`), then run `graphify update .`.

## Workflow follow-up

- After review/verification pass, stage the fact-changing ADR 0135/main-spec/
  archive updates and exactly one final ledger closeout wave in the archive
  commit:
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor fix-record-integrity-closeout --date 2026-12-29`. Confirm 94
  final rows appended (895 → 989 data rows), zero preflight
  (`fix-record-integrity-closeout-preflight`/`retire-nexigen-hub-preflight`),
  all successors resolve to archives, and both repaired archived baselines stay
  preserved. Archive `fix-record-integrity-closeout` with
  `openspec archive fix-record-integrity-closeout` (or project workflow).
- Regenerate facts regions/summary as needed (`check_architecture_docs.py
  --root . --write`, `check_quality_gates_docs.py --root . --write`), update
  `docs/project-overview-rus.doc` if its Markdown source changed and the
  existing conversion process is available, then run strict validations
  (`--specs`, `--archived`, `--check-change-facts` for the new archive and both
  repaired archives), `check_ratchet.py`, `gen_scenario_map.py --check`,
  `check_docs_links.py`, `check_architecture_docs.py` and final sequential gates.
  Confirm facts 18/534/480/54/274/22/248/1908/5860/134/426, run
  `graphify update .`, and verify the committed worktree is clean.
