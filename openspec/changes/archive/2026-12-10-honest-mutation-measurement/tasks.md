# Tasks

## 1. Honest scoring reader

- [x] 1.1 Add `cmake/mutation_score.py` implementing D1-D3: exclude `tests/`, attribute shared headers by path, report `mutants/killed/survived/timeout/borrowed/strict/effective`. Verify `python3 cmake/mutation_score.py --self-test` passes and fails when the fixture is changed to credit a test-only or borrowed mutant.
- [x] 1.2 Switch `scripts/run-mutation.sh` to the new reader and emit schema v2. Verify by rescoring the existing 2026-12-08 reports without rerunning Mull: `core` = 334 owned / 222 killed / 71 survived / 41 timeout / 66.5, `chrono` = 244 / 192 / 47 / 5 / 78.7 with 165 borrowed, `com` = 226 / 226 / 0 / 0 / 100.0 with 123 borrowed.
- [x] 1.3 Extend `cmake/check_mutation.py` for schema v2: `killed + survived + timeout == mutants`, strict score against the floor, the 15% timeout cap, seven-day freshness. Verify `check_mutation.py --self-test` covers a good file, an arithmetic mismatch, an expired row and a timeout-cap breach.
- [x] 1.4 Document strict vs effective, ownership and the timeout cap in `docs/agents/quality-gates.md`. Verify the documented commands run as written.

## 2. Re-baseline the gate

- [x] 2.1 Recompute `quality/mutation.tsv` from the existing reports and keep the 65.0 floors. Verify `python3 cmake/check_mutation.py` passes and `python3 cmake/release_bar.py --skip-heavy` reports `mutation PASS`.
- [x] 2.2 Verify cache invalidation: edit one `tests/core` assertion, rerun the `core` mutation job, and confirm no stale result is reused (`Reusing N cached result(s)` must not hide the change). If it does, switch the nightly invocation to a fresh cache directory and record the flag in `docs/agents/quality-gates.md`.
- [x] 2.3 Confirm the nightly producer writes schema v2 by running `scripts/run-mutation.sh <build-dir> /tmp/opencode/mutation-check.tsv` on the COM-enabled build. Verify the header has eight columns and every module row satisfies the arithmetic.

## 3. Core survivors

- [x] 3.1 Add behavior tests for the `thread_management.hpp` cluster (20 survivors): inherited attributes, empty-spec fallback, required-application rollback. Verify the cluster's survivor count drops in `quality/mutation-survivors.tsv`.
- [x] 3.2 Add behavior tests for `detail/json_field.hpp` (12) and `shard_pool.hpp` (11): malformed field types, slot exhaustion, TLS-cache overflow. Verify both clusters shrink.
- [x] 3.3 Add behavior tests for `settings_io.hpp` (7) and `app_id.hpp` (6): missing files, invalid values, id validation. Verify both clusters shrink.
- [x] 3.4 Re-measure `core` and raise `mutation.score core` from 65.0 to the measured value (provisional 70.0) with a target date. Verify `check_ratchet.py` accepts the rise and rejects a rollback.

## 4. Chrono survivors

- [x] 4.1 Add behavior tests for `time_sync_monitor.cpp` (15 survivors): offset spikes, degraded/healthy transitions, sample rejection. Verify the cluster shrinks.
- [x] 4.2 Add behavior tests for `detail/domain_map.hpp` (8) and `stamp_source.hpp` (6): anchor/scale arithmetic, non-regressing stamps, fallback path. Verify both clusters shrink.
- [x] 4.3 Re-measure `chrono` and raise `mutation.score chrono` from 65.0 to the measured value (provisional 82.0) with a target date. Verify `check_ratchet.py` accepts the rise and rejects a rollback.

## 5. Integration

- [x] 5.1 Build and pass 100% of the unit suites under Debug, Release (`-O3 -march=native -flto` with latency gates), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`). Verify each `ctest --output-on-failure` reports `100% tests passed`.
- [x] 5.2 Run `python3 cmake/release_bar.py --skip-heavy` and `scripts/run-quality-gates.sh`. Verify `mutation PASS`, no new SKIP, and that the fast gates stay green.
- [x] 5.3 Run the full `scripts/run-mutation.sh` on the nightly build and verify the new scores are reproducible on a second run (no timeout flake changes a row by more than one mutant).

## Workflow follow-up

- Archive the change after review confirms the honest scores and the raised floors.
- Verify the archived change and that `openspec list` no longer shows it.
