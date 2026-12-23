# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 6db3cd34` (after
`ratchet-traceability-floors` + `coverage-debt-wave4`, ADR 0093/0094):
19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 565 requirements, 4 507 scenarios, 93 ADRs,
378 archived changes; `quality/scenario-map.tsv` 1 626 / 4 507 = 36.08 %
(floor 36.07, residual 2 881), 70 ratchet gates and 198 risk floors accepted.

Measured C++ test sources under `tests/` and `tools/*/tests/` (`.cpp`/`.hpp`):
more than 106 000 lines in `tests/`, 15 files over 1 500 lines / 40 543 lines
combined. The threshold-1 500 inventory:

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

There is no test-source size rule or gate; rule 7.2 covers headers only, and
the previous coverage wave appended behavior tests to existing monoliths.

## Goals / Non-Goals

**Goals:**

- Introduce a deterministic, build-free shrink-only test-source size budget
  with threshold 1 500 lines and an explicit `# ceiling` row cap.
- Split the two largest test files along suite seams into files <= 1 500 lines
  under the same test executables, preserving CTest names and `@scenario`
  bindings.
- Add rule 7.7 to the architecture rules (and `AGENTS.md` pointer) so new
  over-threshold test files fail mechanically; keep the rule and gate in one
  change.
- Add one ADDED requirement with 6 scenarios and a fixture self-test; lock the
  measured traceability growth per ADR 0093.

**Non-Goals:**

- No production `include/`/`src/`/`tools/`/examples/benchmarks` edit, no new
  compiled target, no test removal, assertion weakening or CTest rename, no
  floor lowering.
- No splitting of the remaining 13 over-threshold files in this change; they
  get budget rows with deadline `2027-03-31` and the target `# ceiling 0` in
  later waves.
- No line-count budget for Python/shell test scripts, `examples/`, `src/` or
  `benchmarks/`; no change to cyclomatic-complexity limits or scenario
  annotation format.

## Decisions

### D1. Shrink-only test-size registry and gate

Add `cmake/test-size-budget.tsv`:

```tsv
# file	budget	deadline	reason
# ceiling	15
tests/recorder/recorder_test.cpp	5195	2027-03-31	Split along recorder suite seams
...
```

- **Scope:** every `.cpp`/`.hpp` under `tests/` and under `tools/*/tests/`.
  The line count is the number of lines (same `splitlines()` rule as
  `check_header_size.py`); threshold is **1 500 lines**.
- **Rows:** relative POSIX path, positive integer ceiling, `YYYY-MM-DD`
  deadline, non-empty reason; no duplicate or out-of-scope paths; `# ceiling`
  row-count cap. Initial file contains all 15 over-threshold files at their
  measured ceiling; after splitting the top two in D2 their rows are removed
  and `# ceiling` becomes **13** (current-state final register), with targets
  `2027-03-31` and a plan to reach `# ceiling 0`.
- **Gate:** `cmake/check_test_size.py`, modeled on `check_header_size.py`
  (no compiler/build tree/PyYAML):
  - missing row for a scanned file > threshold fails naming file and count;
  - count > ceiling fails naming file, measured count and ceiling;
  - count < ceiling while still > threshold fails naming the stale ceiling
    (lower it in the same change);
  - count <= threshold with a row present is a stale row; deadline in the past
    is expired — both fail naming file/row and deadline;
  - registry rows > `# ceiling` fails naming row count and ceiling;
  - malformed/duplicate/out-of-scope/empty-reason rows fail with line/file
    diagnostics.
  - CLI: `--root DIR`, `--budget PATH`, `--report`, `--today YYYY-MM-DD`
    (deterministic fixtures); exit 0 clean, 1 violation, 2 usage/read error.
- **Wiring:** add `check_test_size` to `cmake/quality_gate_runner.py`
  (`GATE_NAMES`, near `check_header_size`) so `scripts/run-quality-gates.sh`
  runs it; register `nexigen_test_size_gate` (runs `cmake/check_test_size.py
  --root .`) and `nexigen_test_size_gate_selftest` (runs
  `tests/quality/test_size_gate_test.py`) in both Python branches of
  `tests/CMakeLists.txt`; no new compiled target.

### D2. Split the two largest test files along suite seams

- `tests/recorder/recorder_test.cpp` (5 195 lines) -> suite-seam files under
  `tests/recorder/` (for example storage/session, export/video, schema/codec,
  telemetry/lifecycle; exact seam names chosen from the file's existing
  `run_suite` sections), each **<= 1 500 lines**.
- `tests/exec/app_suite_test.cpp` (5 125 lines) -> suite-seam files under
  `tests/exec/` (for example manifest/policy, launch/artifacts, state-control,
  supervision/readiness), each <= 1 500 lines.
- Keep one `main` and one allocation-trap (`operator new`/`delete`) definition
  per executable; share suite declarations through a local test header under
  the same directory (kept under the threshold and covered by the scan). Add
  the new sources to the existing `nexigen_recorder_tests` and
  `nexigen_app_suite_tests` `add_executable` source lists in
  `tests/CMakeLists.txt`; **do not** add a new CTest target or rename an
  existing CTest.
- Preserve every `@scenario` annotation and its scenario heading; regenerate
  `quality/scenario-map.tsv` for shifted source line numbers only (bound row
  count unchanged pre-archive). All existing registered test names and
  assertion counts stay unchanged; clang-format and CCN <= 15 remain.
- After the split, remove the two split files' rows from
  `cmake/test-size-budget.tsv` and set `# ceiling 13`.

### D3. Rule 7.7 — prevent recurrence

Add rule **7.7** to the section 7 table in
`docs/agents/architecture-rules.md`:

> A test source file (`.cpp`/`.hpp` under `tests/` or `tools/*/tests/`) over
> **1 500 lines** needs a row in `cmake/test-size-budget.tsv` with a ceiling,
> deadline and reason. New over-threshold files fail
> `cmake/check_test_size.py`; listed rows are shrink-only and must be split
> along suite seams into files at or below 1 500 lines, preserving registered
> CTest names and `@scenario` bindings. A row becomes stale when the file
> falls to 1 500 lines or below, and expires at its deadline.

Mark it `[now]` (`cmake/check_test_size.py`) in the rule table and add the
dated refinement-log entry for `test-size-budget` / ADR 0095. Add a pointer
bullet under `## Architecture` in `AGENTS.md` so an agent adding tests sees
the rule before editing. This is intentionally a normative rule plus a
mechanical gate, matching rule 7.2 for headers: a new 5 000-line test file
cannot pass review by convention alone.

### D4. Spec delta, tests and traceability lock

- Add one ADDED requirement `Test source size is budgeted and shrink-only`
  (body under 500 characters) with 6 scenarios under
  `quality/code-structure`: threshold row requirement, growth above budget,
  shrink-without-lowering, stale/expired row, new row above ceiling, and split
  preservation of registered tests and scenario bindings. Requirement count
  rises 1 565 -> **1 566**; scenarios rise 4 507 -> **4 513** (+6) at archive.
- Add `tests/quality/test_size_gate_test.py` (fixture trees only, never
  mutating the repository) with one `# @scenario
  quality/code-structure#<heading>` annotation beside each assertion; fixtures
  invoke `cmake/check_test_size.py` on temporary `tests/`/`tools/*/tests/`
  trees and `cmake/test-size-budget.tsv` copies. Include positive fixtures
  (file exactly 1 500 lines, valid listed file at ceiling, exact `# ceiling`)
  and negative fixtures for each failure mode; include a split-preservation
  check via `gen_scenario_map.py --root fixture --check` or equivalent fixture
  assertion that registered CTest names/annotations stay valid.
- Per ADR 0093, lock the measured traceability growth at archive: bind the 6
  new scenarios in the new test, regenerate the map to **1 632 / 4 513 =
  36.16 %** (measured 36.1622 %, floor **36.16**, residual 2 881), raise
  `quality/ratchet.tsv` global floor 36.07 -> **36.16** and `tier:low` floor
  16.74 -> **16.89** (floor-only targets equal floors; other module/tier rows
  unchanged), and raise `quality/traceability-risk.tsv` floor
  `quality/code-structure` 0.0 -> **26.08** (6 / 23 scenarios). Keep ADR
  references consistent with ADR 0093 policy.

### D5. ADR, docs and archive closeout

- Add `docs/adr/0095-test-size-budget.md` (Accepted, 2026-12-23, after ADR
  0094) with the measured test inventory, threshold/ceiling, gate semantics,
  split plan, rule 7.7, traceability floor lock, rejected alternatives
  (review-only rule, split-only without a gate, raising a generic line-count
  limit, excluding tool-local tests, CCN-only response) and verification.
  Add its row to `docs/adr/README.md`.
- Update `docs/agents/architecture-rules.md` (rule 7.7 + refinement log),
  `AGENTS.md` Architecture bullet, `docs/agents/quality-gates.md` gate table
  and test-size gate section, `docs/architecture.md` if current-state counts
  change, `CHANGELOG.md`, generated facts regions
  (`check_architecture_docs.py --root . --write` twice), Russian overview
  `.doc`, and append-only `amendment.md` entries for changed facts
  (`requirements: 1566`, `scenarios: 4513`, `adrs: 94`,
  `archived_changes: 379`, plus earlier corrections if still required).
- Archive closeout order: pre-archive static gates and tests pass with
  4 507 scenarios / floor 36.07 and new annotations provisional; add ADR 0095
  (rebase `expected-facts.tsv` `before` `adrs` 93 -> 94 if added before
  archive), archive the change, regenerate `quality/scenario-map.tsv` in write
  mode to 1 632 rows, apply the D4 floor raises, refresh facts twice and
  verify: 19 modules, 608 headers (553 + 55), `source_cpp` 253, CLI tools 20,
  capabilities 198, requirements 1 565 -> 1 566, scenarios 4 507 -> 4 513,
  ADRs 93 -> 94, archived changes 378 -> 379. While active,
  `expected-facts.tsv` `before` equals computed facts.
