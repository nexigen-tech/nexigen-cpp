# Proposal

## Why

`cmake/test-size-budget.tsv` is the last unfinished shrink-only test-architecture
debt from ADR 0095/0096: it still carries **9 rows / `# ceiling 9`** with the
explicit target **`# ceiling 0`** and deadline `2027-03-31`:

| Test source | Current lines |
|---|---:|
| `tests/sm/sm_test.cpp` | 2 172 |
| `tools/nexigen-logview/tests/logview_model_test.cpp` | 2 166 |
| `tests/com/com_failures_test.cpp` | 2 122 |
| `tests/exec/execution_manager_test.cpp` | 2 039 |
| `tests/app/app_runtime_test.cpp` | 1 942 |
| `tests/phm/phm_test.cpp` | 1 941 |
| `tests/app/telemetry_core_test.cpp` | 1 805 |
| `tests/exec/state_client_test.cpp` | 1 798 |
| `tests/logging/log_daemon_test.cpp` | 1 638 |

These nine monolithic TUs keep test iteration recompilation, review and failure
attribution expensive and force every gate run to report a non-zero budget
ceiling. The earlier waves (`split-test-suites-wave1/2`, ADR 0096) reduced
15 → 13 → 9 rows; this change finishes the remaining **9 suites in one wave**
and retires the registry to **`# ceiling 0` with no rows** (gate stays active
for any future over-threshold source). It changes no production code, public
header, runtime behavior, coverage floor or test assertion — only test file
layout, shared harness headers, CMake source lists and test/traceability/docs
records.

Baseline on clean `HEAD 03874edb` (`consolidate-json-schema-runtime`): 19
modules, 553 headers (500 public + 53 detail), 275 `source_cpp`, 23 CLI tools,
241 capabilities, 1 896 requirements, 5 776 scenarios, 122 ADRs, 414 archived
changes; scenario map 2 956 / 5 776 = 51.18 % (70 gates + 241 risk floors);
`cmake/test-size-budget.tsv` 9 rows / `# ceiling 9`; 8-cell matrix PASS
(178/328 tests); 14 platform contracts; 28 JSON schemas; `quality/ratchet.tsv`
traceability floors and coverage floors unchanged.

## What Changes

- **Split all nine budgeted test sources along existing suite seams** within
  their existing directories and executables, each resulting file (and shared
  support `.hpp`) ≤ 1 500 lines:
  - `tests/sm/sm_test.cpp` 2 172 → `sm_test.cpp` (harness/main + core suites)
    + `sm_root_ucm_test.cpp` + `sm_lsm_test.cpp` +
    `sm_lsm_runtime_json_test.cpp` + `sm_test_support.hpp`;
  - `tools/nexigen-logview/tests/logview_model_test.cpp` 2 166 →
    `logview_model_test.cpp` (harness/main) + `logview_model_basic_test.cpp`
    + `logview_model_model_test.cpp` + `logview_model_views_test.cpp` +
    `logview_model_test_support.hpp`;
  - `tests/com/com_failures_test.cpp` 2 122 → `com_failures_test.cpp`
    (meter/pubsub failures, mutation boundaries, counters) +
    `com_failures_wave1_test.cpp` + `com_failures_wave1_events_test.cpp` +
    shared declarations in `com_test_support.hpp`/support header;
  - `tests/exec/execution_manager_test.cpp` 2 039 →
    `execution_manager_test.cpp` (harness/main + metadata/instance/config
    suites) + `execution_manager_process_test.cpp` +
    `execution_manager_privilege_test.cpp` +
    `execution_manager_test_support.hpp`;
  - `tests/app/app_runtime_test.cpp` 1 942 → `app_runtime_test.cpp` (harness/
    main + identity/lifecycle/settings/input-output) +
    `app_runtime_ports_test.cpp` + `app_runtime_supervision_test.cpp` +
    `app_runtime_test_support.hpp`;
  - `tests/phm/phm_test.cpp` 1 941 → `phm_test.cpp` (harness/main +
    vocabulary/health/supervision/recovery) + `phm_manifest_watchdog_test.cpp`
    + `phm_identity_entity_test.cpp` + `phm_test_support.hpp`;
  - `tests/app/telemetry_core_test.cpp` 1 805 → `telemetry_core_test.cpp`
    (harness/main + lifecycle/failures/signals) +
    `telemetry_core_lifecycle_test.cpp` + `telemetry_core_contract_test.cpp` +
    shared harness/support header;
  - `tests/exec/state_client_test.cpp` 1 798 → `state_client_test.cpp`
    (harness/main + state-client/transition/dependency suites) +
    `state_client_rootfg_test.cpp` + `state_client_foundation_test.cpp` +
    `state_client_test_support.hpp`;
  - `tests/logging/log_daemon_test.cpp` 1 638 → `log_daemon_test.cpp`
    (harness/main + config/e2e) + `log_daemon_real_test.cpp` (all
    `real_daemon_*` suites) + `log_daemon_test_support.hpp`.
- **Preserve test semantics exactly.** All assert statements/`NX_CHECK`
  checks, suite order, skip/exit behavior, command-line handling
  (`g_daemon_bin`, process-count final check), sanitizer/config behavior,
  CMake labels/timeouts/resource locks and every `@scenario` annotation move
  verbatim (or remain in the owning split file); shared harness state
  (`g_checks`, `g_failures`, `run_suite`, check macros, helpers, globals) is
  defined once per executable via inline/support headers without ODR/duplicate
  symbols. No test is added to or removed from an existing executable/CTest
  name; no assertion is relaxed, disabled or skipped.
- **Retire `cmake/test-size-budget.tsv`:** remove all 9 rows and set
  `# ceiling 0` (header retained, no data rows); `check_test_size.py --root .
  --report` returns `test-size: ok (0 budget row(s))`. The gate remains
  unchanged for future over-threshold files and budget-row mechanics; its
  existing 6-scenario self-test remains green.
- **CMake/tool wiring:** add the new `.cpp` files to the existing executables
  only (`nexigen_sm_tests`, `nexigen_logview_tests`, `nexigen_com_tests`,
  `nexigen_exec_tests`, `nexigen_app_runtime_com_tests`, `nexigen_phm_tests`,
  `nexigen_app_tests`, `nexigen_state_client_tests`,
  `nexigen_logging_com_daemon_tests`); no new target, CTest name, link change
  or production file. Update `tests/quality/test_suite_retirement_test.py`
  (new compiler-free scenario test, <1 500 lines) and `tests/CMakeLists.txt`
  registration to verify all 20 scenarios without weakening the existing
  test-size gate tests.
- **Traceability/docs/ADR:** new capability
  `quality/test-suite-size-retirement` (5 requirements / 20 scenarios),
  traceability/risk row `standard` floor 100.0 (20/20), ADR 0124
  (`0124-split-test-suites-wave3.md`), MODIFIED `quality/code-structure`
  requirement (same 6 scenario titles, states `# ceiling 0` with no rows),
  scenario map/floors and ratchet regeneration, docs updates
  (`quality-gates`, `architecture-rules`, AGENTS, CHANGELOG, glossaries,
  facts/architecture/README/project overview/brief/Russian doc) and archived
  amendments. Final wave runs sequential CI tier, both coverage tiers and the
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`.

## Capabilities

### New Capabilities

- `quality/test-suite-size-retirement`: nine final suite splits below 1 500
  lines with preserved CTest/assertion/scenario behavior, zero-row `# ceiling
  0` registry and guardrails, CMake/scope preservation, coverage/quality gates
  and final traceability/verification (5 requirements, 20 scenarios).

### Modified Capabilities

- `quality/code-structure`: "Test source size is budgeted and shrink-only"
  records the retired zero-row registry (`# ceiling 0`) while preserving the
  gate mechanics for future over-threshold sources and the split-binding
  scenario.

## Impact

- **Performance/latency/memory:** no production runtime/hot-path change; test
  compilation and iteration become more granular (smaller TUs compile in
  parallel with `-j 64`), binary/test behavior unchanged.
- **Public API/install/contracts:** none; public headers stay 500/553/53,
  `source_cpp` 275, modules 19, CLI 23; 28 JSON schemas, 14 platform contracts,
  coverage floors and runtime libraries unchanged.
- **Code/tooling (tests only):** nine test suites split into ~25 test
  `.cpp`/support header files under existing test directories; updated source
  lists in `tests/CMakeLists.txt` and `tools/nexigen-logview/CMakeLists.txt`;
  `cmake/test-size-budget.tsv` `# ceiling 0` with no rows; new
  `tests/quality/test_suite_retirement_test.py` and CTest registration; no new
  executable/CTest names for moved suites and no changes outside
  tests/tests-tooling/docs.
- **Specs/docs/records:** new capability spec, MODIFIED `quality/code-structure`
  delta, ADR 0124, updated quality-gates/architecture-rules/AGENTS/glossaries/
  architecture facts/project overview/brief/Russian/README/CHANGELOG,
  traceability/risk rows, scenario map/floors and archived amendments.
- **Gates:** `openspec validate split-test-suites-wave3 --strict`;
  `check_test_size.py --root . --report` (`ok (0 budget row(s))`); test-size
  gate self-test; `gen_scenario_map --check`; `check_traceability`,
  `check_ratchet`, `check_architecture_docs`, quality gates, targeted/full
  CTest suites, CI tier, both coverage tiers and final sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; temp-copy negative fixtures for
  over-threshold test source/budget-row drift.
- **Expected facts after archive:** modules 19; headers 553 (500 public + 53
  detail); `source_cpp` 275; CLI 23; capabilities **241 → 242**; requirements
  **1 896 → 1 901**; scenarios **5 776 → 5 796**; ADRs **122 → 123**;
  archived changes **414 → 415**; `test-size-budget.tsv` 0 rows/`# ceiling 0`.
