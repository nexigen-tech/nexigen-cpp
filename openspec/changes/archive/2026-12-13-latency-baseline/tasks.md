# Tasks

## 1. Harness skeleton

- [x] 1.1 Add `NEXIGEN_BUILD_LATENCY_BENCHMARKS` (default OFF) to the root `CMakeLists.txt` and a `benchmarks/latency/CMakeLists.txt` that builds `nexigen-latency`, linking the production libraries it measures and nothing else. Verify a default configure creates no such target and an opt-in configure builds it.
- [x] 1.2 Implement `benchmarks/latency/clock.hpp`: `CLOCK_MONOTONIC_RAW` reads, `sched_setaffinity` pinning with an explicit failure path, and the `--cpu` option. Verify a run on a restricted cpuset exits non-zero with the affinity error.
- [x] 1.3 Implement `benchmarks/latency/stats.hpp`: preallocated sample buffer, percentile from a sorted copy, median-of-repeats. Verify with the unit test that p50/p99/p99.9 of a known vector match hand-computed values.

## 2. The five scenarios

- [x] 2.1 `supervisor_tick` — one tick through the `exec` supervisor against an in-process, fake-clock harness. Verify the row appears and the loop performs no allocation after warmup.
- [x] 2.2 `com_publish_receive` — publish→receive round trip on an iceoryx2 service, COM builds only; exit 2 with the missing-option message otherwise. Verify both the row and the failure path.
- [x] 2.3 `logging_emit_drain` — wait-free emit → consumer drain through the logging pipeline. Verify the row and that the drain consumes every emitted record.
- [x] 2.4 `recorder_capture_pwrite` — capture → segment write on a file under the build directory (`SessionWriter::append` flushes its buffer with `write(2)`; the row name follows P3-40). Verify the row and that the file is removed after the run.
- [x] 2.5 `waitset_try_wait_drain` — wake via `try_wait` → drain. Verify the row and that the loop exits on the wake rather than on a timeout.

## 3. Artifact and runner script

- [x] 3.1 Emit the artifact header exactly as the spec states and one row per scenario, with `method` bumped by hand on any harness change. Verify the header characters are tabs and the file has six name columns plus the values.
- [x] 3.2 Add `scripts/run-latency.sh <build-dir> [output]`: run the five scenarios with `N=10000`, `repeats=5`, warmup 25 %, and write `quality/latency.tsv` atomically (temp file + rename). Verify a failed scenario leaves no partial artifact.

## 4. Checker

- [x] 4.1 Implement `cmake/check_latency.py` with `--root`, `--file`, `--now`, `--report` and `--self-test`: header shape, one row per declared scenario, non-negative integers, samples ≥ 10 000, repeats ≥ 5, freshness ≤ 7 days, and a warning when `method` differs between rows. Verify `--self-test` covers each rule.
- [x] 4.2 Add `tests/quality/latency_gate_test.py` following the existing gate-test pattern: a complete artifact passes, a missing scenario fails, a stale timestamp fails, a short sample count fails, `--report` prints the p99.9 per scenario. Verify all cases pass.

## 5. Release bar and nightly job

- [x] 5.1 Add the `latency` row to `cmake/release_bar.py`: SKIP naming the absent artifact when `quality/latency.tsv` is missing, PASS printing the worst p99.9 and the host otherwise; no threshold. Verify both verdicts locally.
- [x] 5.2 Add the schedule-only job `latency-nightly` to `.github/workflows/ci.yml` on `[self-hosted, linux, nexigen-cgroup]`: configure with the benchmark option and COM enabled, run `scripts/run-latency.sh`, upload `quality/latency.tsv` as an artifact, fail on any non-zero exit. Verify the YAML parses and the job is not triggered on pull requests.

## 6. Records

- [x] 6.1 Write `docs/adr/0038-latency-measurement.md`: the five scenarios, the clock, the pinning, the warmup/sample/repeat policy, the artifact schema, the same-host rule, the measured baseline from the first pinned run, and the explicit decision that no budget exists until `latency-budget` has an observation series.
- [x] 6.2 Update `docs/agents/quality-gates.md` with the new gate row, the artifact, the nightly job and the report-only status.
- [x] 6.3 Update `TODO.md` P3-40 to show the measurement half done, leaving the budget, the regression rule, the injection test and the metric to `latency-budget`.
- [x] 6.4 Add a `CHANGELOG.md` entry with the first measured numbers and the phase boundary.

## 7. Close out

- [x] 7.1 Run `scripts/run-quality-gates.sh`, `python3 cmake/check_latency.py --root . --self-test` and `python3 tests/quality/latency_gate_test.py`. Verify all three are green.
- [x] 7.2 Run `python3 cmake/release_bar.py` and confirm `latency SKIP` without the artifact; with a captured artifact confirm `latency PASS`.
- [x] 7.3 Run `graphify update .`, close the change's tasks and archive it with `openspec archive latency-baseline`. Verify `openspec list` shows only `latency-budget` (after it is declared) or nothing.
