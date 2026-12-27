# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 03874edb`:

- 19 modules, 553 headers (500 public + 53 `detail/`), 275 `source_cpp`,
  23 CLI tools, 241 capabilities, 1 896 requirements, 5 776 scenarios,
  122 ADRs, 414 archived changes; 14 platform contracts; 28 JSON schemas;
  8-cell matrix PASS (178/328 tests); `cmake/test-size-budget.tsv` has
  **9 rows / `# ceiling 9`** with deadline `2027-03-31` and target
  `# ceiling 0` (ADR 0095/0096 history);
- the nine budgeted files and current counts:
  `tests/sm/sm_test.cpp` 2 172 (27 `@scenario`, 2 166 logview has 0),
  `tools/nexigen-logview/tests/logview_model_test.cpp` 2 166 (0),
  `tests/com/com_failures_test.cpp` 2 122 (6),
  `tests/exec/execution_manager_test.cpp` 2 039 (52),
  `tests/app/app_runtime_test.cpp` 1 942 (34),
  `tests/phm/phm_test.cpp` 1 941 (0),
  `tests/app/telemetry_core_test.cpp` 1 805 (58),
  `tests/exec/state_client_test.cpp` 1 798 (21),
  `tests/logging/log_daemon_test.cpp` 1 638 (0);
- each file is already structured as named `test_*`/`suite_*` functions plus
  a `main` (or, for COM, functions called from `com_test_main.cpp`; for app
  telemetry, `run_app_infrastructure_suites`/`suite_background_pool` called
  from `tests/app/main.cpp`); CMake wire-ups are one source list per existing
  executable/CTest name; `cmake/check_test_size.py` scans `tests/**/*.cpp|hpp`
  and `tools/*/tests/**/*.cpp|hpp`, accepts `# ceiling 0` with no rows and
  fails missing/stale/expired/grown/over-ceiling rows; `tests/quality/
  test_size_gate_test.py` covers all six `quality/code-structure` scenarios;
- `quality/scenario-map.tsv` maps 2 956 bound scenarios to test target/source
  path/line; 94 annotations live in the nine files (27 + 6 + 52 + 34 + 58 +
  21 = 198? counted annotations are 27+6+52+34+58+21 = 198; logview/phm/
  log_daemon have none) and must remain valid after moving.

## Goals / Non-Goals

**Goals:**

- Split all nine budgeted test sources into multiple files each ≤ 1 500 lines
  and shared test-support headers ≤ 1 500 lines under the same directories,
  preserving every test/assertion/CTest name/command/timeout/label/resource
  lock/`@scenario` binding and test order.
- Retire `cmake/test-size-budget.tsv` to header + `# ceiling 0` (0 rows) while
  keeping `cmake/check_test_size.py` and its six-scenario self-test unchanged
  and fail-closed for future over-threshold tests.
- Add no production/public/header/source_cpp/CLI/module/target/CTest changes
  (except new compiler-free Python scenario test for this change); update
  traceability/risk/scenario map/floors, ADR 0124, docs/facts and final
  sequential full matrix.

**Non-Goals:**

- No change to production code, tests' assertions/checks, behavior, test
  coverage targets, sanitizer flags, CMake target dependencies or test
  timeouts; no new test executable for moved suites; no test deleted/skipped.
- No threshold relaxation (1 500-line limit stays), no lowering of coverage or
  traceability floors, no production header/source/contract/schema changes.
- No split of files that are already ≤1 500 lines or unrelated to the nine
  budget rows.

## Decisions

### D1. Exact split inventory (suite seams, targets ≤1 500 lines)

Each split creates new source files in the original directory and keeps the
existing executable target/CTest name; shared harness/helpers go into a
per-directory support header (inline variables/functions to avoid duplicate
symbols/ODR problems). Expected file/suite layout:

| Original (lines) | New source/support files and seam contents |
|---|---|
| `tests/sm/sm_test.cpp` (2 172, 27 scenarios) → `nexigen_sm_tests` | `sm_test_support.hpp` (harness `g_checks`/`g_failures`/`run_suite`/checks, shared helpers); `sm_test.cpp` (main + vocabulary/state_machine/startup_gates/ipc/recovery_handler/telemetry/manifest/thread_spec; ≤900); `sm_root_ucm_test.cpp` (root_lifecycle_client/timeouts, ucm_vocabulary, ucm_coordination; ≤550); `sm_lsm_test.cpp` (lightweight_state_machine, lsm_sink_failures, lsm_multi_binding, lsm_runtime_start_guard, start_requires_and_on_state, confirmation helpers/ordering; ≤1 100); `sm_lsm_runtime_json_test.cpp` (lsm_runtime, json_validation_wave4; ≤350) |
| `tools/nexigen-logview/tests/logview_model_test.cpp` (2 166) → `nexigen_logview_tests` | `logview_model_test_support.hpp` (harness `check`, `temp_path`, `g_checks`/`g_failures`, shared model helpers); `logview_model_test.cpp` (main + shared helpers; ≤300); `logview_model_basic_test.cpp` (cli_options/vocabulary/app_registry/record_ring/filter/find/time/time_base/colors/minimap; ≤600); `logview_model_model_test.cpp` (export_import/config/resource_guard/model/scale/allocation/memory_budget/import_session/thread_spec; ≤700); `logview_model_views_test.cpp` (all views/paused/views-config/snapshot-budget/all-reopen/clone-options/navigation/cli-parser/creation/no-focus/tick/filter-find-export-gaps + pane-list call stays in main; ≤800) |
| `tests/com/com_failures_test.cpp` (2 122, 6 scenarios) → `nexigen_com_tests` | `com_failures_test_support.hpp` or declarations added to existing `com_test_support.hpp` (shared helper `receive_pod_with_retry` and test function prototypes; no duplicate globals; `com_test_main.cpp` call order unchanged); `com_failures_test.cpp` (meter bindings, pubsub/client/variable failures, mutation boundaries/manifest/arithmetic/telemetry/limits, producer loss, endpoint/sequence counters; ≤1 000); `com_failures_wave1_test.cpp` (wave1_receive_loss through wave1_method_and_server_edges; ≤650); `com_failures_wave1_events_test.cpp` (wave1_event_header_and_values through wave1_variable_options_and_equal_delivery; ≤650) |
| `tests/exec/execution_manager_test.cpp` (2 039, 52 scenarios) → `nexigen_exec_tests` | `execution_manager_test_support.hpp` (harness, `g_fault_hook`, unique_dir/remove_tree/read_text/contains/fd helpers, wait_until); `execution_manager_test.cpp` (main + terminated_by/resource_metadata/exit_metadata/instance_dir/generate_settings/json_file_io/start_status_stop/failed_exec_visible/recycled_pid/self_exit/normal_exit/env_identity/log_truncation/graceful_sigterm; ≤1 100); `execution_manager_process_test.cpp` (session_isolation/idle_timeout/sigkill/start_options/start_argv/platform_controls/lifecycle_edges/fault_injection/error_paths; ≤750); `execution_manager_privilege_test.cpp` (legacy_resource_anchor/echild/memory_limit/non_root/child_credentials/cgroup_join/rt_capability; ≤450) |
| `tests/app/app_runtime_test.cpp` (1 942, 34 scenarios) → `nexigen_app_runtime_com_tests` | `app_runtime_test_support.hpp` (harness/helpers/run_suite declarations; reuse `app_test_support.hpp` where shared); `app_runtime_test.cpp` (main + time_base/identity/identity_forms/create_error/parse_error/lifecycle/help/sighup/files/no_settings/bad_settings; ≤900); `app_runtime_ports_test.cpp` (counter/gauge/invalid/meter/external/second/outcfg/cfgsub/loss/loss_default/consumer_fail/done/ports/multiple_subscriptions/limits/diagnostics/cyclic/cyclic_subscriptions/cyclic_lost/multi_dispatch; ≤800); `app_runtime_supervision_test.cpp` (supervision gate/snapshot/failures/setup/claim/rollback/trigger/tick; ≤500) |
| `tests/phm/phm_test.cpp` (1 941) → `nexigen_phm_tests` | `phm_test_support.hpp` (harness/run_suite/fault hook/read/write/wait helpers); `phm_test.cpp` (main + vocabulary/health_channel/supervision/recovery_restart/watchdog/rejected/timeout/json_guards/ack_budget/storage/recovery/supervision_exhaustion; ≤1 050); `phm_manifest_watchdog_test.cpp` (manifest/watchdog/read-write helpers; ≤500); `phm_identity_entity_test.cpp` (fault_log/logical_fork_serialization/identity/supervised_entity/thread_spec/recovery_payloads; ≤650) |
| `tests/app/telemetry_core_test.cpp` (1 805, 58 scenarios) → `nexigen_app_tests` | `telemetry_core_test_support.hpp` (harness/fixture helpers); `telemetry_core_test.cpp` (helpers + `run_app_infrastructure_suites`/`suite_background_pool` + lifecycle/failures/required_rollback/signals/tick/watcher/time_base/conflict; ≤1 100); `telemetry_core_lifecycle_test.cpp` (handles_survive/emplace_domain/tracing_quiesce/watcher_default/bootstrap_write/logs_quiesce/logger_quiesced/bootstrap_diagnostics/logs_startup; ≤450); `telemetry_core_contract_test.cpp` (background_pool/init_order/diagnostics_binding/trace_rollback/signal_mask/chrono_lifetime/factory/allocation/component/policy/metric/lifetime_doc/application_lifecycle_example/cli_settings_example; ≤500) |
| `tests/exec/state_client_test.cpp` (1 798, 21 scenarios) → `nexigen_state_client_tests` | `state_client_test_support.hpp` (harness/remove_test_dir/app_running/publish_ready_time_base helpers); `state_client_test.cpp` (main + state_client/run_confirmation/state_transitions/undefined/dependency/readiness/daemon_exit/termination_timeout/transition_timeout/reverse_termination/cancellation/process_handlers/instance_directory; ≤1 200); `state_client_rootfg_test.cpp` (root_function_group/access_control/request_ids/update_state/group_switch; ≤350); `state_client_foundation_test.cpp` (publish_ready_time_base/time_base_and_rootfg_gates/rootfg_foundation_launch_and_lifetime; ≤350; final process-count check stays in main) |
| `tests/logging/log_daemon_test.cpp` (1 638) → `nexigen_logging_com_daemon_tests` | `log_daemon_test_support.hpp` (harness/globals `g_daemon_bin`, service/root/read/wait helpers); `log_daemon_test.cpp` (main(argv) + config_compat/config/config_strict/e2e; ≤700); `log_daemon_real_test.cpp` (all real_daemon_* suites; ≤950) |

All split/source/support files SHALL be measured ≤1 500 lines (target ≤1 300 to
leave headroom); exact seam lines are chosen at function boundaries, not
mid-body. Shared helpers currently in anonymous namespaces move to inline
definitions/inline variables or a single support TU; no external linkage/ODR
duplicate or missing symbol; file-level static globals become shared inline
variables or function-local statics where their semantics allow (e.g.
`g_checks`/`g_failures`, `g_fault_hook`, `g_daemon_bin` assigned once in main
and read by suite files via accessor/support global). `sm_test.cpp`,
`app_runtime_test.cpp`, `phm_test.cpp`, `execution_manager_test.cpp`,
`state_client_test.cpp`, `log_daemon_test.cpp` retain their `main`; suites
defined in other TUs are declared in the support header; call order and
argument handling preserved. `com_failures_test.cpp` functions stay externally
called by `com_test_main.cpp` in the same order. `telemetry_core_test.cpp`
keeps `run_app_infrastructure_suites()`/`suite_background_pool()` entry points
and behavior for `tests/app/main.cpp`. `logview_model_test.cpp` keeps `main`,
`check`/`temp_path` and pane-list invocation; no new CTest entry/target.

### D2. CMake wiring and test-size registry retirement

- Update only existing source lists:
  `tests/CMakeLists.txt` for `nexigen_sm_tests`, `nexigen_com_tests`,
  `nexigen_exec_tests`, `nexigen_app_runtime_com_tests`,
  `nexigen_app_tests` (telemetry_core split), `nexigen_phm_tests`,
  `nexigen_state_client_tests`, `nexigen_logging_com_daemon_tests`;
  `tools/nexigen-logview/CMakeLists.txt` for `nexigen_logview_tests`.
  Keep `add_test` names, commands (incl. `$<TARGET_FILE:nexigen-logd>`),
  timeouts, labels, resource locks and `nexigen_test_*` properties exactly;
  no new targets/CTest names for moved suites.
- `cmake/test-size-budget.tsv` becomes:
  ```
  # file	budget	deadline	reason
  # ceiling	0
  ```
  No data rows. `cmake/check_test_size.py` stays unchanged; `--report` prints
  `test-size: ok (0 budget row(s))`. Existing `tests/quality/
  test_size_gate_test.py` six-scenario fixture suite stays green unchanged
  (proves gate still fails closed for new >1500 files and budget-row drift).
- Add compiler-free `tests/quality/test_suite_retirement_test.py` (new CTest
  e.g. `nexigen_test_suite_retirement_test`, registered like
  `public_surface_compression_test` in both Python branches with
  skip-return-77) with `@scenario quality/test-suite-size-retirement#...` for
  all 20 scenarios: checks repository max test-source line count ≤1500, nine
  split inventories/sizes, support headers, zero-row budget + gate output,
  CTest/CMake names/timeouts/source wiring, scenario-map binding preservation,
  no production/source_cpp/header changes, ADR/docs/facts freshness and
  fail-closed negative fixtures (fixture >1500 file, stale budget row,
  weakened assertion/skip, missing scenario binding). Keep this test file
  itself <1500 lines (target ~500–700).

### D3. Scenario map, traceability and floors

- Every `@scenario` annotation moves verbatim with its suite function/file:
  198 annotations in the six annotated files (27 sm, 6 com, 52 exec, 34 app
  runtime, 58 telemetry, 21 state client); `quality/scenario-map.tsv`
  regenerates with updated source paths/line numbers but unchanged
  `(capability, scenario, test)` triples for existing bindings. Verify count
  of existing bound scenarios (2 956) minus/plus new 20 = 2 976 bound /
  5 796 total; no lost/duplicate/ambiguous annotation.
- Add `quality/traceability.tsv` row `quality/test-suite-size-retirement` →
  `nexigen_test_suite_retirement_test,nexigen_test_size_gate,
  nexigen_test_size_gate_selftest,nexigen_contracts_tests?` (actual split
  executables' CTests: `nexigen_sm_tests`, `nexigen_logview_tests`,
  `nexigen_com_tests`, `nexigen_exec_tests`, `nexigen_app_runtime_com_tests`,
  `nexigen_app_tests`, `nexigen_phm_tests`, `nexigen_state_client_tests`,
  `nexigen_logging_com_daemon_tests`), and `quality/traceability-risk.tsv` row
  `standard`, floor `100.0`, measured `20/20`.
- Run `gen_scenario_map.py --update-floors`/`--check` after archive as
  prescribed; raise affected ratchet/risk floors (never lower), regenerate
  scenario-map; preserve traceability floor ratchet tests.

### D4. Behavior/coverage/quality preservation

- Move code verbatim per suite function; only extraction of shared harness
  declarations/definitions and includes changes. Verify `git diff -M` shows
  no lost assertions/checks; compare per-suite check counts/`TOTAL` output
  before vs after for each executable; no test disabled/skipped/removed; no
  `GTEST_SKIP`/early return added; all `NX_CHECK` macro naming/spacing kept.
- Preserve main return codes and output prefixes (`TOTAL %d checks`, etc.),
  `argv[1]` daemon binary handling, signal/process cleanup and fault hooks.
- Coverage floors in `quality/ratchet.tsv` (total/modules/branches/files) stay
  unchanged; run both coverage tiers; coverage should be identical because
  every assertion/translation unit is preserved (only file layout changes).
  Config/sanitizer matrix lines unchanged; test size gate reports 0 rows.
- No production/library/CMake target/link changes; `check_architecture_docs
  --show-facts` unchanged except capabilities/requirements/scenarios/ADRs/
  archived count after this change; headers/source_cpp/CLI/modules unchanged.

### D5. Capability, ADR 0124, docs and final verification

- New capability `quality/test-suite-size-retirement` (5 requirements/20
  scenarios); MODIFIED delta for `quality/code-structure` requirement "Test
  source size is budgeted and shrink-only" (same 6 scenario titles, now
  states `# ceiling 0` with no rows while keeping future gate mechanics).
- ADR 0124 (`docs/adr/0124-split-test-suites-wave3.md`, Accepted, 2026-12-27)
  records the nine-file baseline, split inventory/new files, CTest/scenario/
  assertion preservation evidence, zero-row budget and gate retention,
  rejected alternatives (raise threshold, leave 9 rows with renewed deadline,
  merge tests/delete assertions, new test executables/CTest names, change
  coverage floors), verification including canonical full matrix. Add to
  `docs/adr/README.md`.
- Update `docs/agents/quality-gates.md` test-source section (wave3, 9→0 rows,
  `# ceiling 0`, ADR 0124, current test count/commands), `docs/agents/
  architecture-rules.md` rule 7.7/amendment history, AGENTS, CHANGELOG,
  GLOSSARY/GLOSSARY_RUS, architecture facts/project overview/brief/Russian
  doc/README facts, and archived amendments.
- Expected facts after archive: modules 19, headers_total 553 (500 public + 53
  detail), source_cpp 275, cli_tools 23, capabilities 242, requirements
  1 901, scenarios 5 796, ADRs 123, archived_changes 415.

## Risks / Trade-offs

- **Harness/global split ODR or linkage mistakes:** keep shared harness in
  support headers with inline variables/inline functions or a single owner
  TU; avoid anonymous-namespace duplicate definitions across TUs; compile and
  run each affected executable early; run full targeted tests before matrix.
- **Lost or broken `@scenario` bindings:** move annotation comments verbatim
  with their check blocks; regenerate scenario map and assert all 198 existing
  annotations remain valid with same capability/scenario/test triple; new
  capability 20/20 bound.
- **Silent assertion changes:** split-only tasks move blocks verbatim; review
  per-file diff and check-summary output (`TOTAL checks`) before/after; new
  retirement test diffs baseline? use explicit invariant script/grep for
  removed NX_CHECK/return lines; never rewrite test logic during move.
- **CMake target/CTest drift:** edit only `add_executable` source lists for the
  nine targets; don't touch `add_test`, timeouts, labels, dependencies,
  options; compare `ctest -N` before/after; keep `nexigen_test_*` properties.
- **Test-size gate scanning new support headers:** support `.hpp` files under
  `tests/` are also in scope; keep every new file ≤1500; if support grows,
  split support or keep harness minimal; `# ceiling 0` means any overage
  fails immediately.
- **Coverage/traceability floor churn:** scenario addition raises shares;
  floors updated by script only (never manual lowering); coverage preserved
  by identical code; if any branch mapping changes due to file moves, verify
  coverage report still meets floors without adjusting thresholds.

## Verification

- `openspec validate split-test-suites-wave3 --strict`,
  `openspec validate --specs --strict`, archive/facts/amendment checks.
- `python3 cmake/check_test_size.py --root . --report` (`ok (0 budget row(s))`)
  and `python3 tests/quality/test_size_gate_test.py`; new
  `tests/quality/test_suite_retirement_test.py` (20 tests) in CTest.
- `gen_scenario_map.py --check`, `check_traceability.py`,
  `check_ratchet.py`, `check_architecture_docs.py`, `check_public_surface`,
  `check_json_free`, `check_header_closure`, `check_header_size`,
  `check_build_budget`, `check_layering`, `check_detail_privacy`,
  `check_configure_baseline`, schema/config/contract gates, docs links and
  spec consistency.
- Build/run every affected executable in COM-free and COM modes plus full test
  suites; target/CTest names unchanged; check summary counts match baseline;
  target/full test cycle; `scripts/validate.sh --tier ci --j 64`; both
  coverage tiers `-j 64`; canonical eight-cell sequential
  `scripts/run-test-matrix.sh -j 64`; temp-copy negative fixtures for an
  over-threshold test source, stale/malformed budget row and missing scenario
  binding; clean `git status`.
