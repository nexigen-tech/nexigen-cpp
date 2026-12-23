# Proposal

## Why

`test-size-budget` introduced the shrink-only test-source budget (threshold
1 500 lines, `cmake/test-size-budget.tsv`) and split the two largest files,
leaving **13 budget rows / `# ceiling 13`** with a common deadline
`2027-03-31`. The next four files are still large enough to dominate targeted
builds and review and account for 12 569 lines:

| Test file | Lines |
|---|---:|
| `tests/chrono/time_base_test.cpp` | 3 581 |
| `tests/core/core_test.cpp` | 3 460 |
| `tests/chrono/chrono_test.cpp` | 2 847 |
| `tests/metrics/metric_provider_test.cpp` | 2 681 |

Doing the next split wave now (instead of at the deadline) lowers `# ceiling`
from 13 to **9**, reduces the future deadline cliff, and keeps the suite-seam
structure established by the first wave.

One small ratchet correction rides along: `tier:low` floor is **16.89** while
the measured share after the previous change is **17.19** (truncated 17.18),
so the last 0.29 pp of measured growth is not yet locked. Raise it to 17.18 in
the same archive closeout.

This is a test-only refactor plus ratchet floor correction: no production
code, API, header, target, threshold/floor lowering or test removal, and no
spec delta (`skip_specs: true`).

Baseline on clean `HEAD 76959815` (after `test-size-budget`, ADR 0095):
19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 566 requirements, 4 513 scenarios, 94 ADRs,
379 archived changes; `quality/scenario-map.tsv` 1 632 / 4 513 = 36.16 %
(global floor 36.16, residual 2 881), 70 ratchet gates + 198 risk floors;
`cmake/test-size-budget.tsv` 13 rows / `# ceiling 13`.

## What Changes

- **Split the next four test files along existing suite seams** into files of
  at most 1 500 lines under the same test directories, added to the same
  existing test executables/source lists in `tests/CMakeLists.txt`:
  - `tests/chrono/time_base_test.cpp` (`nexigen_chrono_time_base_tests`);
  - `tests/core/core_test.cpp` (`nexigen_core_tests`);
  - `tests/chrono/chrono_test.cpp` (`nexigen_chrono_tests`);
  - `tests/metrics/metric_provider_test.cpp` (`nexigen_metrics_tests`).
  Preserve every registered CTest name, all `@scenario` annotations, one
  `main` and one allocation-trap definition per executable; add local
  test-support headers only where needed (kept under 1 500 lines and covered
  by the test-size scan).
- **Lower the test-size registry after the split.** Remove the four split
  files' rows from `cmake/test-size-budget.tsv` and set `# ceiling 9`; keep
  the remaining nine rows with their existing ceilings and `2027-03-31`
  deadlines.
- **Close the `tier:low` floor gap.** In the archive closeout raise
  `quality/ratchet.tsv` `traceability.scenario` scope `tier:low` from 16.89 to
  **17.18** (measured 17.19 %; floor-only `target = floor`, date `-`, ADR
  `0096-test-suites-wave2.md`), and leave all other floors unchanged. No new
  scenarios/requirements: scenario map stays 1 632 / 4 513 = 36.16 % after
  regenerating for shifted source line numbers only.
- **Record and document.** Add ADR **0096** (Accepted, 2026-12-23) recording
  the four-file inventory, seam plan, `# ceiling 13 -> 9`, `tier:low` floor
  correction, rejected alternatives (deferring to the deadline, raising the
  1 500 threshold, splitting only two files, merging test executables) and
  verification; update `docs/agents/architecture-rules.md` refinement log,
  `docs/agents/quality-gates.md`, `docs/architecture.md` current values,
  `CHANGELOG.md`, generated facts and Russian overview `.doc`, and append-only
  `amendment.md` entries. No spec delta (`skip_specs: true`).
- **No production behavior, API, header or test-removal change:** no
  `include/`, `src/`, `tools/` production code, examples or benchmarks edit;
  no new compiled CMake target; no test name removed or assertion weakened;
  no existing floor lowered.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

None. Test organization, shrink-only test-size registry and one measured
ratchet floor only; `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Performance, latency, memory:** none for production; cold test-build and
  test-run organization only. Test executables, test counts and assertions are
  unchanged; per-file compile units are smaller.
- **Tests/tooling:** split sources for the four files; `tests/CMakeLists.txt`
  source lists (no new target/CTest name); `cmake/test-size-budget.tsv` 13 ->
  9 rows / `# ceiling 9`; regenerated `quality/scenario-map.tsv` (line shifts
  only); `quality/ratchet.tsv` `tier:low` floor 16.89 -> 17.18.
- **Specs/docs/records:** no spec delta (`skip_specs: true`); ADR 0096 +
  `docs/adr/README.md`; `docs/agents/architecture-rules.md` refinement log;
  `docs/agents/quality-gates.md`; `docs/architecture.md`; `CHANGELOG.md`;
  generated facts regions and Russian overview `.doc`; append-only
  `amendment.md` entries.
- **Gates:** `openspec validate split-test-suites-wave2 --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_test_size.py --root . --report` (9 rows);
  `python3 cmake/check_ratchet.py --root .` and `--self-test` (70 gates + 198
  risk floors);
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`
  (1 632 / 4 513 = 36.16 %, 70 gates, read-only);
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`; targeted `nexigen_chrono_time_base_tests`,
  `nexigen_core_tests`, `nexigen_chrono_tests`, `nexigen_metrics_tests`;
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64` and both
  coverage tiers with `-j 64`.
- **Expected facts after archive:** modules 19; headers 608 (553 public + 55
  detail); `source_cpp` 253; CLI tools 20; capabilities 198; requirements
  **1 566 (unchanged)**; scenarios **4 513 (unchanged)**; ADRs **94 -> 95**;
  archived changes **379 -> 380**.
