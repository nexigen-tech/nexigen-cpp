# Tasks

## 1. Document the architecture-quality rubric

- [x] 1.1 Add an "Architecture quality evaluation" section to
  `docs/agents/quality-gates.md` documenting the 14 criteria, the 0–10 scale
  with thousandths precision, before/after/delta/arithmetic-mean reporting, the
  `10.000` cap, evidence anchors per criterion, and the explicit separation:
  criterion 13 ("Engineering gates & evidence") scores only enforced static
  gates, coverage floors, release-bar verdicts, full-matrix PASS/results,
  traceability/spec/facts and reproducible current evidence; report-only
  `quality/test-cycle-budget.tsv` drift is a separate non-scoring diagnostic
  that must never lower criterion 13 or the average. Include a one-line
  correction note withdrawing the 9.997/9.995 penalties for ADR 0139/0140 and
  recording the corrected Engineering gates `10.000` / 14-criterion average
  `10.0000` for that state. Verify: the section is present, existing
  `<!-- quality-gates-summary:begin/end -->` content is untouched, and
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_quality_gates_docs.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 tests/quality/quality_gates_docs_gate_test.py` and
  `python3 tests/quality/documentation_integrity_test.py` pass.
- [x] 1.2 Confirm no code, test, script, gate, schema, config, budget, spec or
  ADR file changed (`git diff --name-only` shows only the docs/change/closeout
  records) and create `openspec/changes/architecture-quality-rubric/expected-facts.tsv`
  with the current computed `before` values and `after` values changing only
  `archived_changes` `431 -> 432`. Verify:
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/architecture-quality-rubric`
  and `openspec validate architecture-quality-rubric --strict` pass; confirm
  no `include/` header is touched, so Doxygen comments need no updates, and no
  architecture diagram changes, so Mermaid updates are not required.

## 2. Final verification

- [x] 2.1 Run the full verification bar sequentially with `-j 64`:
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci --j 64`,
  both coverage tiers (`scripts/validate.sh --tier coverage --j 64` and
  `--tier coverage-com --j 64`), and the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64` covering Debug, Release
  (`-O3 -march=native -flto` with latency gates), ThreadSanitizer
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer
  (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and COM-free modes. Verify 100% tests
  pass in every cell with only existing named skips, coverage gates are
  green, docs-only scope is unchanged, and report-test-cycle output is
  recorded as diagnostic only (not a gate or score). Do not run heavy jobs in
  parallel.

## Workflow follow-up

- Archive `architecture-quality-rubric` after review; verify facts change only
  `archived_changes 431 -> 432`, run the applicable archive-fact closeout
  corrections if required by `check_architecture_docs.py`, `check_docs_links.py`,
  `check_quality_gates_docs.py` and strict OpenSpec validation, and verify the
  committed worktree is clean. Do this before executing
  `optimize-quality-test-cycle` so its `expected-facts.tsv` baseline reflects
  the archived count.
