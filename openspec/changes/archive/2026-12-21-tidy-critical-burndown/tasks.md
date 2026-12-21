# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Fixes/docs/baseline only: no public API or
documented behavior changes, no new headers/sources/modules/targets, no
`NOLINT`/suppressions, no pin/check/scope/threshold/exclusion/budget changes.
Keep test CCN ≤12 target (≤15 hard); no fixed sleeps, retries or quarantine.

## 0. Baseline and scope

- [x] 0.1 Confirm `scenario-traceability-wave3` is archived and the tree is
  clean with no active changes: 19 modules, 620 headers (567 public + 53
  detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525
  requirements, 4 351 scenarios, 68 ADRs, 351 archived changes;
  `quality/scenario-map.tsv` 771 data rows / 17.72 %, `quality/ratchet.tsv`
  63 gates. Stop if active changes or overlapping dirty files exist.
- [x] 0.2 Record `cmake/tidy-baseline.tsv`: **143 rows / 450 findings**,
  all deadline `2027-03-31`; selected slice **62 rows / 203 findings**
  (production optional 22/68, production widening 6/6, enum 24/66, leaks 5/45,
  stdc 5/18); unselected 81 rows / 247 findings. Verify pinned analyzer
  `clang-tidy==19.1.0.1` in `.venv-tidy`; never use system clang-tidy 21.1.8
  for write mode.

## 1. Production-critical bugprone fixes

- [x] 1.1 Fix all **22 rows / 68 findings** of production
  `bugprone-unchecked-optional-access` in `include/nexigen/**` and `src/**`
  (telemetry_core_impl, com e2e/event/pubsub, recorder video_drain, runtime
  worker_thread, sm recovery_handler, synchro sync_consumer_impl/
  sync_generator_impl; src app settings_bootstrap/telemetry_core, canopen
  decode/monitor, exec control_host_com/execution_time_monitor/
  recovery_handler/state_client, hw virtual_can_driver, sm
  update_coordinator). Check optional before access or use explicit fallback;
  preserve API, behavior, hot-path allocation/latency and existing tests.
- [x] 1.2 Fix all **6 rows / 6 findings** of production
  `bugprone-implicit-widening-of-multiplication-result` in `include/nexigen/
  {canopen/eds_limits,logging/iceoryx2_logger,metrics/metric_provider,
  recorder/wire_types,runtime/worker_thread,tracing/tracer_provider}.hpp`:
  explicit widening/cast before multiply; preserve intended arithmetic.
- [x] 1.3 If a selected finding is a confirmed false positive, keep its
  baseline row, record path/check/site and rationale in CHANGELOG/quality
  gates; never add `NOLINT` or grow the baseline.

## 2. Analyzer families in tests

- [x] 2.1 Fix all **24 rows / 66 findings** of
  `clang-analyzer-optin.core.EnumCastOutOfRange` in the 24 affected test files
  under `tests/{canopen,chrono,com,core,diagnostics,exec,hub,logging,metrics,
  phm,recorder,sm,synchro,tracing}`; avoid out-of-range enum formation while
  preserving negative-path assertions/test names.
- [x] 2.2 Fix all **5 rows / 45 findings** of
  `clang-analyzer-cplusplus.NewDeleteLeaks` in
  `tests/app/{command_line,self_metrics,telemetry_core,telemetry_layout,
  time_base_e2e}_test.cpp` using RAII/`unique_ptr`/stack ownership.
- [x] 2.3 Fix all **5 rows / 18 findings** of
  `clang-analyzer-unix.StdCLibraryFunctions` in
  `include/nexigen/core/sink_io.hpp`, `tests/app/app_runtime_test.cpp`,
  `tests/core/core_test.cpp`, `tests/hub/http_server_test.cpp`,
  `tests/logging/console_logger_test.cpp`: correct return-value/short-read
  handling with unchanged behavior.
- [x] 2.4 Keep test CCN ≤12 target (≤15 hard), preserve existing test
  names/order/assertions, and add no fixed sleeps/retries/quarantine.

## 3. Baseline and documentation

- [x] 3.1 Run the pinned analyzer on a fresh `build-tidy` with
  `python3 cmake/check_tidy.py --build-dir build-tidy --scope all
  --clang-tidy .venv-tidy/bin/clang-tidy --write-baseline`; verify check mode
  reports **81 rows / 247 findings** (or exact honest residual with documented
  false positives), zero new/stale/expired rows, unchanged pin/checks/scope,
  no `NOLINT`/suppression. Verify `check_tidy.py --self-test` and
  `tests/quality/tidy_gate_test.py`.
- [x] 3.2 Update `docs/agents/quality-gates.md` tidy section (143/450 →
  81/247; selected families and residual; deadline/ADR 0041 unchanged),
  `quality/traceability.tsv` `quality/tidy-baseline` note, active tidy counts
  in `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`),
  `docs/project-overview.md`/`docs/project-brief.md` where present, and
  `CHANGELOG.md`. No new ADR, no spec delta, no map/ratchet edits.

## 4. Verification and archive

- [x] 4.1 Run static gates sequentially: `openspec validate
  tidy-critical-burndown --strict`; `check_tidy.py --self-test`;
  `tests/quality/tidy_gate_test.py`; `gen_scenario_map.py --self-test` and
  `--root . --check`; `check_ratchet.py --root .`;
  `check_traceability.py --root .`; `check_architecture_docs.py --root .`;
  `check_docs_links.py --root .`; `check_vocabulary.py --root .`;
  `check_complexity.py --threshold 15`; `scripts/run-quality-gates.sh`;
  `report_test_cycle.py --self-test`.
- [x] 4.2 Run pinned tidy tier:
  `NEXIGEN_CLANG_TIDY=.venv-tidy/bin/clang-tidy scripts/validate.sh --tier
  tidy --j 64`; confirm 81 rows / 247 findings (or documented residual).
- [x] 4.3 Run affected suites in COM and COM-free builds (app, canopen,
  chrono, com, core, diagnostics, exec, hub, logging, metrics, phm, recorder,
  sm, synchro, tracing, tools smoke); confirm existing assertions/names
  unchanged and no production API/behavior regression.
- [x] 4.4 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required), then full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures, existing named
  skips only; no floor/exclusion changes. Run `report_test_cycle.py --root .`
  report-only; do not tighten/fail budgets. Do not commit generated logs.
- [x] 4.5 Inspect `git diff --name-status` for planned files only (60 source/
  test files, `cmake/tidy-baseline.tsv`, docs/changelog; no `cmake/check_tidy.py`,
  `tidy-toolchain.txt`, `.clang-tidy`, map/ratchet/coverage/compile/test-cycle
  budget changes, no new ADR/spec). Run `graphify update .`, archive, run
  `check_architecture_docs.py --root . --write` twice (second clean), verify
  facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI 20,
  capabilities 198, requirements 1 525, scenarios 4 351, ADRs 68 unchanged;
  archived changes 351 → 352. Run `--check-change-facts` on the archived change
  and on affected predecessor archives per quality-gates item 7 (append
  amendments for moved `archived_changes` after-values in the same commit).
  Confirm `openspec list` empty and `git status` clean after commit.

Archive evidence: archived as `2026-12-21-tidy-critical-burndown`; graph updated, architecture facts written twice (second clean, `archived_changes` 352), successor amendments appended to the five affected Dec-21 archives and all pass `--check-change-facts`; commit verified `openspec list` empty and `git status` clean.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
