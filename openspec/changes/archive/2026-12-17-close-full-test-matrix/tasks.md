# Tasks

Build and test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). No retry masking, test filters/exclusions or lowered thresholds are allowed. No
files under `include/` change, so no Doxygen comments or architecture Mermaid diagram updates
are required; generated architecture facts only refresh after archive.

## 1. Canonical matrix manifest and sequential runner

- [x] 1.1 Add `quality/test-matrix.tsv` with the strict five-column header
  `# config<TAB>com<TAB>build_type<TAB>cmake_args<TAB>ctest_env` and exactly the eight rows in
  order: `debug-nocom`, `debug-com` (Debug, `-DNEXIGEN_ENABLE_FAULT_INJECTION=ON`, env `-`);
  `release-nocom`, `release-com` (Release, `-DNEXIGEN_NATIVE_ARCH=ON
  -DNEXIGEN_STRICT_LATENCY_TESTS=ON`, env `-`); `tsan-nocom`, `tsan-com` (RelWithDebInfo,
  `-DNEXIGEN_ENABLE_TSAN=ON`, env `-`); `asan-nocom`, `asan-com` (Debug,
  `-DNEXIGEN_ENABLE_ASAN=ON`, env
  `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1;UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1`).
  All COM-free rows have `com=OFF`, all COM rows `com=ON`. Verify parsing/validation with the
  runner self-test from 1.2.
- [x] 1.2 Add `cmake/run_test_matrix.py` implementing manifest parsing/validation (exact
  header/fields, eight required cells, unique names, required build type/CMake args/env, reject
  missing/extra/malformed rows before running), CLI (`--root`, `--manifest`, `--build-root`,
  `-j/--jobs` default 64 positive integer, `--summary`, `--dry-run`, `--keep-going`, `--list`,
  `--self-test`), sequential execution over rows, and logs/summary. Each cell configures
  `cmake -S <root> -B <build-root>/<config> -G Ninja -DCMAKE_BUILD_TYPE=... -DNEXIGEN_ENABLE_COM=... -DNEXIGEN_BUILD_TESTS=ON -DNEXIGEN_BUILD_TOOLS=ON -DNEXIGEN_BUILD_EXAMPLES=ON
  <row args>` (append `-DFETCHCONTENT_SOURCE_DIR_ICEORYX2=$NEXIGEN_ICEORYX2_SOURCE_DIR` for COM
  cells when set), builds `cmake --build <dir> -j <jobs>`, and tests `ctest --test-dir <dir> -j
  <jobs> --output-on-failure` with the row env; write
  `<dir>/matrix-{configure,build,ctest}.log` and summary TSV with columns
  `config,com,build_type,configure,build,ctest,tests_total,tests_passed,tests_failed,tests_skipped,wall_s,result`
  (printing it at the end). Require exit 0, positive test total and parsed `0 tests failed out
  of N` (a zero-test run fails explicitly; do not rely on `--no-tests=error`); record skipped
  tests/count explicitly; fail fast by default, continue with
  `--keep-going`, always exit non-zero on any failure/missing cell; never use background jobs,
  retries or filters. `--dry-run` prints all commands without creating files or spawning
  processes; add `--self-test` manifest validation scenarios.
- [x] 1.3 Add executable `scripts/run-test-matrix.sh` as a thin `set -euo pipefail` wrapper
  resolving the repo root and `exec python3 "$ROOT/cmake/run_test_matrix.py" --root "$ROOT" "$@"`.
  Verify `scripts/run-test-matrix.sh --list` prints the eight cells and
  `scripts/run-test-matrix.sh --dry-run` prints the exact configure/build/ctest commands for
  all eight cells without executing them.

## 2. Contract tests and traceability wiring

- [x] 2.1 Add `tests/quality/test_matrix_runner_test.py` (`unittest`; no compiler/build tree):
  temporary fixture repo/manifest plus stub `cmake`/`ctest` executables on `PATH` that log
  ordered start/end markers and can fail selected steps. Cover: committed manifest has exact
  eight cells/order/com modes/build types/required flags/env; malformed manifest, wrong
  type/flag/env, duplicate/missing/unknown cell and invalid `-j` values are rejected; success
  path runs configure → build `-j 64` → ctest `-j 64` for every cell with row args/env (ASan env
  only on ASan cells), proves no cell/process overlap, parsed positive counts and eight `PASS`
  summary rows; configure/build/ctest failure, zero-test/missing expected summary and missing
  cell all exit non-zero and name the cell; fail-fast leaves later cells `NOT RUN` while
  `--keep-going` runs them and reports all results; absent build tree is configured rather
  than skipped; `--dry-run` spawns no subprocess and creates no build/summary files.
- [x] 2.2 Register `nexigen_test_matrix_runner_test` in `tests/CMakeLists.txt` in the
  `if(NEXIGEN_COMPLEXITY_PYTHON)` quality block (`LABELS "quality"`, `TIMEOUT 300`, existing
  Python-absent skipped fallback pattern with `SKIP_RETURN_CODE 77`), and add the test to the
  `quality/definition-of-done` row/note in `quality/traceability.tsv`. Run
  `python3 -m unittest tests/quality/test_matrix_runner_test.py` (or the CTest entry),
  `python3 cmake/run_test_matrix.py --self-test`, and `python3 cmake/check_traceability.py
  --root .`; verify green.

## 3. Make `scripts/validate.sh` sequential and `-j 64` honest

- [x] 3.1 In `scripts/validate.sh`, change default jobs to `JOBS="${JOBS:-64}"` and pass
  `-j "$JOBS"` to every `cmake --build` and `ctest` invocation across `module`, `ci`, coverage,
  viewers, sanitize and tidy paths. Replace the `ci` tier's background `&`/pidfile
  Release/ASan/TSan branch with a blocking sequential loop in fixed order (build then ctest per
  tree, logged to `<cfg>/validate-config.log`), keep `--serial` accepted as a compatibility
  no-op, update header/usage comments to say all tiers are sequential, and make a missing
  expected tree a named failure instead of `missing, skipped`. Require a parsed non-empty `0
  tests failed` CTest summary for every config rather than a loose grep; keep tier names,
  static gates, thresholds and log locations compatible.
- [x] 3.2 Verify script behavior without running the heavy matrix: run `bash -n
  scripts/validate.sh`, inspect the `ci` branch for zero background/pidfile launches and
  `-j "$JOBS"` propagation, confirm `--serial` still parses, confirm a fixture/missing-tree path
  fails red (or test/dry inspection per implementation), and run the existing
  `tests/quality/architecture_facts_integration_test.py` scenario plus
  `scripts/validate.sh --tier module --modules core --j 64` if a Debug tree is present. Do not
  run parallel builds.

## 4. Docs, changelog and closure evidence

- [x] 4.1 Update `docs/agents/quality-gates.md` with a "Full test matrix" heavy-tier section
  (`scripts/run-test-matrix.sh -j 64`, `quality/test-matrix.tsv` eight cells, flags/env,
  sequential rule, logs/summary, fail-fast/`--keep-going`, `--dry-run`, distinction from fast
  `--tier ci`); update `README.md` near "All five GCC modes", `docs/project-brief.md` section 5,
  and `AGENTS.md` build rules with the matrix pointer/sequential command; add `build-matrix` to
  `scripts/clean.sh`'s keep list. Verify `scripts/clean.sh --list`/dry behavior and docs links.
- [x] 4.2 Run the authoritative full matrix after all code/script changes are in place:
  record the tested revision (`git rev-parse HEAD` plus applied change working-tree status),
  then run `scripts/run-test-matrix.sh -j 64` on a quiet host with no other heavy build/test
  running. Require all eight cells `PASS`, exit 0, positive test totals, zero failed tests, and
  no omitted cell; record in `design.md` "Recorded evidence" the tested revision, date/host,
  exact command and whether `NEXIGEN_ICEORYX2_SOURCE_DIR` was set (plus path),
  per-cell configure/build/ctest wall times and passed/failed/skipped counts including named
  precondition skips (for example `can_vcan_smoke` if skipped under sanitizers), and confirm
  `build-matrix/test-matrix-summary.tsv` has eight `PASS` rows. If any cell fails, do not retry,
  filter or lower flags: record failing cell/log tail, diagnose and fix root cause or record
  blocker and leave closure tasks open. Do not commit generated logs/summary.
- [x] 4.3 Update `CHANGELOG.md` with a new Unreleased entry summarizing the manifest/runner,
  `validate.sh` sequential/`-j 64`/missing-tree fixes, test coverage, and the recorded
  eight-cell closure result (tested revision, test totals/skips, wall time, zero failures). Note that
  this closes the `app-compile-surface-wave2` task 5.1 verification debt without editing the
  frozen archive. Update `quality/traceability.tsv` note if needed; run
  `python3 cmake/check_vocabulary.py --root .` and `python3 cmake/check_ratchet.py --root .`
  (no threshold changes expected).

## 5. Verification, spec validation and archive

- [x] 5.1 Run the full static gate ladder `scripts/run-quality-gates.sh` plus
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_header_closure.py --root .`,
  `python3 cmake/check_build_budget.py --root .`,
  `python3 cmake/check_module_namespace.py --root .`,
  `python3 cmake/check_detail_privacy.py --root .`,
  `python3 cmake/check_public_surface.py --root .`,
  `python3 cmake/check_com_dependencies.py --root .`,
  `python3 cmake/check_json_free.py --root .`; verify all green and no unrelated
  header/target/edge count changes (expected facts deltas only after archive).
- [x] 5.2 Update the `quality/definition-of-done` delta spec if wording changed, run
  `openspec validate close-full-test-matrix --strict`, inspect `git diff --name-status` for only
  planned tooling/test/docs/spec/evidence files, run `graphify update .`, then archive the
  change. After archive run `python3 cmake/check_architecture_docs.py --root . --write`, verify
  only generated facts cells change (`requirements 1499 -> 1501`, `scenarios 4269 -> 4277`,
  `archived_changes 313 -> 314`; headers/modules/edges/ADRs unchanged), run `--write` again
  (no changes) and check mode, and verify `openspec validate --changes --strict` (no active
  changes) and `openspec validate --specs --strict` pass.

## Workflow follow-up

- Keep the recorded matrix evidence tied to the final commit that includes the runner and
  `validate.sh` fixes; re-run `scripts/run-test-matrix.sh -j 64` if any product source,
  header, CMake, test or build-flag change lands after the recorded run.
- Do not edit the frozen `2026-12-17-app-compile-surface-wave2` archive tasks; the new change's
  recorded evidence and `CHANGELOG.md` entry close task 5.1's verification debt.
- Follow-up work on `metrics/meter.hpp` / `telemetry_core_impl.hpp` compile cost stays separate
  from this verification change.
