# quality/test-suite-size-retirement Specification

## Purpose

Defines the retirement of the shrink-only C++ test-source size budget: the
final nine over-threshold suites are split below 1 500 lines within existing
executables, retaining CTest names, assertions, CLI behavior and `@scenario`
bindings, while `cmake/test-size-budget.tsv` becomes `# ceiling 0` with no rows
and the fail-closed gate remains for future sources.

## Requirements

### Requirement: The nine remaining oversized C++ test sources are split below the 1 500-line threshold

The nine oversized C++ test sources listed in `cmake/test-size-budget.tsv` SHALL
be split along suite seams into files at or below 1 500 lines within their
existing test executables, preserving every assertion, registered CTest name,
CLI argument handling and `@scenario` binding.

#### Scenario: All test sources fit the 1 500-line threshold

- **WHEN** every `.cpp` and `.hpp` under `tests/` and `tools/*/tests/` is measured after the split
- **THEN** the maximum line count is at most 1 500, the nine budgeted files (`sm_test.cpp`, `logview_model_test.cpp`, `com_failures_test.cpp`, `execution_manager_test.cpp`, `app_runtime_test.cpp`, `phm_test.cpp`, `telemetry_core_test.cpp`, `state_client_test.cpp`, `log_daemon_test.cpp`) are split along documented suite seams, and no source needs a `test-size-budget.tsv` row

#### Scenario: SM and PHM suites preserve every test and scenario binding

- **WHEN** `nexigen_sm_tests` and `nexigen_phm_tests` build and run after their splits
- **THEN** the same suites/checks execute in the same order, every original `@scenario` annotation remains valid in its moved file, all new files are at or below 1 500 lines, and the registered CTest names are unchanged

#### Scenario: COM and exec suites preserve CTest names and coverage

- **WHEN** `nexigen_com_tests`, `nexigen_exec_tests` and `nexigen_state_client_tests` build and run after their splits
- **THEN** the target names, CTest commands/timeouts/labels, suite order and checks are preserved, every `@scenario` annotation remains a valid binding, and all new files are at or below 1 500 lines

#### Scenario: App and logview suites preserve harnesses, CLI behavior and checks

- **WHEN** `nexigen_app_runtime_com_tests`, `nexigen_app_tests`, `nexigen_phm_tests` and `nexigen_logview_tests` build and run after their splits
- **THEN** the existing support headers/harness entry points (`run_app_runtime_suites`, `run_app_infrastructure_suites`, `suite_background_pool`, pane-list registration) and command-line behavior are preserved, assertions/check counts are unchanged, and all new files are at or below 1 500 lines

#### Scenario: Logging daemon suites preserve real-daemon invocation and e2e checks

- **WHEN** `nexigen_logging_com_daemon_tests` builds and runs with and without the `nexigen-logd` binary argument
- **THEN** config/e2e and real-daemon suites execute with the same argv dispatch, checks, rotation/archive/storage assertions and CTest command, and all new files are at or below 1 500 lines

### Requirement: Test-size budget registry is retired to zero rows

`cmake/test-size-budget.tsv` SHALL be retired to `# ceiling 0` with no rows;
`check_test_size.py --root . --report` SHALL pass with zero budget rows and
keep failing closed for any new over-threshold test source or malformed/future
budget row.

#### Scenario: Registry is empty at ceiling zero

- **WHEN** `cmake/test-size-budget.tsv` and `check_test_size.py --root . --report` are inspected
- **THEN** the file has the exact header, `# ceiling 0` and no data rows, the gate prints `test-size: ok (0 budget row(s))`, and no source under `tests/` or `tools/*/tests/` exceeds 1 500 lines

#### Scenario: Any future over-threshold test source fails closed

- **WHEN** a fixture adds a test source above 1 500 lines without a budget row
- **THEN** `check_test_size.py` exits non-zero naming the file and count, while a source at exactly 1 500 lines passes

#### Scenario: Budget-row mechanics remain enforced for future rows

- **WHEN** a fixture introduces a budget row with growth, shrink-without-lowering, stale/expired deadline, row count above `# ceiling`, malformed syntax or out-of-scope path
- **THEN** the gate and `nexigen_test_size_gate_selftest` fail with the existing file/count/ceiling/deadline diagnostics and no check was weakened

#### Scenario: Test-size tests and documentation record the retirement

- **WHEN** `test_size_gate_test.py`, `quality/test-suite-size-retirement` scenario tests, `docs/agents/quality-gates.md` and `docs/agents/architecture-rules.md` are inspected
- **THEN** the gate self-tests remain green, active docs no longer claim 9 rows/`# ceiling 9`, and they state `# ceiling 0` with no rows after wave 3/ADR 0124

### Requirement: Split suites keep test layout, CMake wiring and scope unchanged

Split suites SHALL share per-directory test harness/support headers, add their
new sources to existing CMake test executables without new targets or CTest
names, and keep all new test sources/support headers at or below 1 500 lines
with no production/public/source_cpp/CLI/module change.

#### Scenario: New files stay under existing test directories and limit

- **WHEN** the split files and shared support headers are listed
- **THEN** every new file lives under the original file’s `tests/...` or `tools/nexigen-logview/tests/` directory, ends in `.cpp`/`.hpp`, is at most 1 500 lines, and shared state (`g_checks`, `g_failures`, check macros, suite runner, helpers) is defined once per executable via inline/support headers without duplicate-symbol or ODR violations

#### Scenario: CMake wiring preserves executables and CTest names

- **WHEN** `tests/CMakeLists.txt` and `tools/nexigen-logview/CMakeLists.txt` are inspected
- **THEN** the nine existing test executables gain only extra source files, their `add_test` names/commands/timeouts/labels/resource locks stay identical, and no new target or CTest entry is added for the split suites

#### Scenario: Scenario map and traceability bindings stay complete

- **WHEN** `gen_scenario_map.py --check`, `check_traceability.py` and `check_ratchet.py` run after regeneration
- **THEN** every pre-existing `@scenario` annotation still resolves to the same capability/scenario/test owner with only source path/line updated, all 20 new `quality/test-suite-size-retirement` scenarios are bound, and floors are updated without lowering

#### Scenario: No production, public or fact drift

- **WHEN** `check_architecture_docs.py --show-facts`, public-surface/header/build-budget/layering gates run
- **THEN** modules 19, headers 553 (500 public + 53 detail), `source_cpp` 275 and CLI 23 are unchanged, no `include/`, `src/` or production/build file outside test CMake/docs/tooling changed, and public/JSON/closure budgets remain identical

### Requirement: Split suites preserve behavior, coverage and quality gates

Splitting SHALL preserve test behavior, assertions, skips, sanitizer configs,
coverage floors and traceability bindings across all eight matrix cells; no
test may be weakened, disabled, skipped or retargeted.

#### Scenario: Assertions and test counts remain unchanged

- **WHEN** the git diff of the nine split suites is reviewed against baseline
- **THEN** only file moves, shared harness extraction, includes/namespace glue and CMake source-list updates change; every `NX_CHECK` assertion and failed-check expectation is preserved with no removed/relaxed checks, no new `GTEST_SKIP`/skip return and no changed test order

#### Scenario: Full matrix cells stay green with the same skips

- **WHEN** `scripts/run-test-matrix.sh -j 64` runs sequentially in Debug/Release/TSan/ASan COM/COM-free cells
- **THEN** all eight cells configure/build/ctest PASS with zero failures, the same registered CTest names/pass counts and only existing named skips; build/TSan/ASan behavior of moved suites is unchanged

#### Scenario: Coverage and ratchet floors are preserved

- **WHEN** `scripts/validate.sh --tier coverage` and `--tier coverage-com` run
- **THEN** coverage module/branch/total floors are met without lowering any floor in `quality/ratchet.tsv`; new capability adds only its 20 scenarios/floor 100.0 and raised scenario-map floors are registered by the script

#### Scenario: Static gates and tooling stay green

- **WHEN** quality gates, Clang format, test-size, header-size/closure, layering, config/schema/contract gates, docs links and spec consistency run
- **THEN** all pass, no test source exceeds 1 500 lines, and test CMake source lists/build budget remain consistent with no new warnings or format drift

### Requirement: Traceability, ADR and final verification record the retirement

Capability `quality/test-suite-size-retirement` SHALL bind 20 scenarios at floor
100.0; ADR 0124 SHALL record the final nine-suite split, zero-row budget and
verification; docs, facts, scenario map/floors, amendments and the final
sequential full-matrix verification SHALL pass.

#### Scenario: Traceability, floors and facts reflect the retirement

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check`, `check_ratchet.py` and `check_architecture_docs.py --show-facts` run after archive
- **THEN** `quality/test-suite-size-retirement` is bound at floor 100.0 (20/20), all 242 capabilities meet floors, facts are modules 19, headers 553 (500 public + 53 detail), `source_cpp` 275, CLI 23, capabilities 242, requirements 1 901, scenarios 5 796, ADRs 123, archived changes 415 and `test-size-budget.tsv` has 0 rows/`# ceiling 0`

#### Scenario: ADR, rules and documentation record the split and zero ceiling

- **WHEN** ADR 0124, `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`, AGENTS, CHANGELOG, GLOSSARY/GLOSSARY_RUS, architecture facts, project overview/brief/README and new capability spec are inspected
- **THEN** they list all nine split suites/new files, record CTest/scenario/behavior preservation, state `# ceiling 0` with no rows, update current values and review checklist, and `check_docs_links.py` passes

#### Scenario: Final sequential verification and full matrix pass

- **WHEN** strict OpenSpec validation, static quality gates, targeted/full test suites, CI tier, both coverage tiers and the canonical eight-cell `scripts/run-test-matrix.sh -j 64` run sequentially in this final wave
- **THEN** all steps/cells pass with zero failures and only existing named skips, temporary-copy negative fixtures fail closed for new over-threshold sources/budget-row drift, facts/archives/amendments are current and the worktree is clean
