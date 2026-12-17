# Proposal

## Why

`app-compile-surface-wave2` (commit `9ab088f`, archived 2026-12-17) shipped with task 5.1 still
open:

> Compile and pass 100% of unit/integration/CLI tests under Debug, Release
> (`-O3 -march=native -flto` with latency gates), TSan and ASan with `-j 64`, including COM
> and COM-free configurations and all app/policy/compile-surface/packaging tests.

The change was verified through focused app/policy/packaging/coverage/tidy checks only, so the
repository has no authoritative 100% matrix verdict for its current `HEAD`. The archived
wave2 tasks stay frozen; the debt is closed by a new change that runs the full matrix and
records the evidence instead of editing the archive.

No existing local command closes the gap:

- **`scripts/validate.sh --tier ci` is parallel and incomplete.** It runs Debug and then
  background-launches `build-release`, `build-asan` and `build-tsan` with `&` (`validate.sh`
  lines 306-325), directly contradicting the rule added to `AGENTS.md` in `9ab088f`: "Never
  run heavy builds or test suites in parallel ... one `-j 64` build/test run at a time".
  Concurrent `-j 64` compilations can exhaust the 122 GiB host and trigger the OOM killer.
- **The same loop can report a false green.** A missing configuration directory is printed as
  `missing, skipped`; the loop builds without `-j 64` (the script defaults `JOBS=16` and passes
  no `-j` to `cmake --build`), never configures or verifies a tree's flags, has no COM-free/COM
  axis, and decides green by grepping `tests passed, 0 tests failed` in a log instead of
  parsing test totals and requiring a non-empty run.
- **There is no full-matrix command or manifest.** `--tier sanitize` covers only COM-free
  ASan; there is no TSan tier. The CI matrix runs five GCC modes in COM-free mode and a
  separate Debug COM job, not the 2 × 4 Debug/Release/TSan/ASan × COM/COM-free matrix task 5.1
  asks for. `README.md` says all five GCC modes must report `100% tests passed`, but no
  machine-readable matrix definition, per-cell verdict or regression test enforces it.

## What Changes

- **Add the canonical eight-cell manifest `quality/test-matrix.tsv`.** It defines Debug
  (`Debug` + `NEXIGEN_ENABLE_FAULT_INJECTION=ON`), Release (`Release` + `NEXIGEN_NATIVE_ARCH=ON`
  and LTO from `Optimizations.cmake` + `NEXIGEN_STRICT_LATENCY_TESTS=ON`), TSan
  (`RelWithDebInfo` + `NEXIGEN_ENABLE_TSAN=ON`) and ASan/UBSan (`Debug` +
  `NEXIGEN_ENABLE_ASAN=ON` + `ASAN_OPTIONS`/`UBSAN_OPTIONS`) each with COM OFF and ON:
  `debug-nocom`, `debug-com`, `release-nocom`, `release-com`, `tsan-nocom`, `tsan-com`,
  `asan-nocom`, `asan-com`. Row order is the sequential execution order; each row carries the
  configuration name, COM mode, build type, extra CMake args and ctest environment.
- **Add the sequential full-matrix runner `scripts/run-test-matrix.sh` backed by
  `cmake/run_test_matrix.py`.** For each manifest row in order it configures a dedicated tree
  under `build-matrix/<config>` (Ninja, tests/tools/examples ON, explicit
  `NEXIGEN_ENABLE_COM` and row args), builds all targets with `-j 64`, runs the full registered
  CTest set with `-j 64 --output-on-failure` and the row's sanitizer environment, writes logs
  to `<build-tree>/matrix-{configure,build,ctest}.log`, and emits a TSV summary with per-cell
  configure/build/ctest status, passed/failed/skipped test counts and wall time. A cell passes
  only with exit code 0 and a parsed CTest summary showing zero failed tests and a positive
  total (zero-test runs fail explicitly); default fail-fast stops at the first failing cell while
  `--keep-going` runs the remaining cells and reports every failure. Any failure exits
  non-zero and names the cell. `--dry-run`, `--list`, `--build-root`, `--jobs`, `--summary`,
  `--manifest` support inspection; `NEXIGEN_ICEORYX2_SOURCE_DIR` is forwarded as
  `-DFETCHCONTENT_SOURCE_DIR_ICEORYX2` for COM cells as in `validate.sh`. The runner never
  uses background jobs or runs two cells at once.
- **Make `scripts/validate.sh` sequential and honest.** Remove the background/parallel
  Release/ASan/TSan branch from `--tier ci` and run configured cells one at a time (`--serial`
  remains accepted as a no-op for compatibility); default to 64 jobs and pass `-j "$JOBS"` to
  every build and test command; treat a missing expected configuration tree as a failure
  instead of `skipped`; update usage/help text and docs. `--tier ci` stays the fast outer
  loop; the full eight-cell verdict is the new runner.
- **Test the contract mechanically.** Add `tests/quality/test_matrix_runner_test.py` with stub
  `cmake`/`ctest` executables to prove the manifest contains exactly the required eight cells
  and flags/environment, all cells execute in order with configure → build `-j 64` → ctest
  `-j 64`, no processes/cells overlap, Release/TSan/ASan/COM settings match the contract, any
  configure/build/test failure or zero-test/missing-summary/missing-cell case is red and names
  the cell, fail-fast stops while `--keep-going` continues, and `--dry-run` executes nothing.
  Register it in CTest as `nexigen_test_matrix_runner_test` with the Python-absent skip
  pattern, and add it to the `quality/definition-of-done` row/note in
  `quality/traceability.tsv`. Add `--self-test` coverage for manifest validation in
  `cmake/run_test_matrix.py`.
- **Run the matrix and record closure evidence.** After implementation, run the full
  eight-cell sequential matrix with `-j 64` on the final change tree and record in
  `design.md` ("Recorded evidence"): tested revision (`HEAD` and the applied change state),
  exact commands, date/host, per-cell configure/build/ctest wall times and
  passed/failed/skipped/total counts (including known
  precondition skips such as `can_vcan_smoke` under sanitizers if they occur), and
  confirmation of zero failures and no omitted cell. Update `CHANGELOG.md` Unreleased,
  `docs/agents/quality-gates.md` with a "Full test matrix" section, `docs/project-brief.md`
  and `README.md` build/check sections, `AGENTS.md` with the runner pointer, and
  `scripts/clean.sh`'s keep list for `build-matrix`. Add the `quality/definition-of-done`
  spec delta (two requirements, eight scenarios); after archive refresh generated facts
  (`requirements 1499 -> 1501`, `scenarios 4269 -> 4277`, `archived_changes 313 -> 314`;
  headers, modules, edges and ADRs unchanged). No `include/` header is touched, so no Doxygen
  comments or architecture Mermaid diagram change is required; `docs/architecture.md` receives
  only refreshed facts via `--write`.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: the full Debug/Release/TSan/ASan × COM/COM-free verification
  matrix is defined by an eight-cell manifest, runs sequentially with `-j 64`, fails on any
  failing, zero-test, missing or omitted cell, and records per-cell evidence; local heavy
  validation (`scripts/validate.sh`) never runs configurations in parallel, defaults to 64
  jobs and fails instead of skipping a missing configured tree.

## Impact

- **Files:** new `quality/test-matrix.tsv`, `scripts/run-test-matrix.sh`,
  `cmake/run_test_matrix.py`, `tests/quality/test_matrix_runner_test.py`; modified
  `scripts/validate.sh`, `scripts/clean.sh`, `tests/CMakeLists.txt`, `quality/traceability.tsv`,
  `AGENTS.md`, `README.md`, `docs/project-brief.md`, `docs/agents/quality-gates.md`,
  `CHANGELOG.md`, `openspec/specs/quality/definition-of-done/spec.md` (via archive), and the
  generated facts regions after archive. No `include/`, `src/`, module, link-graph, target or
  public-surface changes are planned.
- **Gates:** `nexigen_test_matrix_runner_test`,
  `python3 cmake/run_test_matrix.py --self-test`, `scripts/run-quality-gates.sh`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `openspec validate close-full-test-matrix --strict`, and the full eight-cell matrix run
  itself.
- **Performance / latency / memory:** no product runtime, hot-path, allocation or latency
  behavior changes. The runner is sequential by construction and every cell uses its declared
  flags (Release native architecture + LTO with strict latency gates; ASan/UBSan abort/halt
  environment; TSan `RelWithDebInfo` + `NEXIGEN_ENABLE_TSAN=ON`). Local build/test parallelism
  is `-j 64` per cell and never across cells, avoiding concurrent-compilation OOM risk.
- **Risk:** the matrix is long (dominated by TSan and ASan CTest runs) and may surface a
  latent regression or flake; the change must not retry, filter or mask it — diagnose and fix
  it or record the blocker instead of claiming closure. The runner's unit tests use stub
  `cmake`/`ctest` so they do not require a compiler or build tree; `build-matrix/` is already
  ignored by the existing `build-*/` rule.
