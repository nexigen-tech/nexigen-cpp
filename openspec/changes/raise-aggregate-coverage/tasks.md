# Tasks

## 1. Baseline

- [x] 1.1 Re-run the COM coverage target and record the fresh aggregate and per-module table (the `app` fix shifted numbers slightly). Verify the report prints `TOTAL` and every module row.

## 2. tools → 88 % (biggest lever, ~2 190 lines)

- [x] 2.1 Add tests for `nexigen-recd` daemon logic: `video_drain` frame parsing, `RecorderDaemonConfig` load paths, and the session wiring behind `main.cpp`. Verify `tools` coverage rises and the new tests pass.
- [x] 2.2 Add tests for `nexigen-export` MCAP edge paths (`mcap_output` error returns, schema/channel defaults) beyond the existing CLI test. Verify the uncovered `export` branches are exercised.
- [x] 2.3 Add subprocess/unit tests for the remaining daemon `main.cpp` orchestration paths in `sm`, `exec`, `logd`, `phmd`, `hub`, `chronod`, `metricsd` (startup, config-error, shutdown, exit codes). Verify their `main.cpp` branches are exercised.
- [x] 2.4 Re-run coverage and confirm the `tools` module is at or above 88 %. Verify the report shows `tools` ≥ 88 %.

## 3. exec → 95 % (~660 lines)

- [x] 3.1 Add tests for the uncovered `exec` paths: admission control (`cpu_budgets_fit`), suite supervisor, and state transitions. Verify `exec` coverage rises.
- [x] 3.2 Re-run coverage and confirm `exec` is at or above 95 %. Verify the report shows `exec` ≥ 95 %.

## 4. canopen, sm, com, app → 95 % (~870 lines)

- [x] 4.1 Add tests for the uncovered `canopen` paths (EDS parser, PDO config, monitor) and confirm `canopen` ≥ 88 %. Verify the report.
- [x] 4.2 Add tests for the uncovered `sm` paths (state machine, manifest, recovery) and confirm `sm` ≥ 88 %. Verify the report.
- [x] 4.3 Add tests for the uncovered `com` and `app` paths (publish/subscribe edges, app settings/supervision) and confirm both ≥ 93 %. Verify the report.

## 5. Tail modules → 96–98 % (~990 lines)

- [x] 5.1 Add tests for the last uncovered branches in `metrics`, `recorder`, `chrono`, `tracing`, `phm`, `logging`, and `hub`. Verify each module rises to its target (96–98 %).

- [ ] 5.2 Add tests for the remaining `tools`, `app`, `com` and `sm` paths: raise `tools` to ≥ 94 % and `app`/`com`/`sm` to ≥ 97 %, then re-run coverage and confirm the aggregate reaches 95 % with the tail modules already above 96 %.

## 6. Verify aggregate and raise the floor

- [ ] 6.1 Re-run the COM coverage target and confirm the aggregate `TOTAL` is at or above 95 % with the hardware tail inside the 5 % budget. Verify the report.
- [ ] 6.2 Raise the `coverage.total` floors from 82.0/79.7 to 95.0 in `quality/ratchet.tsv` and confirm `cmake/check_ratchet.py` accepts the rise. Verify the coverage gate passes.

## 7. Close out quality-9-5

- [ ] 7.1 Mark `quality-9-5` task 5.2 complete. Verify `openspec list` shows `quality-9-5` at 67/67.
