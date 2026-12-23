# Proposal

## Why

The test layer has grown without a size boundary. C++ test sources now total
more than 106 000 lines across `tests/`, and 15 test files exceed 1 500 lines
(40 543 lines combined):

| Test file | Lines |
|---|---:|
| `tests/recorder/recorder_test.cpp` | 5 195 |
| `tests/exec/app_suite_test.cpp` | 5 125 |
| `tests/chrono/time_base_test.cpp` | 3 581 |
| `tests/core/core_test.cpp` | 3 460 |
| `tests/chrono/chrono_test.cpp` | 2 847 |
| `tests/metrics/metric_provider_test.cpp` | 2 681 |
| `tests/sm/sm_test.cpp` | 2 174 |
| `tools/nexigen-logview/tests/logview_model_test.cpp` | 2 166 |
| `tests/com/com_failures_test.cpp` | 2 122 |
| `tests/exec/execution_manager_test.cpp` | 2 039 |
| `tests/app/app_runtime_test.cpp` | 1 963 |
| `tests/phm/phm_test.cpp` | 1 942 |
| `tests/app/telemetry_core_test.cpp` | 1 812 |
| `tests/exec/state_client_test.cpp` | 1 798 |
| `tests/logging/log_daemon_test.cpp` | 1 638 |

`coverage-debt-wave4` appended behavior tests to existing monoliths rather than
creating suite seams. Large test translation units slow targeted
compile/test feedback, make review and ownership harder, blur suite
boundaries, and make future coverage/mutation work more expensive. The
architecture rules have a shrink-only size budget for headers (rule 7.2, ADR
0089/0090) but no equivalent rule or gate for test sources, so the growth can
repeat after every change.

This change introduces the test-size budget gate, splits the two largest test
files along their existing suite seams, and adds rule 7.7 to the architecture
rules so a new over-threshold test file cannot land unnoticed. No production
code, API, header, target, threshold or floor lowering.

Baseline on clean `HEAD 6db3cd34` (after `ratchet-traceability-floors` and
`coverage-debt-wave4`, ADR 0093/0094): 19 modules, 608 headers (553 public + 55
detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 565
requirements, 4 507 scenarios, 93 ADRs, 378 archived changes;
`quality/scenario-map.tsv` 1 626 / 4 507 = 36.08 % (global floor 36.07,
residual 2 881), 70 ratchet gates and 198 protected risk floors.

## What Changes

- **Add a shrink-only test-source size budget.**
  - `cmake/test-size-budget.tsv` with `# file<TAB>budget<TAB>deadline<TAB>reason`
    and `# ceiling` row count, covering test sources under `tests/` and
    `tools/*/tests/` (`.cpp`/`.hpp`).
  - Threshold **1 500 lines**. Initial registry records all 15 existing files
    over the threshold with their measured line count as ceiling, a
    `2027-03-31` deadline and a split reason (`# ceiling 15`). Splitting the
    two largest files removes their rows and lowers the registry to the
    remaining 13 rows (`# ceiling 13`); the target is `# ceiling 0` as the
    remaining files are split in later waves.
  - New deterministic gate `cmake/check_test_size.py` (no compiler/build
    tree) fails closed on: a test source over 1 500 lines without a budget row;
    growth above the recorded ceiling; a count below the ceiling without
    lowering it; a stale row (file at or below 1 500 lines) or expired row; a
    row count above `# ceiling`; malformed, duplicate or out-of-scope rows.
    Diagnostics name the file, measured count and ceiling/deadline.
- **Split the two largest test files along suite seams.** Split
  `tests/recorder/recorder_test.cpp` (5 195 lines) and
  `tests/exec/app_suite_test.cpp` (5 125 lines) into files of at most 1 500
  lines under the same test directories, keeping each file focused on one
  suite seam (recorder storage/export/schema/lifecycle; app-suite
  manifest/launch/supervision/state-control). Add the new sources to the same
  existing test executables in `tests/CMakeLists.txt`; preserve every
  registered CTest name, all `@scenario` annotations and line-count
  ownership, keep a single `main` and a single allocation-trap definition per
  executable.
- **Add the normative rule that prevents recurrence.** Add rule **7.7** to
  `docs/agents/architecture-rules.md` and a pointer in `AGENTS.md`:
  a test source over 1 500 lines needs a `cmake/test-size-budget.tsv` row;
  new over-threshold files fail `cmake/check_test_size.py`; rows are
  shrink-only, and a split preserves registered test names and scenario
  bindings. This turns the rule into a `[now]` gate, like rule 7.2 for headers.
- **Tests and spec delta.** Add `tests/quality/test_size_gate_test.py` with 6
  fixture scenarios and one `@scenario` annotation per scenario; register
  `nexigen_test_size_gate` and `nexigen_test_size_gate_selftest` in both
  Python-present and Python-absent branches of `tests/CMakeLists.txt`; add
  `check_test_size` to `cmake/quality_gate_runner.py`. Add one ADDED
  requirement `Test source size is budgeted and shrink-only` with 6 scenarios
  to `quality/code-structure`.
- **Lock measured traceability growth per ADR 0093.** After archive the new
  requirement/scenarios are bound by the new test: global 1 626 / 4 507 ->
  **1 632 / 4 513 = 36.16 %**, `tier:low` 183 / 1 113 -> 189 / 1 119 =
  16.89 %, `quality/code-structure` 0 / 17 -> 6 / 23 = 26.08 %; raise the
  corresponding global floor (36.07 -> 36.16), `tier:low` floor (16.74 ->
  16.89) and per-capability floor (0.0 -> 26.08) at archive. Other floors stay
  unchanged.
- **Record and document.** Add ADR **0095** (Accepted, 2026-12-23) recording
  the measured test inventory, threshold/ceiling, gate semantics, split plan,
  rule 7.7, rejected alternatives (review-only rule, splitting only the top
  two without a gate, line-count budget in CCN, excluding tool-local tests)
  and verification. Update `docs/agents/quality-gates.md`,
  `docs/architecture.md` if needed, `CHANGELOG.md`, generated facts and
  Russian overview `.doc`, and append-only archive fact amendments.
- **No production behavior, API, header, target, threshold or floor
  lowering:** no `include/`, `src/`, `tools/` production code, examples or
  benchmarks edit; no new compiled CMake target; no test removed; no existing
  floor lowered.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `quality/code-structure`: ADDED requirement
  `Test source size is budgeted and shrink-only` covering threshold/row
  enforcement, growth, shrink-only ceilings, stale/expired rows, row-count
  ceiling and split preservation of registered tests and `@scenario`
  bindings (6 scenarios). Existing requirements and scenarios stay unchanged.

## Impact

- **Performance, latency, memory:** tooling/test-organization change only.
  Zero runtime effect (0 ns, 0 bytes), no production binary/header/API change;
  the gate is a cold Python line-count and TSV check without a compiler or
  build tree.
- **Tests/tooling:** new `cmake/test-size-budget.tsv` and
  `cmake/check_test_size.py`; new `tests/quality/test_size_gate_test.py` and
  two Python CTests in `tests/CMakeLists.txt`; split files for
  `recorder_test.cpp` and `app_suite_test.cpp` added to the existing
  `nexigen_recorder_tests` / `nexigen_app_suite_tests` executables (no new
  compiled target); `quality/scenario-map.tsv` regenerated for line shifts;
  `quality/ratchet.tsv` (global, `tier:low`) and
  `quality/traceability-risk.tsv` (`quality/code-structure`) floors raised at
  archive.
- **Specs/docs/records:** `quality/code-structure` delta;
  `docs/adr/0095-test-size-budget.md` + `docs/adr/README.md`;
  `docs/agents/architecture-rules.md` rule 7.7 and refinement log;
  `AGENTS.md` pointer; `docs/agents/quality-gates.md`; `CHANGELOG.md`;
  generated facts regions and Russian overview `.doc`; append-only
  `amendment.md` entries for changed facts.
- **Gates:** `openspec validate test-size-budget --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_test_size.py --root .` and `--report`;
  `python3 tests/quality/test_size_gate_test.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`; targeted recorder/app-suite tests; canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage
  tiers with `-j 64` because test targets and `tests/CMakeLists.txt` change.
- **Expected facts after archive:** modules 19; headers 608 (553 public + 55
  detail); `source_cpp` 253; CLI tools 20; capabilities 198; requirements
  **1 565 -> 1 566**; scenarios **4 507 -> 4 513**; ADRs **93 -> 94**;
  archived changes **378 -> 379**.
