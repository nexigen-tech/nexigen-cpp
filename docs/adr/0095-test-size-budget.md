# ADR 0095: Test source size budget — split the two largest suites and enforce shrink-only ceilings

- **Status:** Accepted
- **Date:** 2026-12-23
- **Change:** `test-size-budget`
- **Decision:** Bound C++ test source size with the deterministic, build-free
  `cmake/check_test_size.py` gate and the shrink-only
  `cmake/test-size-budget.tsv` registry at a **1 500-line** threshold. Record
  all 15 existing over-threshold test files at their measured ceilings
  (`# ceiling 15`, deadline `2027-03-31`, 40 543 lines combined), split the two
  largest along their suite seams into files at or below 1 500 lines, then
  lower the registry to the remaining **13 rows / `# ceiling 13`**. The target
  is `# ceiling 0` as the remaining files are split in later waves. Add rule
  **7.7** to `docs/agents/architecture-rules.md` and an `AGENTS.md` pointer so
  a new over-threshold test file fails mechanically. No production code,
  public API/ABI, header, `src/`, `tools/` implementation, compiled target,
  threshold or existing floor lowering.
- **Gates:** `openspec validate test-size-budget --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/check_test_size.py --root .` and `--report`,
  `python3 tests/quality/test_size_gate_test.py`,
  `python3 cmake/check_ratchet.py --root .` and `--self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`,
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/report_test_cycle.py --self-test`,
  `scripts/run-quality-gates.sh`, targeted `nexigen_recorder_tests` and
  `nexigen_app_suite_tests`, `nexigen_test_size_gate` and its self-test in
  Debug/Release, both coverage tiers with `-j 64`, and the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

Baseline on clean `HEAD 6db3cd34` (after `ratchet-traceability-floors` and
`coverage-debt-wave4`, ADR 0093/0094): 19 modules, 608 headers (553 public +
55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 565
requirements, 4 507 scenarios, 93 ADRs, 378 archived changes;
`quality/scenario-map.tsv` 1 626 / 4 507 = 36.08 % (global floor 36.07,
residual 2 881), 70 ratchet gates and 198 risk floors accepted.

The measured inventory scans every `.cpp`/`.hpp` under `tests/` and
`tools/*/tests/` (293 files). Exactly 15 files exceed 1 500 lines, 40 543
lines combined:

```text
5195 tests/recorder/recorder_test.cpp
5125 tests/exec/app_suite_test.cpp
3581 tests/chrono/time_base_test.cpp
3460 tests/core/core_test.cpp
2847 tests/chrono/chrono_test.cpp
2681 tests/metrics/metric_provider_test.cpp
2174 tests/sm/sm_test.cpp
2166 tools/nexigen-logview/tests/logview_model_test.cpp
2122 tests/com/com_failures_test.cpp
2039 tests/exec/execution_manager_test.cpp
1963 tests/app/app_runtime_test.cpp
1942 tests/phm/phm_test.cpp
1812 tests/app/telemetry_core_test.cpp
1798 tests/exec/state_client_test.cpp
1638 tests/logging/log_daemon_test.cpp
```

Rule 7.2 covers headers only; repeated coverage waves appended behavior tests
to existing monoliths rather than opening suite seams. Large test translation
units slow targeted compile/test feedback and blur suite ownership, and
without a budget the growth can repeat after every change.

## Decision

### Registry and gate semantics

`cmake/test-size-budget.tsv` has the header
`# file<TAB>budget<TAB>deadline<TAB>reason`, a `# ceiling` row-count cap, and
one row per over-threshold file with a positive integer ceiling, an ISO
`YYYY-MM-DD` deadline and a non-empty reason relative to `tests/` or
`tools/*/tests/`. The line count uses the same `splitlines()` rule as
`cmake/check_header_size.py`.

`cmake/check_test_size.py` (no compiler, build tree or PyYAML) fails closed on:

- a scanned file over 1 500 lines with no budget row, naming file and count;
- growth over the recorded ceiling, naming file, measured count and ceiling;
- a measured count below the recorded ceiling while still over 1 500 lines,
  requiring the ceiling to be lowered in the same change;
- a stale row (file at or below 1 500 lines or missing) or an expired deadline,
  naming the row/file and deadline;
- a registry row count above `# ceiling`, naming count and ceiling;
- malformed, duplicate, out-of-scope or empty-reason rows with line/file
  diagnostics.

CLI options are `--root`, `--budget`, `--report`, `--today YYYY-MM-DD` with
exit 0 clean, 1 violation and 2 usage/read error. The gate is added to
`cmake/quality_gate_runner.py` and registered as `nexigen_test_size_gate` and
`nexigen_test_size_gate_selftest` in both Python-present and Python-absent
branches of `tests/CMakeLists.txt`.

### Split of the two largest suites

`tests/recorder/recorder_test.cpp` (5 195 lines) keeps its single `main` and
single allocation-trap definition and is split along suite seams into
`recorder_storage_test.cpp`, `recorder_video_test.cpp`,
`recorder_codec_test.cpp`, `recorder_serialization_test.cpp`,
`recorder_validation_test.cpp` and `recorder_telemetry_test.cpp`, sharing
declarations through `recorder_test_support.hpp`.

`tests/exec/app_suite_test.cpp` (5 125 lines) keeps its single `main` and is
split into `app_suite_manifest_test.cpp`, `app_suite_state_test.cpp`,
`app_suite_policy_test.cpp`, `app_suite_artifacts_test.cpp` and
`app_suite_launch_test.cpp`, sharing declarations/helpers through
`app_suite_test_support.hpp`.

The new sources are added to the existing `nexigen_recorder_tests` and
`nexigen_app_suite_tests` `add_executable` lists; no new compiled target or
CTest rename is introduced. All split files and headers are <= 1 500 lines,
all 3 930 recorder checks and 1 232 app-suite checks stay unchanged, and all 76
recorder and 165 app-suite `@scenario` annotations keep their bindings
(`quality/scenario-map.tsv` changes only in source line positions). The two
removed rows lower `# ceiling` from 15 to **13**; the remaining 13 ceilings
still match their measured counts.

### Normative rule and traceability lock

Rule 7.7 in `docs/agents/architecture-rules.md` requires a registry row for
any test source over 1 500 lines, marks the rule `[now]` via
`cmake/check_test_size.py`, and states that rows are shrink-only and splits
must preserve registered CTest names and `@scenario` bindings. `AGENTS.md`
carries a pointer under `## Architecture`.

The new fixture test `tests/quality/test_size_gate_test.py` binds the six new
scenarios of the ADDED `quality/code-structure` requirement
`Test source size is budgeted and shrink-only`, including positive fixtures and
a fixture-tree split check through `gen_scenario_map.py --check`. At archive
the requirement/scenario counts move from 1 565 / 4 507 to **1 566 / 4 513**
and the bound map from 1 626 / 4 507 = 36.08 % to **1 632 / 4 513 = 36.16 %**
(measured 36.1622 %, residual 2 881). Per ADR 0093 raise the global
`traceability.scenario` floor 36.07 -> **36.16**, `tier:low` 16.74 -> **16.89**
(the archived plan's recorded floor; the regenerated map measures 193 / 1 123 =
17.19 % after the six added scenarios), and the `quality/code-structure` risk floor
0.0 -> **26.08** (6 / 23 scenarios); every other floor and the 70-gate /
198-risk-floor counts stay unchanged.

## Rejected Alternatives

- **Review-only rule without a gate.** Convention alone cannot stop a new
  5 000-line test file; rule 7.7 needs mechanical enforcement like rule 7.2.
- **Split the top two files without a registry.** Future waves could recreate
  the same monoliths with no ceiling or deadline to expose the debt.
- **A generic line-count budget inside the CCN gate.** Cyclomatic complexity
  measures function shape, not translation-unit size or suite ownership; a
  separate test-source registry keeps both rules independent and explicit.
- **Exclude tool-local tests under `tools/*/tests/`.** Tool test suites grow
  by the same pattern and are part of the scanned C++ test surface.
- **Lower or remove an existing floor.** Ratchets are shrink-only; the new
  requirement only raises measured traceability floors after archive.

## Verification

- `python3 cmake/check_test_size.py --root .` accepts 13 rows; the fixture
  self-test covers every failure mode, positive boundary, tool scope,
  out-of-scope paths and split-preservation with both Python CTest branches.
- `openspec validate test-size-budget --strict` and
  `openspec validate --specs --strict` (198/0) pass; archive validation passes
  after closeout.
- Targeted `nexigen_recorder_tests` (3 930 checks) and
  `nexigen_app_suite_tests` (1 232 checks) pass in Debug and Release with
  unchanged suite names; `clang-format` is clean.
- Pre-archive `gen_scenario_map.py --root . --check` stays at 1 626 / 4 507 =
  36.08 %, 70 gates, read-only. After archive it reports 1 632 / 4 513 =
  36.16 %, global floor 36.16, 70 gates; `check_ratchet.py` accepts 70 gates
  and 198 risk floors.
- `scripts/run-quality-gates.sh`, both coverage tiers with `-j 64`, the
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`, architecture docs
  and archived change-facts checks pass; final facts are 19 modules, 608
  headers (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198
  capabilities, 1 566 requirements, 4 513 scenarios, 94 ADRs and 379 archived
  changes.
