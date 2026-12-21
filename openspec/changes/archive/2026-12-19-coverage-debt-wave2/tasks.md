# Tasks

Build and run heavy targets sequentially with `-j 64`; never run two coverage,
matrix, or build-heavy jobs concurrently (AGENTS.md). Do not lower floors/targets,
exclude coverable logic, weaken assertions, or add fixed sleeps. Tests belong in
existing suites unless a deterministic test seam is proven necessary.

## 0. Baseline and decision record

- [x] 0.1 Confirm the tree is clean at `ea36ff4` with no active changes and record
  the baseline in `docs/adr/0058-coverage-debt-wave2.md`: facts 19 modules, 620
  headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
  capabilities, 1 522 requirements, 4 339 scenarios, 56 ADRs, 335 archived
  changes; build budget `public_headers` 567, `header_ratio` 1.421/1.422,
  `json_reach_share` 7.9 % (45/567), `json_direct_carriers` 16,
  `header_closure_over_50` 3.
  - [x] 0.2 Re-measure both canonical coverage trees sequentially with `-j 64`
    (`scripts/validate.sh --tier coverage --j 64` and
    `scripts/validate.sh --tier coverage-com --j 64`, setting
    `NEXIGEN_ICEORYX2_SOURCE_DIR` for COM as in the repository workflow) and
    record the fresh per-module table: non-COM `hw` 152/189 (branch 111/162);
    COM `com` 2 586/2 726 (branch 1 011/1 245), `hw` 611/724 (branch 331/461),
    `tools-hw` 39/101 (branch 23/74), `canview` 5 986/6 665, `logview`
    4 747/5 092, `videoview` 2 274/2 401, `com-viewers` total
    53 481/56 466 (branch 27 145/33 703). If a number has drifted since the
    committed logs, use the fresh measured value as the baseline and record it.

## 1. `tools-hw` → ≥ 88.0 % (COM; +50 lines from 39/101)

- [x] 1.1 Include the deterministic `nexigen_canrx_hw_help` and
  `nexigen_cantx_hw_help` tests in the coverage run: adjust the coverage CTest
  filter in `cmake/Coverage.cmake` (remove only the blanket `_hw_help`
  exclusion; do not alter the general filter). Verify both help tests still
  pass under an ordinary COM build and are fast.
- [x] 1.2 Extend `tests/tools/can_tool_cli_test.sh` and its registration in
  `tests/CMakeLists.txt` (`nexigen_can_tool_cli`) to accept and exercise the two
  hardware binaries when present: `--help`, invalid/missing option values,
  unknown options, valid options/channel set that reaches `Start()` and fails
  fast on `VendorCanDriver::open_channel` returning `NotInitialized`, and the
  transmitter's failed start/subscribe branches. Assert expected exit codes and
  diagnostic prefixes; no daemon run and no sleeps. Run the test binary script
  in a COM build and record `tools-hw` line/branch coverage.
- [x] 1.3 If `tools-hw` is below 88.0 % after task 1.2, extract the shared
  rx/tx orchestration from `tools/nexigen-canrx-hw/main.cpp` and
  `tools/nexigen-cantx-hw/main.cpp` into an internal
  `tools/detail/can_hw_tool.hpp` templated on the driver/runtime factory; keep
  each `main.cpp` a thin wrapper passing `VendorCanDriver` and preserve every
  message, exit code, rollback and shutdown order. Add tests using
  `tests/hw/can/fake_can_driver.hpp` for open failure, producer failure, run
  reason, stop/shutdown and exit-code branches. Add the helper path to
  `HARDWARE_TOOL_FILES` in `cmake/coverage_report.py` so it stays in
  `tools-hw` (not `tools`). Record the measured `tools-hw` result; it must reach
  ≥ 88.0 % without hardware.

## 2. `hw` → ≥ 88.0 % (non-COM and COM)

- [x] 2.1 Extend `tests/hw/can/can_vocabulary_test.cpp` and
  `tests/hw/can/can_transport_test.cpp` with branch-complete cases for
  `src/hw/can/can_channel_config.cpp`, `src/hw/can/can_service_names.cpp`
  (including invalid channel names in non-COM), `src/hw/can/can_driver_capabilities.cpp`,
  `include/nexigen/hw/can/can_driver.hpp` and `can_monitor_filter.hpp`. Cover
  default/validation/JSON/serialization/round-trip, bounds and error returns;
  do not change production code.
- [x] 2.2 In COM tests extend `tests/hw/can/can_bridge_test.cpp`,
  `can_transport_test.cpp` and/or `tests/hw/can/fake_can_driver.hpp`-based
  suites to cover: `VendorCanDriver::capabilities`/`open_channel`/`submit`/
  `close_channel` returns; `VirtualCanDriver` unusable/invalid config/duplicate
  open/attach failure/submit batch validation/publish failure/close missing
  channel; `CanReceiver`/`CanTransmitter` start rollback, stop ordering,
  status interval/state-change paths, full-ring drop/reject/retry/backpressure,
  `can_publisher.hpp` and `can_transport.hpp` helpers. Keep controls
  deterministic and tests under existing serialized `RESOURCE_LOCK` where
  needed.
- [x] 2.3 Measure `hw` in both canonical coverage trees; both must show
  ≥ 88.0 % (record exact covered/total and branch values). If short, add focused
  tests for the remaining uncovered files; never add an exclusion for coverable
  logic.

## 3. `com` line ≥ 97.0 % and branch ≥ 85.0 %

- [x] 3.1 Extend `tests/com/event_system_test.cpp` and `tests/com/com_test.cpp`
  for `event_consumer_set.hpp` (full/duplicate/detach/extract/capacity),
  `event_producer.hpp`, `event_consumer.hpp`, `event.hpp`,
  `src/com/event_system.cpp`, event sequence tracker and time source branches.
  Preserve existing test names and assertions (coverage achieved without
  modifying `branch_depth_test.cpp`).
- [x] 3.2 Extend `tests/com/com_test.cpp` and other existing COM tests as
  needed (existing `error_mapping_test.cpp` already covered its mapping table)
  for `publisher.hpp`, `variable_publisher.hpp`,
  `variable_subscriber.hpp`, `subscriber.hpp`, `client.hpp`, `server.hpp`,
  `waitset.hpp`, `raw_subscriber.cpp`, `field.hpp`, `schema_announcer.hpp`,
  `transport_header.hpp`, e2e types, wait/publish/callback outcomes and small
  enum/serializer helpers. Cover both success and error/partial-disconnect/
  malformed-input/backpressure branches; no fixed sleeps or flaky service races.
- [x] 3.3 Run the COM coverage tier and verify `com` reaches ≥ 97.0 % lines and
  `coverage.branch com` reaches ≥ 85.0 % (record exact covered/total and
  branch). If short, target the remaining highest-miss files in `proposal.md`;
  do not adjust thresholds or exclusions. Check every new test function stays
  within CCN ≤ 12 (hard ≤ 15).

## 4. `com-viewers` aggregate → ≥ 95.0 %

- [x] 4.1 After tasks 1–3, run the canonical viewer-enabled COM coverage tier
  (`scripts/validate.sh --tier coverage-com --j 64`) sequentially and record the
  total. If `coverage.total com-viewers` is below 95.0 %, extend existing viewer
  or tool tests for the highest-uncovered production files listed in
  `proposal.md` (start with `canview/model/session_export.cpp`,
  `canview/model/can_view.cpp`, `canview/backend/capture_thread.cpp`,
  `canview/model/canview_config.cpp`, `logview/model/importer.cpp`,
  `logview/model/export_writer.cpp`, `logview/model/record_ring.cpp`,
  `videoview/backend/viewer_controller.cpp`, or existing export/daemon CLI
  tests) until the measured aggregate is ≥ 95.0 %. Keep `canview`/`logview`/
  `videoview` module floors green; no new targets or exclusions.
- [x] 4.2 Re-run `scripts/validate.sh --tier coverage --j 64` to confirm the
  non-COM `hw` floor and all other floors remain green after the added tests.
  Record both coverage tables and wall/test counts in ADR 0058.

## 5. Ratchet, ADR, docs and evidence

- [x] 5.1 Update `quality/ratchet.tsv` only after the measurements meet target:
  - `coverage.module tools-hw`: floor measured ≥ 88.0, target = floor, date `-`,
    adr `0058-coverage-debt-wave2.md`.
  - `coverage.module hw`: floor = minimum measured non-COM ≥ 88.0, target =
    floor, date `-`, adr `0058-coverage-debt-wave2.md`.
  - `coverage.module.com hw`: floor = measured COM ≥ 88.0, target = floor,
    date `-`, adr `0058-coverage-debt-wave2.md`.
  - `coverage.module com`: floor = measured COM ≥ 97.0, target = floor, date `-`,
    adr `0058-coverage-debt-wave2.md`.
  - `coverage.branch com`: floor = measured COM ≥ 85.0, target = floor, date `-`,
    adr `0058-coverage-debt-wave2.md`.
  - `coverage.total com-viewers`: floor = measured COM+viewers ≥ 95.0, target =
    floor, date `-`, adr `0058-coverage-debt-wave2.md`.
  Keep every other row unchanged (never lower any floor/target), verify
  `target >= floor` and six columns on every row, and run
  `python3 cmake/check_ratchet.py --root .`.
- [x] 5.2 Finalize `docs/adr/0058-coverage-debt-wave2.md` with baseline and
  before/after line/branch tables per bucket, the tests/files map, exact
  commands/evidence, ratchet outcomes, target-date removals sanctioned by the
  ADR, residual debt and rejected alternatives (e.g. excluding hardware help or
  lowering floors). No spec delta: keep `.openspec.yaml` with
  `skip_specs: true`.
- [x] 5.3 Update documentation and traceability: `docs/agents/quality-gates.md`
  (coverage tables, target closure and `tools-hw`/`hw`/`com`/`com-viewers`
  status), `docs/architecture.md` quality-gates summary, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (remove or mark
  the closed "Coverage wave 2" goal), `CHANGELOG.md`, and the
  `quality/coverage` row/note in `quality/traceability.tsv`. Regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`
  if the Russian article changed, and run `check_docs_links.py`,
  `check_architecture_docs.py --root .`, and `check_traceability.py`.
- [x] 5.4 Run final verification sequentially: targeted suites, full
  `scripts/run-quality-gates.sh`, `nexigen_validate_script_test`,
  `cmake/check_ratchet.py --root .`, `check_build_budget.py --root .`,
  `check_complexity.py --threshold 15`, canonical `--tier coverage` and
  `--tier coverage-com` (`-j 64`), `--tier viewers`, then full
  `scripts/run-test-matrix.sh -j 64`. Record any test-count/wall changes in
  ADR 0058 and `design.md`; all eight matrix cells must pass with zero
  failures and named skips only. Do not commit generated logs.
- [x] 5.5 Inspect `git diff --name-status` for planned files only; run
  `openspec validate coverage-debt-wave2 --strict`, `graphify update .`,
  archive the change, refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` and verify a
  second `--write` is clean. Confirm expected facts after archive: ADRs
  56 → 57, archived changes 335 → 336; capabilities 198, requirements 1 522,
  scenarios 4 339, headers 620 (567 public + 53 detail), `source_cpp` 249,
  modules 19 and CLI tools 20 unchanged. Run `--check-change-facts` on the
  archived change.

## Workflow follow-up

- Remaining quality debt after this change: compile-surface wave 3 (separate
  change), scenario-level traceability, strict OpenSpec long requirements and
  product backlogs. Do not fold those into this coverage change.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
