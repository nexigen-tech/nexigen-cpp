# Tasks

## 1. Baseline and change records

- [x] 1.1 Confirm the change baseline on clean `HEAD` (`74d91591`): copy the
  current `quality/header-cost.tsv` statistics (date `2026-12-31`, max median
  3 117.9 ms and max p95/max 3 222.4 ms on
  `synchro/detail/sync_consumer_impl.hpp`, spread range 1.6 %–23.6 %, worst
  23.6 % on `exec/suite/suite_manifest.hpp`) and the current
  `quality/release-bar.tsv` row (`8 PASS / 0 FAIL / 4 SKIP`,
  `header-cost PASS 48 header(s): median 477 ms, p95 3069 ms, worst spread
  14.5% on wire/can/can_message.hpp (136.4s)`) plus the stale prose numbers
  in the five active docs as before-values; verify
  `openspec/changes/refresh-quality-evidence-hygiene/expected-facts.tsv`
  declares the computed `before` facts with only `archived_changes 433 -> 434`
  and passes `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/refresh-quality-evidence-hygiene`
  and `openspec validate refresh-quality-evidence-hygiene --strict`.
- [x] 1.2 Ensure no heavy build/test/mutation/latency process is running
  before measurement (`ps` check) and that the worktree contains only this
  change directory; verify `git status --short --untracked-files=all` lists
  only `openspec/changes/refresh-quality-evidence-hygiene/` and record the
  old `build-release-com/CMakeCache.txt` (2026-12-29) and
  `compile_commands.json` (2026-12-31 02:51) timestamps as the pre-refresh
  baseline.

## 2. Refresh evidence artifacts on current HEAD

- [x] 2.1 Reconfigure and build the existing `build-release-com` tree from
  the current `HEAD` using its cached options (Release, `NEXIGEN_ENABLE_COM=ON`,
  `NEXIGEN_COM_BACKEND=iceoryx2`, Ninja, CMake ≥ 3.28):
  `cmake -S . -B build-release-com -G Ninja` (preserving cached options) then
  `cmake --build build-release-com -j 64` sequentially. Verify configure and
  build succeed, `CMakeCache.txt` still reports Release/COM=ON/iceoryx2,
  `compile_commands.json` is newer than the ADR 0140 CMake changes, and
  `build-release-com` is healthy before measuring.
- [x] 2.2 On a quiet host run
  `python3 cmake/measure_header_cost.py --root . --build-dir build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`
  (48 headers × 6 = 288 sequential `-fsyntax-only` compiles; no other heavy
  job in parallel). Verify the output header is
  `# protocol	measure-header-cost-v1	warmup=1	rounds=5`, exactly the 48
  headers from `cmake/header-cost-sample.txt` appear as nine-column rows with
  `runs=5` and date `2026-12-31`, every sample is below the 5 000 ms hard
  bound, `python3 tests/quality/measurement_calibration_test.py` passes, and
  `python3 cmake/measure_header_cost.py --self-test` passes. If a sample is
  over the bound or the host was loaded, rerun on a quiet host rather than
  changing sample/runs/bound.
- [x] 2.3 Sequentially after 2.2 run
  `python3 cmake/release_bar.py --root . --skip-heavy` (internally 192
  sequential compiles plus static gates). Verify the report header
  `# gate	verdict	detail`, the canonical twelve gates in `gates(root, True)`
  order, 8 PASS / 0 FAIL / 4 SKIP (coverage, fuzzing, mutation, latency with
  their absent-artifact reasons), and one PASS `header-cost` row reporting 48
  headers with median/p95/worst spread matching the fresh measurement; verify
  `python3 cmake/release_bar.py --self-test` passes and
  `python3 tests/quality/measurement_calibration_test.py` still passes.

## 3. Synchronize current-state documentation

- [x] 3.1 Update the "Sampled header cost" paragraph in
  `docs/agents/quality-gates.md` with the refreshed values read verbatim from
  `quality/header-cost.tsv` and `quality/release-bar.tsv`: current date
  (`2026-12-31`), max median and its header, max p95/max and header, spread
  range and worst-spread header, and the live release-bar `header-cost PASS`
  row text; keep the protocol/sample/288-compiles description, 5 000 ms hard
  bound, "timings are point-in-time evidence, not thresholds" wording and ADR
  references accurate. Verify every quoted number matches its artifact row
  (for example with a small read-only Python comparison) and
  `python3 cmake/check_quality_gates_docs.py --root .` plus
  `python3 cmake/check_docs_links.py --root .` pass.
- [x] 3.2 Update the current-state header-cost and release-bar statements in
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`
  and `docs/project-overview-rus.md` to the same refreshed values, date,
  worst-spread header and fresh report date; leave historical dated records
  untouched (ADR 0137 and other ADRs, existing dated entries in
  `docs/agents/architecture-rules.md`, old `CHANGELOG.md` entries). Add a new
  dated `Refinement log` entry in `docs/agents/architecture-rules.md` and a
  `CHANGELOG.md` Unreleased section for `refresh-quality-evidence-hygiene`
  recording the refreshed artifacts, synchronized docs and unchanged
  contracts/facts. Verify the updated docs pass
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_quality_gates_docs.py --root .` and
  `python3 cmake/check_architecture_docs.py --root .`, and that old quoted
  numbers remain only in historical dated records.
- [x] 3.3 Confirm the diff is docs/evidence-only: `git diff --name-only`
  contains only `quality/header-cost.tsv`, `quality/release-bar.tsv`, the
  listed docs, `CHANGELOG.md` and change records; no `include/`, `src/`,
  `tests/`, `tools/`, CMake, schema, config, budget, spec or ADR files
  changed. Verify no `include/` header was touched (so no Doxygen comment
  updates are required) and no architecture topology changed (so no Mermaid
  diagram updates in `docs/architecture.md` are required), and confirm the
  generated `<!-- quality-gates-summary:begin/end -->` region is byte-identical.

## 4. Full verification and closeout

- [x] 4.1 Run the verification bar sequentially with `-j 64` (never run heavy
  jobs in parallel): `python3 tests/quality/measurement_calibration_test.py`,
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci --j 64`
  (Debug configure/build, 100% CTest and gates), and the four-configuration
  test matrix `scripts/run-test-matrix.sh -j 64` covering Debug, Release
  (`-O3 -march=native -flto` with latency gates),
  ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer
  (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and COM-free modes. Verify 100% tests
  pass in every cell with only existing named skips, all gates are green, and
  no file outside the docs/evidence scope changed during verification.
- [x] 4.2 Re-verify change records and closeout readiness: confirm
  `expected-facts.tsv` still matches computed `before` facts and changes only
  `archived_changes 433 -> 434`, run
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/refresh-quality-evidence-hygiene`,
  `openspec validate refresh-quality-evidence-hygiene --strict`, and
  `openspec status --change refresh-quality-evidence-hygiene`; confirm the
  worktree contains only intended files and commit the change. Verify
  `git status --short --untracked-files=all` is clean after commit.

## Workflow follow-up

- Archive `refresh-quality-evidence-hygiene` after review; verify facts change
  only `archived_changes 433 -> 434` (update generated fact regions via
  `python3 cmake/check_architecture_docs.py --root . --write` if required),
  run `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_quality_gates_docs.py --root .`, `openspec validate refresh-quality-evidence-hygiene --strict`
  and archive-fact closeout checks; record ledger corrections only if the
  policy requires them, and verify the committed worktree is clean.
