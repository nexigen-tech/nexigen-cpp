# Tasks

Documentation, spec delta, ADR and comments only: no production/header/`src/`/
`tools`/CMake target/test behavior/ratchet/budget changes. The existing
`tests/logging/latency_test.cpp` constant `kAcceptedGateNs = 25.0` stays as
committed; this change records and synchronizes the decision.

## 1. Spec delta and ADR

- [x] 1.1 Create `openspec/changes/logging-latency-gate-25ns/specs/logging/log-record/spec.md`
  with `# Spec Delta`, `## MODIFIED Requirements`, the existing requirement
  `Hot-path latency budget` updated from ≤ 20 ns to ≤ 25 ns (including the
  frequency-step-noise rationale and dedicated-hardware /
  `NEXIGEN_STRICT_LATENCY_TESTS=OFF` boundary), the updated scenario
  `Release benchmark proves the bound` (strict Release on dedicated hardware,
  ≤ 25 ns) and the unchanged `Budget excludes background work` scenario. Keep
  requirement/scenario counts unchanged; verify `openspec validate
  logging-latency-gate-25ns --strict`.
- [x] 1.2 Add `docs/adr/0073-logging-latency-gate-25ns.md` (Accepted,
  2026-12-21) recording the 25 ns strict logging gate for accepted and
  metered+anti-spam paths, host frequency-step noise rationale, applicability
  boundary (dedicated Release/RelWithDebInfo hardware; shared CI runners keep
  strict gates off; Debug/sanitizers correctness-only), unchanged filtered
  ceiling (3 ns / 2 ns), unchanged tracing/diagnostics 20 ns gates, rejected
  alternatives (revert/chase noise, report-only, widen all modules, retry/
  suppress), consequences and verification. Keep ADR 0061 historical text
  unchanged.

## 2. Synchronize active documentation and comments

- [x] 2.1 Update `README.md`: hot-path rule ≤ 25 ns median (ADR 0073) and the
  logging unit-test note (`numeric ≤ 25 ns latency gate is Release-only`).
- [x] 2.2 Update `docs/articles/logging.md`: hot-path budget text (20 → 25 ns
  with ADR 0073 reference), repeat-suppression sentence, "what is outside the
  budget" paragraph, and summary diagram `≤ 25 нс`; keep throughput benchmark
  text accurate.
- [x] 2.3 Update `docs/articles/platform.md` logging budget sentence
  (`25 нс`).
- [x] 2.4 Update `docs/project-analysis.md`: logging latency gate summary
  (`against a 25 ns gate`) and shared-runner note (`25 ns gate remains the
  default for dedicated hardware`).
- [x] 2.5 Update `docs/agents/quality-gates.md` historical 2026-12-20
  sentence to clarify the then-current 20 ns gate and the current 25 ns gate
  per ADR 0073.
- [x] 2.6 Update `tests/CMakeLists.txt` logging latency comment to `≤25 ns`
  (ADR 0073); leave the tracing `≤20 ns` comment unchanged. Update the
  `tests/logging/latency_test.cpp` comment from "spec target is <= 20 ns" to
  the 25 ns spec gate with ADR 0073 reference; keep `kAcceptedGateNs = 25.0`
  and all assertions unchanged.
- [x] 2.7 Add an Unreleased `logging-latency-gate-25ns` section to
  `CHANGELOG.md` recording ADR 0073, spec delta, docs/comments sync and
  unchanged production/test behavior/ratchet/budgets.

## 3. Verification and archive

- [x] 3.1 Run `openspec validate logging-latency-gate-25ns --strict`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `python3 cmake/report_test_cycle.py
  --self-test`; `openspec validate --archived --strict` (355 passed / 0
  failed before archive). Search active docs for remaining logging-gate
  `20 ns/20 нс` references and confirm only historical ADR 0061 and unrelated
  chrono/metrics budgets remain.
- [x] 3.2 If a configured strict Release tree exists, run
  `nexigen_logging_tests` (or `scripts/validate.sh --tier ci --j 64`) to
  confirm the existing 25 ns gate and tests are unchanged; do not alter test
  code or budgets.
- [x] 3.3 Inspect `git diff --name-status` for planned files only (change
  artifacts, spec, ADR 0073, README/docs/comments/CHANGELOG; no production/
  header/src/tool/CMake target/ratchet/budget edits). Run `graphify update .`,
  archive the change, run `python3 cmake/check_architecture_docs.py --root .
  --write` twice (second clean), verify facts: modules 19, headers 620
  (567+53), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 526 and scenarios 4 356 unchanged; ADRs 71 → 72, archived changes
  355 → 356. Run `--check-change-facts` on the new archive and all 24
  predecessor archives with `expected-facts.tsv`; append `adrs: 72` and
  `archived_changes: 356` corrections to their `amendment.md` files (with
  exact references) in the same commit; verify `scripts/run-quality-gates.sh`
  green, `openspec list` empty and `git status` clean after commit.
