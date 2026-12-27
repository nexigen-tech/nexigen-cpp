# ADR 0124: Test suites wave 3 — split the final nine suites and retire the test-size registry to zero

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `split-test-suites-wave3`
- **Decision:** Finish the shrink-only test-source program started by ADR 0095 and
  continued by ADR 0096: split the final nine over-threshold test sources along
  their existing suite seams into files at or below 1 500 lines within their
  existing executables, preserving every assertion, CTest name, CLI argument
  handling and `@scenario` binding. Retire `cmake/test-size-budget.tsv` to the
  exact header plus **`# ceiling 0` with no data rows** while keeping
  `cmake/check_test_size.py` and its self-test unchanged and fail-closed for
  future over-threshold sources or malformed budget rows. Add the compiler-free
  `tests/quality/test_suite_retirement_test.py` (20 scenarios), register it as
  `nexigen_test_suite_retirement_test`, add capability
  `quality/test-suite-size-retirement` (5 requirements, 20 scenarios) at
  standard/100.0, and record the final facts. No production code, public
  header, `source_cpp`, CLI tool, module, target, threshold or coverage/floor
  lowering.
- **Gates:** `openspec validate split-test-suites-wave3 --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`,
  `python3 cmake/check_test_size.py --root . --report` (`test-size: ok (0 budget
  row(s))`), `python3 tests/quality/test_size_gate_test.py`,
  `python3 tests/quality/test_suite_retirement_test.py`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .` and `--show-facts`,
  `python3 cmake/check_public_surface.py`, `check_json_free.py`,
  `check_header_closure.py`, `check_header_size.py`, `check_build_budget.py`,
  `check_layering.py`, `check_detail_privacy.py`, `check_config_api.py
  --report`, contract/schema/config gates, docs links, `clang-format`, targeted
  and full CTest suites in COM and COM-free configurations, Clang format,
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci --j 64`, both
  coverage tiers `-j 64`, and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Context

Baseline on clean `HEAD 03874edb` (`consolidate-json-schema-runtime`): 19
modules, 553 headers (500 public + 53 `detail/`), 275 `source_cpp`, 23 CLI
tools, 241 capabilities, 1 896 requirements, 5 776 scenarios, 122 ADRs, 414
archived changes; 14 platform contracts; 28 JSON schemas; scenario map
2 956 / 5 776 = 51.18 % (70 gates, 241 risk floors). `cmake/test-size-budget.tsv`
still carried the last **9 rows / `# ceiling 9`** with target `# ceiling 0` and
deadline `2027-03-31`:

| Test source | Baseline lines | `@scenario` annotations |
|---|---:|---:|
| `tests/sm/sm_test.cpp` | 2 172 | 27 |
| `tools/nexigen-logview/tests/logview_model_test.cpp` | 2 166 | 0 |
| `tests/com/com_failures_test.cpp` | 2 122 | 6 |
| `tests/exec/execution_manager_test.cpp` | 2 039 | 52 |
| `tests/app/app_runtime_test.cpp` | 1 942 | 34 |
| `tests/phm/phm_test.cpp` | 1 941 | 0 |
| `tests/app/telemetry_core_test.cpp` | 1 805 | 58 |
| `tests/exec/state_client_test.cpp` | 1 798 | 21 |
| `tests/logging/log_daemon_test.cpp` | 1 638 | 0 |

The nine files held 198 `@scenario` annotations (27 sm, 6 com, 52 exec, 34 app
runtime, 58 telemetry, 21 state client; logview/phm/log_daemon have none).
They were already organized as named `test_*`/`suite_*` functions plus one
`main` (or called from `com_test_main.cpp` / `tests/app/main.cpp`), so the
splits follow those seams verbatim.

## Decision

### Split inventory

Each split keeps one `main`/allocation trap per executable and local support
headers under the original test directories; all new sources and support
headers are at or below 1 500 lines and were added only to the existing
executable source lists:

- `tests/sm/sm_test.cpp` → `sm_test_support.hpp`; `sm_test.cpp`,
  `sm_root_ucm_test.cpp`, `sm_lsm_test.cpp`, `sm_lsm_runtime_json_test.cpp`
  (`nexigen_sm_tests`).
- `tools/nexigen-logview/tests/logview_model_test.cpp` →
  `logview_model_test_support.hpp`; `logview_model_test.cpp`,
  `logview_model_basic_test.cpp`, `logview_model_model_test.cpp`,
  `logview_model_views_test.cpp` (`nexigen_logview_tests`).
- `tests/com/com_failures_test.cpp` → `com_failures_test_support.hpp`;
  `com_failures_test.cpp`, `com_failures_wave1_test.cpp`,
  `com_failures_wave1_events_test.cpp` (`nexigen_com_tests`, called in unchanged
  order by `com_test_main.cpp`).
- `tests/exec/execution_manager_test.cpp` →
  `execution_manager_test_support.hpp`; `execution_manager_test.cpp`,
  `execution_manager_process_test.cpp`,
  `execution_manager_privilege_test.cpp` (`nexigen_exec_tests`).
- `tests/app/app_runtime_test.cpp` → `app_runtime_test_support.hpp`;
  `app_runtime_test.cpp`, `app_runtime_ports_test.cpp`,
  `app_runtime_supervision_test.cpp` (`nexigen_app_runtime_com_tests`).
- `tests/phm/phm_test.cpp` → `phm_test_support.hpp`; `phm_test.cpp`,
  `phm_manifest_watchdog_test.cpp`, `phm_identity_entity_test.cpp`
  (`nexigen_phm_tests`).
- `tests/app/telemetry_core_test.cpp` → `telemetry_core_test_support.hpp`;
  `telemetry_core_test.cpp`, `telemetry_core_lifecycle_test.cpp`,
  `telemetry_core_contract_test.cpp` (`nexigen_app_tests`, preserving
  `run_app_infrastructure_suites`/`suite_background_pool` and integration in
  `tests/app/main.cpp`).
- `tests/exec/state_client_test.cpp` → `state_client_test_support.hpp`;
  `state_client_test.cpp`, `state_client_rootfg_test.cpp`,
  `state_client_foundation_test.cpp` (`nexigen_state_client_tests`, final
  process-count check in `main`).
- `tests/logging/log_daemon_test.cpp` → `log_daemon_test_support.hpp`;
  `log_daemon_test.cpp`, `log_daemon_real_test.cpp`
  (`nexigen_logging_com_daemon_tests`, preserving `main(argc, argv)`
  `g_daemon_bin` dispatch and the `$<TARGET_FILE:nexigen-logd>` CTest command).

Shared harness state (`g_checks`, `g_failures`, `NX_CHECK`, suite runners,
fixture helpers, `g_daemon_bin`, fault hooks) is defined once per executable
through inline/support headers; no anonymous-namespace duplicates or ODR
issues. `tests/CMakeLists.txt` and `tools/nexigen-logview/CMakeLists.txt` only
gain source files on the existing seven/nine executables; no new compiled
target or CTest name is added for a split suite, and `add_test` names, commands,
timeouts, labels, resource locks and properties stay unchanged.

### Registry retirement and guardrails

`cmake/test-size-budget.tsv` becomes exactly:

```text
# file	budget	deadline	reason
# ceiling	0
```

`cmake/check_test_size.py` is unchanged and keeps failing closed for any future
over-threshold source, missing/grown/shrunk/stale/expired/malformed/out-of-scope
budget row, or row count above `# ceiling`; `python3
cmake/check_test_size.py --root . --report` prints `test-size: ok (0 budget
row(s))`. `tests/quality/test_size_gate_test.py` stays green with unchanged
checks. New `tests/quality/test_suite_retirement_test.py` (<1 500 lines, 20
`@scenario` bindings) checks the line limit, split inventory, support layout,
zero-row registry/gate output, CMake/CTest preservation, scenario-map and
traceability binding preservation, no production/public/source_cpp/CLI drift,
assertion/check counts, chosen coverage floors, static gates, final facts, ADR
and docs, and fail-closed temp fixtures for over-threshold sources, budget-row
mechanics, missing/duplicate harness state and a missing scenario binding. It is
registered in both Python branches of `tests/CMakeLists.txt` with
`SKIP_RETURN_CODE 77`.

### Traceability, docs and facts

`quality/traceability.tsv` and `quality/traceability-risk.tsv` add
`quality/test-suite-size-retirement` (standard, floor 100.0, measured 20/20) to
the existing split executables and gates. After archive the scenario map is
2 976 bound / 5 796 total = 51.34 % (70 gates, 242 capability floors); floors
are raised only by `gen_scenario_map.py --update-floors` and never lowered.
The scenario map preserves all 198 pre-existing `(capability, scenario, test)`
bindings with only source path/line updates. The three new tool-local logview
test translation units raise the `src/`+`tools/` `.cpp` denominator from 509
to 512, so `quality/build-budget.tsv` lowers the shrink-only `header_ratio`
ceiling from 0.9823182711198428 to **0.9765625** (500/512); public_headers
(500), JSON reach/direct carriers (1.4 % / 6) and closure >50 (2) stay
unchanged.

## Rejected Alternatives

- **Raise the 1 500-line threshold or renew the 2027 deadline.** Hides the
  monoliths and reverses the shrink-only direction of ADR 0095/0096.
- **Leave nine rows / ceiling 9 with a renewed deadline.** The rows have been
  paid down; a zero ceiling keeps the gate fail-closed for future sources.
- **Merge or delete assertions to fit the limit.** Assertions, check counts,
  suite order and `@scenario` bindings are preserved; only file layout and
  shared support extraction change.
- **Add new test executables/CTest names for the splits.** Keeps ownership
  readable but would churn CTest/CI scheduling; existing targets suffice.
- **Lower coverage, traceability or risk floors.** Floors are shrink-only and
  unchanged/raised; no coverage relaxation is permitted.
- **Change production code or public headers to help test layout.** The wave is
  tests/tooling/docs only; production/public surfaces remain byte-stable.

## Verification

- strict OpenSpec validations (active/specs/archived) pass; active change
  expected facts are modules 19, headers 553 (500 public + 53 detail),
  `source_cpp` 275, CLI 23, capabilities 241 → 242, requirements 1 896 → 1 901,
  scenarios 5 776 → 5 796, ADRs 122 → 123, archived changes 414 → 415; archived
  change-facts amendments are refreshed.
- `cmake/test-size-budget.tsv` has exact header + `# ceiling 0`, no rows;
  `check_test_size.py --report` prints `test-size: ok (0 budget row(s))`; all
  test `.cpp`/`.hpp` under `tests/` and `tools/*/tests/` are ≤1 500 lines;
  `test_size_gate_test.py` and `test_suite_retirement_test.py` pass including
  their temp-copy negative fixtures for >1 500 sources, budget-row drift and
  missing scenario bindings.
- Targeted suites pass in COM and COM-free Debug/Release: `nexigen_sm_tests`
  (595 checks), `nexigen_logview_tests` (60 811 checks), `nexigen_com_tests`
  (2 649 checks), `nexigen_exec_tests`, `nexigen_app_runtime_com_tests`,
  `nexigen_phm_tests` (663 checks), `nexigen_app_tests` (1 663 COM checks),
  `nexigen_state_client_tests` (376 checks) and
  `nexigen_logging_com_daemon_tests` (243 checks). All 198 existing `@scenario`
  annotations resolve to the same capability/scenario/test owner; all 20 new
  scenarios are bound.
- `clang-format`, quality gates (`check_build_budget.py` reports `header_ratio`
  0.977 measured / ceiling 0.9765625 = 500/512; public headers 500, JSON reach
  1.4 % / direct carriers 6 and closure >50 = 2 unchanged),
  `scripts/validate.sh --tier ci --j 64`, `scripts/validate.sh --tier coverage
  --j 64`, `scripts/validate.sh --tier coverage-com --j 64` (floors preserved)
  and the canonical eight-cell `scripts/run-test-matrix.sh -j 64` pass with
  zero failures and only existing named skips. No generated logs are committed;
  final worktree is clean.
