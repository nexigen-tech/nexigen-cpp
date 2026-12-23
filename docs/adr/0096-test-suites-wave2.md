# ADR 0096: Test suites wave 2 — split the next four suites and close the `tier:low` floor gap

- **Status:** Accepted
- **Date:** 2026-12-23
- **Change:** `split-test-suites-wave2`
- **Decision:** Continue the shrink-only test-source wave started by ADR 0095:
  split the next four over-threshold suites (`tests/chrono/time_base_test.cpp`
  3 581 lines, `tests/core/core_test.cpp` 3 460, `tests/chrono/chrono_test.cpp`
  2 847, `tests/metrics/metric_provider_test.cpp` 2 681) along their existing
  suite seams into files at or below 1 500 lines with local support headers,
  preserving one `main`/allocation trap per executable, every CTest name and
  every `@scenario` binding. Lower `cmake/test-size-budget.tsv` from
  **13 rows / `# ceiling 13`** to **9 rows / `# ceiling 9`** and raise the
  measured `traceability.scenario` scope `tier:low` floor from 16.89 to
  **17.18** (measured 17.19 %, 193 / 1 123) with `target = floor`, date `-`
  and this ADR. No production code, header, target, threshold/floor lowering,
  test removal or spec delta (`skip_specs: true`).
- **Gates:** `openspec validate split-test-suites-wave2 --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/check_test_size.py --root . --report` (9 rows),
  `python3 tests/quality/test_size_gate_test.py`,
  `python3 cmake/check_ratchet.py --root .` and `--self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`,
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/report_test_cycle.py --self-test`,
  `scripts/run-quality-gates.sh`, targeted `nexigen_chrono_time_base_tests`,
  `nexigen_core_tests`, `nexigen_chrono_tests`, `nexigen_metrics_tests`,
  both coverage tiers with `-j 64`, and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Context

Baseline on clean `HEAD 76959815` (after `test-size-budget`, ADR 0095):
19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 566 requirements, 4 513 scenarios, 94 ADRs,
379 archived changes; `quality/scenario-map.tsv` 1 632 / 4 513 = 36.16 %
(global floor 36.16, residual 2 881), 70 ratchet gates and 198 risk floors;
`cmake/test-size-budget.tsv` 13 rows / `# ceiling 13` (deadline `2027-03-31`).

The four largest remaining test files accounted for 12 569 lines:

```text
3581 tests/chrono/time_base_test.cpp
3460 tests/core/core_test.cpp
2847 tests/chrono/chrono_test.cpp
2681 tests/metrics/metric_provider_test.cpp
```

The measured `traceability.scenario` `tier:low` share after the previous change
is 193 / 1 123 = 17.19 % (truncated 17.18), while the recorded floor was still
16.89, leaving 0.29 pp of measured growth unlocked.

## Decision

### Split seams

- `tests/chrono/time_base_test.cpp` → `time_base_test.cpp` (harness, `main`,
  vocabularies/layout/serialization/seqlock/segment/daemon-config/host-domain/
  estimator), `time_base_client_test.cpp` (client/probe/publisher/step/sync/
  hardware/history/clock) and `time_base_contract_test.cpp`
  (device/Kalman/adjtimex/daemon/contract/holdover/allocation/enum/multi-domain/
  post-hoc/required-failure/diagnostics), sharing `time_base_test_support.hpp`.
- `tests/core/core_test.cpp` → `core_test.cpp` (harness, `main`, result/SPSC/
  JSON/settings), `core_runtime_test.cpp` (ShardPool/sink_pack/sink_io/
  affinity) and `core_contract_test.cpp` (threading/contracts/wave1), sharing
  `core_test_support.hpp`; the single `operator new`/`delete` allocation-trap
  definition stays in `core_test.cpp`.
- `tests/chrono/chrono_test.cpp` → `chrono_test.cpp` (timestamp/format/domain/
  maps/JSON/snapshot/sinks), `chrono_provider_test.cpp` (provider/worker/
  affinity/settings/time-sync) and `chrono_wave1_test.cpp` (mutation-wave1),
  sharing `chrono_test_support.hpp`; the single allocation trap stays in
  `chrono_test.cpp`.
- `tests/metrics/metric_provider_test.cpp` → `metric_provider_test.cpp`
  (capacity/config/change-detection/races/settings),
  `metric_provider_harvester_test.cpp` (harvester/lifecycle/diagnostics/error
  paths) and `metric_provider_wave3_test.cpp` (wave-3 contract), sharing
  `metric_provider_test_support.hpp`; `metrics/main.cpp` remains the single
  `main`.

Each new source is added to the existing executable source list in
`tests/CMakeLists.txt`; no compiled target or CTest name is added. All split
files are ≤ 1 500 lines and all CTest suites, suite orders, assertion counts
and `@scenario` annotations are preserved.

### Registry and floor

`cmake/test-size-budget.tsv` removes the four rows and sets `# ceiling 9`;
the remaining nine rows and their `2027-03-31` deadlines stay byte-identical.
`quality/ratchet.tsv` `traceability.scenario` scope `tier:low` moves floor and
floor-only target 16.89 → **17.18** with ADR `0096-test-suites-wave2.md`; all
other ratchet rows, the 70 gates and 198 risk floors stay unchanged. The
scenario map remains 1 632 / 4 513 = 36.16 % with only source line shifts.

## Rejected Alternatives

- **Defer the splits to the 2027-03-31 deadline.** The four files dominate
  targeted builds and review now; paying the split while the seams are fresh
  also lowers `# ceiling` from 13 to 9 and reduces the future cliff.
- **Raise the 1 500-line threshold.** The threshold is the reviewability rule
  from ADR 0095; raising it would hide the same monoliths and break the
  shrink-only direction.
- **Split only two of the four files.** Doing four keeps the wave proportional
  to the remaining largest files and makes a single registry lowering.
- **Merge the four test executables into one.** A shared binary would couple
  unrelated module builds, lengthen rebuilds and change CTest ownership; the
  existing executables and names stay intact.
- **Add a new compiled test target for the new files.** No new target is
  justified by a file split; the new translation units belong to the existing
  targets and preserve their CTest entries.

## Verification

- `python3 cmake/check_test_size.py --root . --report` accepts 9 budget rows;
  all split files are ≤ 1 500 lines, and no unlisted file exceeds the threshold.
- Targeted `nexigen_chrono_time_base_tests` (1 198 checks),
  `nexigen_core_tests` (1 705 checks), `nexigen_chrono_tests` (1 934 checks)
  and `nexigen_metrics_tests` run with zero failures and the same registered
  suites/assertions (the metrics race loop's dynamic check count varies with
  thread scheduling as before).
- `quality/scenario-map.tsv` regenerates to 1 632 bound scenarios = 36.16 %
  (70 gates, `tier:low` measured 17.19 %, `quality/code-structure` 26.08 %);
  after closeout `check_ratchet.py` accepts 70 gates and 198 risk floors with
  the `tier:low` floor at 17.18.
- `clang-format` is clean; `check_complexity.py --threshold 15`,
  `check_traceability.py`, architecture-docs/docs-links/vocabulary gates and
  `scripts/run-quality-gates.sh` pass.
- Both coverage tiers, the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64`, strict OpenSpec validations and archived
  change-facts checks pass; final facts are 19 modules, 608 headers (553 public
  + 55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 566 requirements, 4 513 scenarios, **95 ADRs** and **380 archived
  changes**.
