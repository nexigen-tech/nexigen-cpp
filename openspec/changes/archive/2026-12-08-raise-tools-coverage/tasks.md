# Tasks

## 1. Baseline measurement

- [x] 1.1 Configure and build the COM coverage tree (`cmake -S . -B build/coverage-com -DNEXIGEN_ENABLE_COVERAGE=ON -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_COVERAGE_RATCHET="$PWD/quality/ratchet.tsv"` then `cmake --build build/coverage-com --target coverage`) and record the current `tools` module percentage as the pre-change baseline. Verify the report prints the `tools` bucket line with a percentage.

## 2. Wire existing daemon glue tests into coverage (D2)

- [x] 2.1 Extend the `-R` filter of the `coverage` custom target in `CMakeLists.txt` to select the non-viewer tool tests and add the `-E` denylist for `*-hw_help` and the live-daemon smoke tests. Verify `cmake --build build/coverage-com --target coverage` runs the `--help`/`hostile_config`/`required_spec`/`safety_sections` tests (visible in the ctest stage) instead of skipping them.
- [x] 2.2 Confirm `nexigen_export_cli` (binary `nexigen_export_cli_tests`) executes under coverage and its executed lines appear in the report. Verify the report shows `tools/nexigen-export/main.cpp` and `mcap_output.cpp` lines as covered.
- [x] 2.3 Confirm the hardware help tests (`nexigen_canrx_hw_help`, `nexigen_cantx_hw_help`) stay excluded from the coverage run. Verify their names are absent from the coverage ctest selection.

## 3. Split the tools bucket (D1)

- [x] 3.1 Add the `tools-hw` bucket to `cmake/coverage_report.py::module_of` (hardware set checked before the viewer check) and to the report's preferred module order. Verify the report renders a `tools-hw` row and routes `tools/nexigen-canrx-hw/main.cpp` there.
- [x] 3.2 Add `tools-hw` to the `_nexigen_coverage_scopes` list in `CMakeLists.txt` under the same `NEXIGEN_ENABLE_COM` guard as `tools`. Verify the COM coverage build configures and the module list matches the report buckets.
- [x] 3.3 Confirm the hardware set membership by reading each candidate tool's entry point and dependencies to decide whether `canvbus` and `canmon` belong in `tools-hw`. Verify each tool kept in `tools-hw` actually requires vendor hardware that CI lacks, and adjust the set before any ratchet row lands.

## 4. Extract recorder-namespaced logic (D3)

- [x] 4.1 Move `tools/nexigen-recd/{video_drain.hpp,video_drain_stats.hpp,video_subscription.hpp,event_gap_tracker.hpp,recorder_daemon_config.hpp}` into `include/nexigen/recorder/` (and any `.cpp` beside it into `src/recorder/`), updating the daemon's includes and any CMake source lists. Verify the full library and `nexigen-recd` build cleanly with `-j 64`.
- [x] 4.2 Add unit tests for the moved components (video frame drain parsing and `RecorderDaemonConfig` `from_json`/`to_string`), wired into `nexigen_recorder_tests`. Verify the new tests pass and the `recorder` module stays at or above its 95.1 % floor in the coverage report.

## 5. Re-measure and raise floors (D4)

- [x] 5.1 Re-run the COM coverage build after steps 2–4 and record the honest `tools` and `tools-hw` percentages. Verify the report prints both buckets with their percentages.
- [x] 5.2 Raise the `tools` floor in `quality/ratchet.tsv` to the measured value and add a `coverage.module tools-hw` row with the measured floor and a dated 88.0 % target. Verify the coverage target passes with the new rows in place.
- [x] 5.3 Write the ADR that names the `tools-hw` gate and records the measured baseline and dated target (mirroring ADR 0013 for `hw`). Verify the ratchet check accepts the below-88 `tools-hw` floor because the accepted ADR names it.

## 6. Integration checks

- [x] 6.1 Run `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage` on the final tree. Verify every static gate and the coverage gate pass.
- [x] 6.2 Confirm the local and CI coverage configurations read the same floors and reach the same verdict (parity check has no duplicated floor). Verify the `coverage` and `coverage-com` CI jobs configure with the shared ratchet and no workflow-hardcoded floor.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- (Deferred) Decide whether the live-daemon smoke tests can join the coverage run once CI wall time is measured.
- (Deferred) Decide whether `mcap_output` should graduate to a library module.
