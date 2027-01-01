# Tasks

## 1. Baseline and change records

- [x] 1.1 Confirm clean baseline at `HEAD 61ca4444`: facts
  `18/534/480/54/276/22/251/1928/5931/141/436`, ledger `2 387` data rows;
  copy the current `quality/header-cost.tsv` statistics (date `2026-12-31`,
  max median 2 989.2 ms on `synchro/detail/sync_runner_impl.hpp`, max
  p95/max 3 255.8 ms on `synchro/detail/sync_generator_impl.hpp`, worst
  spread 17.1 % on `exec/suite/detail/suite_runtime_state.hpp`) and current
  `quality/release-bar.tsv` row (`8 PASS / 0 FAIL / 4 SKIP`, `header-cost
  PASS 48 header(s): median 475 ms, p95 2953 ms, worst spread 17.8% on
  app/supervision_settings.hpp (134.3s)`) plus old prose values in the five
  active docs. Create `openspec/changes/refresh-header-efficiency-evidence/expected-facts.tsv`
  with computed `before` values and expected `after` differing only in
  `archived_changes 436 -> 437`; verify
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/refresh-header-efficiency-evidence`
  and `openspec validate refresh-header-efficiency-evidence --strict` pass.
- [x] 1.2 Confirm no heavy build/test/measurement is running; verify the
  worktree contains only this change directory and check the existing
  `build-release-com` cache options (Release, COM ON, iceoryx2 backend,
  Ninja) and timestamps of `compile_commands.json`/`CMakeCache.txt` relative
  to `include/nexigen/tracing/span_record.hpp` (`2027-01-01 01:38`) and
  current commits.

## 2. Refresh point-in-time evidence on current HEAD

- [x] 2.1 Reconfigure and build the cached `build-release-com` tree from
  current `HEAD` sequentially: `cmake -S . -B build-release-com -G Ninja`
  (preserve cached options) then `cmake --build build-release-com -j 64`.
  Verify configure/build succeed, cache still reports Release/COM=ON/
  iceoryx2, `compile_commands.json` is newer than current header/CMake
  changes, and the tree is healthy before measuring.
- [x] 2.2 On a quiet host run
  `python3 cmake/measure_header_cost.py --root . --build-dir build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`
  sequentially (48 headers × 6 = 288 `-fsyntax-only` compiles; no other heavy
  job in parallel). Verify the protocol header is
  `# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5`, exactly the 48
  headers from `cmake/header-cost-sample.txt` appear as nine-column rows with
  `runs=5` and date `2027-01-01`, every sample is below 5 000 ms, and
  `python3 tests/quality/measurement_calibration_test.py` plus
  `python3 cmake/measure_header_cost.py --self-test` pass. Rerun on a quiet
  host if a sample is over bound or noisy rather than changing the protocol.
- [x] 2.3 Sequentially after 2.2 run
  `python3 cmake/release_bar.py --root . --skip-heavy` (internally 192
  sequential compiles plus static gates). Verify the report header is
  `# gate\tverdict\tdetail`, the twelve canonical gates appear in
  `release_bar.py::gates(root, True)` order, verdicts are 8 PASS / 0 FAIL /
  4 SKIP (coverage, fuzzing, mutation, latency with their absent-artifact
  reasons), and one PASS `header-cost` row reports 48 headers with
  median/p95/worst spread matching the fresh measurement; verify
  `python3 cmake/release_bar.py --self-test` and
  `python3 tests/quality/measurement_calibration_test.py` pass.

## 3. Synchronize current-state documentation

- [x] 3.1 Update the "Sampled header cost" paragraph in
  `docs/agents/quality-gates.md` with the refreshed values read verbatim from
  `quality/header-cost.tsv` and `quality/release-bar.tsv`: date (`2027-01-01`),
  max median and its header, max p95/max and header, spread range and worst
  header, whether worst spread exceeds the 15 % warning, and the live
  release-bar `header-cost PASS` row; keep protocol/sample/288-compiles
  wording, 5 000 ms hard bound, point-in-time-not-threshold wording and ADR
  references (0060, 0137, 0138, 0140, 0141, 0142). Verify every quoted number
  matches its artifact row via a small read-only comparison and
  `python3 cmake/check_quality_gates_docs.py --root .` plus
  `python3 cmake/check_docs_links.py --root .` pass.
- [x] 3.2 Update the current-state header-cost/release-bar statements in
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`
  and `docs/project-overview-rus.md` to the refreshed date/values/worst header
  and report row, leaving historical dated records (ADR 0137, older
  architecture-rules entries, old CHANGELOG sections) untouched. Add a new
  dated `Refinement log` entry in `docs/agents/architecture-rules.md` and a
  `CHANGELOG.md` Unreleased section for `refresh-header-efficiency-evidence`.
  If `docs/project-overview-rus.md` changes, regenerate its paired `.doc`
  with `scripts/regenerate-rus-docs.py` when LibreOffice is available, else
  record the limitation. Verify updated docs pass `check_docs_links.py`,
  `check_quality_gates_docs.py`, `check_architecture_docs.py` and
  `tests/quality/quality_gates_docs_gate_test.py`; confirm the generated
  `<!-- quality-gates-summary:begin/end -->` region is byte-identical.
- [x] 3.3 Confirm the diff is evidence/docs-only: `git diff --name-only`
  contains only `quality/header-cost.tsv`, `quality/release-bar.tsv`, the
  listed docs/CHANGELOG/refinement records, optional regenerated `.doc`,
  `tests/quality/wide_header_closure_test.py` (only the hardcoded header-cost
  date expectation `2026-12-31` -> `2027-01-01`) and change/closeout records;
  no `include/`, `src/`, `tools/`, CMake, schema, config, budget, spec or ADR
  file changed. Confirm no `include/`
  header was touched (no Doxygen updates needed) and no architecture topology
  changed (no Mermaid updates needed).

## 4. Verification and closeout

- [x] 4.1 Run verification sequentially with `-j 64` (never heavy jobs in
  parallel): `python3 tests/quality/measurement_calibration_test.py`,
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci --j 64`
  (Debug configure/build, 100% CTest and gates), and the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64` covering Debug, Release
  (`-O3 -march=native -flto` with latency gates), ThreadSanitizer
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer
  (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and COM-free modes. Verify 100% tests
  pass in every cell with only existing named skips, all gates are green, and
  no file outside the evidence/docs scope changed during verification.
- [x] 4.2 Validate change records and prepare archive closeout: confirm
  `expected-facts.tsv` still matches computed `before` facts and changes only
  `archived_changes 436 -> 437`, run
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/refresh-header-efficiency-evidence`,
  `openspec validate refresh-header-efficiency-evidence --strict`, and
  `openspec status --change refresh-header-efficiency-evidence`; confirm the
  worktree contains only intended files and commit the change. Verify
  `git status --short --untracked-files=all` is clean after commit.

## Workflow follow-up

- Archive `refresh-header-efficiency-evidence` after review; update generated
  facts regions so `archived_changes 436 -> 437` and record append-only
  archive-fact closeout corrections via
  `python3 cmake/record_archive_fact_corrections.py --root . --write --successor refresh-header-efficiency-evidence --date 2027-01-01`
  when check mode requires it; update active facts/ledger-row prose in
  `AGENTS.md`, `docs/agents/quality-gates.md`, `quality/traceability*.tsv` and
  the documentation-integrity assertion if the new ledger count requires it.
- Run `python3 cmake/check_architecture_docs.py --root . --write` and verify
  post-archive facts `18/534/480/54/276/22/251/1928/5931/141/437` with the
  updated ledger row count; run strict OpenSpec validation,
  `scripts/run-quality-gates.sh`, docs/calibration/gate checks, and verify a
  clean committed worktree with no production/header/contract/schema/budget
  changes.
