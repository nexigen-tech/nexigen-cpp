# Tasks

Split the final nine budgeted C++ test sources along suite seams to ≤1 500
lines within existing executables/CTest names, preserve all assertions/tests/
`@scenario` bindings, and retire `cmake/test-size-budget.tsv` to `# ceiling 0`
with no rows. No production/public/header/`source_cpp`/CLI/module changes; no
threshold/coverage/floor relaxation; no test deleted/disabled/skipped. Heavy
builds/tests/coverage run sequentially with `-j 64`; this final wave alone runs
the canonical eight-cell matrix. Do not touch unrelated dirty files.

## 0. Baseline and capture

- [x] 0.1 Confirm clean baseline at `HEAD 03874edb`: 19 modules, 553 headers
  (500 public + 53 detail), 275 `source_cpp`, 23 CLI, 241 capabilities,
  1 896 requirements, 5 776 scenarios, 122 ADRs, 414 archived changes; scenario
  map 2 956/5 776=51.18 %; 14 platform contracts; 28 JSON schemas;
  test-size-budget 9 rows/`# ceiling 9`; matrix PASS (178/328); 8-cell
  wall/check counts; 198 `@scenario` annotations in the six annotated files.
  Confirm `expected-facts.tsv` `before` matches `check_architecture_docs`.
- [x] 0.2 Record per-file check/suite summaries and CMake wiring for the nine
  files (`sm_test.cpp` 2 172/27 annotations, `logview_model_test.cpp` 2 166/0,
  `com_failures_test.cpp` 2 122/6, `execution_manager_test.cpp` 2 039/52,
  `app_runtime_test.cpp` 1 942/34, `phm_test.cpp` 1 941/0,
  `telemetry_core_test.cpp` 1 805/58, `state_client_test.cpp` 1 798/21,
  `log_daemon_test.cpp` 1 638/0); save `ctest -N` names/commands/timeouts/labels
  and per-executable `TOTAL`/pass outputs for before/after comparison.

## 1. Split the nine test suites (verbatim test movement)

- [x] 1.1 `tests/sm/sm_test.cpp` → `sm_test_support.hpp`, `sm_test.cpp`,
  `sm_root_ucm_test.cpp`, `sm_lsm_test.cpp`, `sm_lsm_runtime_json_test.cpp`
  (per design D1 suite groups; preserve `run_suite` order, 27 `@scenario`
  annotations and totals; all files ≤1 500 lines); update
  `nexigen_sm_tests` source list.
- [x] 1.2 `tools/nexigen-logview/tests/logview_model_test.cpp` →
  `logview_model_test_support.hpp`, `logview_model_test.cpp`,
  `logview_model_basic_test.cpp`, `logview_model_model_test.cpp`,
  `logview_model_views_test.cpp`; preserve harness/CLI/pane-list test/check
  outputs; update `nexigen_logview_tests` source list (no new target/CTest).
- [x] 1.3 `tests/com/com_failures_test.cpp` → `com_failures_test.cpp`,
  `com_failures_wave1_test.cpp`, `com_failures_wave1_events_test.cpp` with
  shared helper/prototypes in `com_test_support.hpp`/support header; preserve
  `com_test_main.cpp` call order and 6 `@scenario` annotations; update
  `nexigen_com_tests` sources.
- [x] 1.4 `tests/exec/execution_manager_test.cpp` →
  `execution_manager_test_support.hpp`, `execution_manager_test.cpp`,
  `execution_manager_process_test.cpp`,
  `execution_manager_privilege_test.cpp`; preserve main suite order, fault
  hook/fd/memory helpers, 52 annotations; update `nexigen_exec_tests` sources.
- [x] 1.5 `tests/app/app_runtime_test.cpp` → `app_runtime_test_support.hpp`,
  `app_runtime_test.cpp`, `app_runtime_ports_test.cpp`,
  `app_runtime_supervision_test.cpp`; preserve `run_app_runtime_suites`/main,
  argv/env helpers, 34 annotations; update `nexigen_app_runtime_com_tests`
  sources.
- [x] 1.6 `tests/phm/phm_test.cpp` → `phm_test_support.hpp`, `phm_test.cpp`,
  `phm_manifest_watchdog_test.cpp`, `phm_identity_entity_test.cpp`; preserve
  main/run_suite order, fault hook/ready waits/helpers and TOTAL output; update
  `nexigen_phm_tests` sources.
- [x] 1.7 `tests/app/telemetry_core_test.cpp` →
  `telemetry_core_test_support.hpp`, `telemetry_core_test.cpp`,
  `telemetry_core_lifecycle_test.cpp`,
  `telemetry_core_contract_test.cpp`; preserve helper fixture state,
  `run_app_infrastructure_suites`/`suite_background_pool`, 58 annotations;
  update `nexigen_app_tests` sources.
- [x] 1.8 `tests/exec/state_client_test.cpp` →
  `state_client_test_support.hpp`, `state_client_test.cpp`,
  `state_client_rootfg_test.cpp`, `state_client_foundation_test.cpp`;
  preserve main order, final process-count check, 21 annotations; update
  `nexigen_state_client_tests` sources.
- [x] 1.9 `tests/logging/log_daemon_test.cpp` → `log_daemon_test_support.hpp`,
  `log_daemon_test.cpp`, `log_daemon_real_test.cpp`; preserve `main(argc,argv)`
  `g_daemon_bin` dispatch, all config/e2e/real-daemon suites, `nexigen-logd`
  argument command; update `nexigen_logging_com_daemon_tests` sources.

## 2. Harness/CMake correctness and behavior preservation

- [x] 2.1 Ensure shared harness state (`g_checks`, `g_failures`, check macros,
  `run_suite`, helper globals/functions, `g_daemon_bin`, fault hook) is
  defined once per executable via inline variables/functions or a single owner
  TU; compile each affected executable in COM-free/COM builds; no duplicate
  symbols/ODR/link errors; all new `.cpp`/`.hpp` files under tests/tool-tests
  ≤1 500 lines (support headers included).
- [x] 2.2 Verify CMake wiring: only existing executables' source lists changed;
  `add_test` names, commands (incl. daemon `$<TARGET_FILE:nexigen-logd>`),
  timeouts, labels, mutual-exclusion/resource locks and properties byte-identical;
  no new targets/CTest names; `ctest -N` matches baseline names.
- [x] 2.3 Verify test behavior/assertion preservation: move blocks verbatim
  with all `NX_CHECK`/assertions, check counts/TOTAL outputs, return codes,
  skip behavior, process cleanup, argv handling; no test disabled/skipped or
  assertion removed/relaxed; run every affected executable in Debug/Release/
  TSan/ASan configurations as covered by CI/matrix; compare summaries.
- [x] 2.4 Preserve scenario bindings/traceability: all 198 existing
  `@scenario` annotations resolve to same capability/scenario/test owner after
  move; regenerate `quality/scenario-map.tsv` with updated paths/lines; add
  `quality/test-suite-size-retirement` traceability/risk rows (tier `standard`,
  floor `100.0`, 20/20) and run `gen_scenario_map --update-floors` as needed;
  no existing bound scenario lost/duplicated/changed; `check_traceability`/
  `check_ratchet`/`gen_scenario_map --check` pass with floors raised (never
  lowered).

## 3. Retire test-size budget and add retirement scenario tests

- [x] 3.1 Rewrite `cmake/test-size-budget.tsv` to exact header + `# ceiling 0`
  with no data rows; run `python3 cmake/check_test_size.py --root . --report`
  expecting `test-size: ok (0 budget row(s))`; keep `cmake/check_test_size.py`
  and `tests/quality/test_size_gate_test.py` (6 scenarios) green unchanged.
- [x] 3.2 Add `tests/quality/test_suite_retirement_test.py` (<1 500 lines)
  with `@scenario quality/test-suite-size-retirement#...` covering all 20
  scenarios: all test sources ≤1 500, nine split inventories/file sizes,
  support headers, zero-row budget/gate output, CMake target/CTest/source
  preservation, scenario-map binding preservation, no production/public/
  source_cpp/CLI/module drift, behavior/assertion invariants, docs/ADR/facts,
  and fail-closed temp fixtures for >1 500 source, stale/grown/malformed
  budget row, missing shared include/duplicate harness and missing scenario
  binding. Register in `tests/CMakeLists.txt` in both Python branches with
  skip-return-77 like `public_surface_compression_test`; update
  `quality/traceability.tsv`/risk rows and scenario map counts.
- [x] 3.3 Update active docs/counts: `docs/agents/quality-gates.md` test-source
  section (wave 3, 9→0 rows, `# ceiling 0` with no rows, gate remains,
  ADR 0124, commands/current counts), `docs/agents/architecture-rules.md` rule
  7.7/history, AGENTS, CHANGELOG, GLOSSARY/GLOSSARY_RUS, architecture
  facts/project overview/brief/Russian `.md`/`.doc`, README; audit active
  mentions of `9 rows`/`ceiling 9`/nine file names so no stale current-state
  claims remain (historical ADRs/dated snapshots stay frozen); add ADR 0124
  (`docs/adr/0124-split-test-suites-wave3.md`) listing nine files/new files,
  assertions/CTest/scenario preservation, zero-row budget/gate retention,
  rejected alternatives, verification; add `docs/adr/README.md` row.
- [x] 3.4 Verify non-test drift absence: `check_architecture_docs --show-facts`
  shows modules 19, headers 553/500/53, source_cpp 275, CLI 23 unchanged and
  only capability/requirements/scenarios/ADRs/archived counts increment;
  `git diff --stat` shows no `include/`, `src/`, production CMake or contract/
  schema edits; public/build/layering/header/json/contract/config gates pass.

## 4. Closeout and final verification

- [x] 4.1 Validate specs: `openspec validate split-test-suites-wave3 --strict`,
  `openspec validate --specs --strict`, `openspec status --change ... --json`;
  MODIFIED `quality/code-structure` requirement matches main title/scenario
  counts (1 requirement/6 scenarios) and new capability has 5 requirements/
  20 scenarios; `check_architecture_docs --check-change-facts`.
- [x] 4.2 Quality gates and targeted/full tests: `check_test_size` (0 rows),
  test-size gate self-test, new retirement test (20 tests), affected nine
  executables in COM/COM-free, full CTest suites, quality gates, docs
  links/spec consistency/format; verify `ctest -N` CTest names unchanged and
  no test source >1 500 in both test scopes.
- [x] 4.3 Archive closeout: archive change, regenerate scenario map/floors
  (expected 5 796 scenarios, 70 gates, 242 capability floors; script-computed,
  never manual lowering), refresh facts with `check_architecture_docs --write`;
  verify modules 19, headers_total 553, headers_public 500, headers_detail 53,
  source_cpp 275, cli_tools 23, capabilities 242, requirements 1 901,
  scenarios 5 796, adrs 123, archived_changes 415; amend predecessors and
  verify archived facts/validation.
- [x] 4.4 Final sequential verification (only this wave runs full matrix):
  strict OpenSpec validations (active/specs/archived); `check_config_api
  --report`; JSON schema compatibility/generated/field-coverage/enforcement;
  contract/schema gates; targeted/full test suites; full quality gates;
  `scripts/validate.sh --tier ci --j 64`; both coverage tiers `-j 64` (floors
  preserved); canonical full eight-cell `scripts/run-test-matrix.sh -j 64`;
  temp-copy negative fixtures (1501-line test source no row, budget ceiling
  mismatch/stale row, removed/relaxed assertion or scenario binding, extra
  target/CTest name) fail closed; all cells/steps PASS with zero failures and
  only existing named skips; no generated logs committed; clean `git status`.


Archive fact corrections are recorded in `amendment.md`.
