# Tasks

## 1. Archive the finished changes

- [ ] 1.1 Run `openspec archive shim-removal` and inspect the resulting spec moves. Verify `git diff --stat` shows only `openspec/` paths and `openspec list` no longer prints the change.
- [ ] 1.2 Run `openspec archive split-application` the same way. Verify `openspec list` shows neither change.

## 2. Coverage: shared modules (both trees count the same sources)

- [ ] 2.1 Add tests that execute the uncovered `src/logging/log_frame.cpp` (32 of 32 lines): frame encode/decode round-trip, malformed frame rejection and the level/length fields. Verify the new tests pass and the file reports 0 uncovered lines.
- [ ] 2.2 Add tests for the uncovered `src/exec/suite/suite_supervisor.cpp` (166 lines) and `src/exec/control/execution_manager.cpp` (51 lines): suite admission, restart/backoff, stop-path transitions and the manager error branches. Verify `exec` coverage rises and no test opens a real device.
- [ ] 2.3 Add tests for the uncovered `src/hub/http_server.cpp` (42 lines): request parsing, route dispatch, body limits and error responses, over an in-process socket. Verify `hub` stays ≥ 95 %.
- [ ] 2.4 Add tests for the uncovered `src/metrics/provider.cpp` (25 lines) and `include/nexigen/metrics/exponential_histogram.hpp` (21 lines): provider registration/lookup failures and histogram percentile/bucket edges. Verify both files drop their uncovered count.
- [ ] 2.5 Add tests for the uncovered `src/chrono/time_base_publisher.cpp` (16), `time_base_client.cpp` (11) and `phc_cross_timestamp.cpp` (11): publish/ack edges and the host-domain fallback. Verify `chrono` stays ≥ 96 %.
- [ ] 2.6 Re-run `scripts/validate.sh --tier coverage --j 64`. Verify the report prints `TOTAL` at or above 95.0 % and every module floor in `quality/ratchet.tsv` still passes.

## 3. Coverage: COM tree

- [ ] 3.1 Re-run `scripts/validate.sh --tier coverage-com --j 64`. Verify `TOTAL` is at or above 95.0 % and `synchro`, `com`, `hw` and `tools-hw` are unchanged or better; if any shared-module test cannot run in this tree, record the reason instead of adding an exclusion.

## 4. Raise the floors and close the two changes

- [ ] 4.1 Change the two `coverage.total` rows in `quality/ratchet.tsv` from 94.1/94.5 to 95.0 (default and `com` scope). Verify `python3 cmake/check_ratchet.py --root .` accepts 50 gates and the ADR column still names `0010-honest-coverage-baseline.md`.
- [ ] 4.2 Mark `raise-aggregate-coverage` tasks 5.2, 6.1, 6.2 and 7.1 complete with the measured numbers. Verify `openspec list` shows it at 15/15.
- [ ] 4.3 Mark `quality-9-5` task 5.2 complete with the measured aggregate. Verify `openspec list` shows it at 67/67.
- [ ] 4.4 Run `openspec archive raise-aggregate-coverage` then `openspec archive quality-9-5`. Verify `openspec list` shows only `close-hygiene`.

## 5. Recorded header cost

- [ ] 5.1 Run `python3 cmake/measure_header_cost.py --build-dir build-release-com` and write `quality/header-cost.tsv` from the current 30-header sample. Verify every sampled header is present and the median is recorded with the run date (expected near 465 ms; a large deviation is recorded as a finding, not smoothed).
- [ ] 5.2 Run `python3 cmake/release_bar.py` and commit the refreshed `quality/release-bar.tsv`. Verify the `header-cost` row reports 30 headers with a median within noise of `quality/header-cost.tsv`, and that the verdict is `PASS` against the 5 000 ms hard bound.

## 6. One baseline horizon

- [ ] 6.1 Move the 28 `cmake/public-surface.tsv` deadlines from 2027-06-30 to 2027-03-31. Verify `python3 cmake/check_layering.py` passes and the file still lists 28 rows.
- [ ] 6.2 Move `header_closure_over_50` in `quality/build-budget.tsv` to 2027-03-31, drop the date on `json_direct_carriers` (17/17 already met) and add a reason line for `json_reach_share` keeping 2028-06-30 (program closed at 10.4 % against 10.9 %). Verify `python3 cmake/check_build_budget.py --root .` passes.
- [ ] 6.3 Decide the `quality/quarantine.tsv` `exec-team` row dated 2026-12-21: re-admit the test with recorded evidence of clean runs, or extend the date with a new reason. Verify `python3 cmake/check_flake_policy.py --root .` passes and the row carries a future date.

## 7. The `diagnostics` decision

- [ ] 7.1 Write `docs/adr/0037-diagnostics-as-leaf-module.md`: role, Ca = 0 is expected for a leaf, the install/package consumer, and the revisit criterion. Verify the ADR index or `docs/architecture.md` links it if the other ADRs are linked there.

## 8. Close out

- [ ] 8.1 Update `CHANGELOG.md` (coverage target met, archived changes, refreshed header cost, re-dated baselines, ADR 0037) and `TODO.md` (coverage item closed, JSON deferral note). Verify no stale "open" line remains for these items.
- [ ] 8.2 Run `scripts/run-quality-gates.sh` and `python3 cmake/check_ratchet.py --root .` on the final tree. Verify both are green.
- [ ] 8.3 Run `graphify update .` after the last test edit. Verify `graphify-out/graph.json` is refreshed and no source file is left unparsed.
