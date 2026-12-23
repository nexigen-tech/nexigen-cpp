# Tasks

Test organization, test-size registry, one measured ratchet floor and records
only: no production `include/`/`src/`/`tools/` code, examples or benchmarks
edit, no new compiled CMake target, no test/CTest rename or removal, no
assertion weakening, no threshold or floor lowering, no spec delta
(`skip_specs: true`). Heavy builds/tests/coverage/matrix must run sequentially
with `-j 64`; never run heavy jobs concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 76959815` (after `test-size-budget`,
  ADR 0095): 19 modules, 608 headers (553 public + 55 detail), 253 `src/`
  `.cpp`, 20 CLI tools, 198 capabilities, 1 566 requirements, 4 513 scenarios,
  94 ADRs, 379 archived changes; `quality/scenario-map.tsv` 1 632 / 4 513 =
  36.16 % (floor 36.16, residual 2 881), 70 ratchet gates + 198 risk floors;
  `cmake/test-size-budget.tsv` 13 rows / `# ceiling 13`; no other active
  changes; report dirty/untracked files if they overlap and stop.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/split-test-suites-wave2` passes.
  Record the four target files/line counts (`time_base_test.cpp` 3 581,
  `core_test.cpp` 3 460, `chrono_test.cpp` 2 847,
  `metric_provider_test.cpp` 2 681) and existing executables/source lists for
  ADR 0096.

## 1. Split the four test files

- [x] 1.1 Split `tests/chrono/time_base_test.cpp` along its existing suite
  seams into files under `tests/chrono/`, each <= 1 500 lines, added to
  existing `nexigen_chrono_time_base_tests` in `tests/CMakeLists.txt`; keep one
  `main`/`run_suite` harness and share declarations via a local
  `time_base_test_support.hpp` if needed. Preserve all registered test cases
  and `@scenario` annotations.
- [x] 1.2 Split `tests/core/core_test.cpp` along its existing suite seams into
  files under `tests/core/`, each <= 1 500 lines, added to existing
  `nexigen_core_tests`; keep one `main`, harness and the single
  `operator new`/`delete` allocation-trap definition; share declarations via
  `core_test_support.hpp`. Preserve all registered test cases and `@scenario`
  annotations.
- [x] 1.3 Split `tests/chrono/chrono_test.cpp` along its existing suite seams
  into files under `tests/chrono/`, each <= 1 500 lines, added to existing
  `nexigen_chrono_tests`; keep one `main`, harness and the single
  `operator new`/`delete` allocation-trap definition; share declarations via
  `chrono_test_support.hpp`. Preserve all registered test cases and
  `@scenario` annotations.
- [x] 1.4 Split `tests/metrics/metric_provider_test.cpp` along its existing
  suite seams into files under `tests/metrics/`, each <= 1 500 lines, added to
  the existing `nexigen_metrics_tests` source list (keep `metrics/main.cpp` as
  the single `main`); share declarations locally if needed. Preserve all
  registered test cases and `@scenario` annotations.
- [x] 1.5 Remove the four split files' rows from `cmake/test-size-budget.tsv`
  and lower `# ceiling` from 13 to **9**; keep the remaining nine rows
  byte-identical. Run `python3 cmake/check_test_size.py --root . --report`:
  9 budget rows, every split file <= 1 500 lines, no unlisted over-threshold
  file. Regenerate `quality/scenario-map.tsv` in write mode for shifted line
  numbers only; verify row/bound counts stay 1 632 / 4 513 = 36.16 % and all
  scenario bindings remain valid. Run `clang-format -i` on changed C++ files
  and verify CCN <= 15.

## 2. Verification of split behavior

- [x] 2.1 Run targeted existing test executables
  `nexigen_chrono_time_base_tests`, `nexigen_core_tests`,
  `nexigen_chrono_tests`, `nexigen_metrics_tests` in Debug and COM/COM-free
  configurations where applicable; confirm identical set of registered test
  cases and zero failures, and compare assertion counts before/after (not
  lower). Run `python3 cmake/check_test_size.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`, and
  `scripts/run-quality-gates.sh` after the split.

## 3. ADR, docs, ratchet and archive closeout

- [x] 3.1 Add `docs/adr/0096-test-suites-wave2.md` (Accepted, 2026-12-23)
  recording the four-file inventory, seam split, `# ceiling 13 -> 9`,
  `tier:low` floor correction 16.89 -> 17.18 (the ADR must mention
  `traceability.scenario`), rejected alternatives (defer to deadline, raise
  threshold, split only two files, merge executables, add a new test target)
  and verification. Add its row to `docs/adr/README.md`. If added before
  archive, rebase `expected-facts.tsv` `before` `adrs` 94 -> 95 (after stays
  95).
- [x] 3.2 Update `docs/agents/architecture-rules.md` refinement log with the
  `split-test-suites-wave2` entry; update `docs/agents/quality-gates.md`
  test-size section/current rows (13 -> 9 / `# ceiling 9`) and traceability
  current values (`tier:low` floor 17.18, measured 17.19); update
  `docs/architecture.md` current traceability values, active counts in
  `docs/project-brief.md` / `docs/project-overview.md` /
  `docs/project-overview-rus.md` + regenerate `docs/project-overview-rus.doc`,
  and add an Unreleased `CHANGELOG.md` entry.
- [x] 3.3 Archive closeout: run `graphify update .`; archive the change
  (`skip_specs: true`); regenerate `quality/scenario-map.tsv` in write mode
  (line shifts only, 1 632 / 4 513 = 36.16 %); raise `quality/ratchet.tsv`
  `traceability.scenario` scope `tier:low` floor and floor-only target 16.89
  -> **17.18** with ADR `0096-test-suites-wave2.md`; keep all other ratchet
  rows byte-identical (70 gates, 198 risk floors). Refresh generated facts
  with `python3 cmake/check_architecture_docs.py --root . --write` twice
  (second clean); verify facts: 19 modules, 608 headers (553 public + 55
  detail), `source_cpp` 253, CLI tools 20, capabilities 198, requirements
  1 566, scenarios 4 513, ADRs 94 -> 95, archived changes 379 -> 380; verify
  `docs/adr/README.md` lists all 95 ADRs and `openspec list` is empty.
- [x] 3.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`adrs: 95`, `archived_changes: 380`, plus
  any earlier corrections still required) with exact `amendment.md` references
  where missing; re-verify.

## 4. Verification and full matrix

- [x] 4.1 Run pre-archive static checks sequentially:
  `openspec validate split-test-suites-wave2 --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/check_test_size.py --root . --report` (9 rows);
  `python3 tests/quality/test_size_gate_test.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`.
- [x] 4.2 Because test sources and `tests/CMakeLists.txt` change, run
  `scripts/validate.sh --tier ci --j 64` (or documented canonical tiers with
  `-j 64`), targeted `nexigen_chrono_time_base_tests`, `nexigen_core_tests`,
  `nexigen_chrono_tests`, `nexigen_metrics_tests`, both coverage tiers with
  `-j 64`, and canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 4.3 After archive closeout re-run
  `python3 cmake/check_ratchet.py --root .` (70 gates + 198 risk floors),
  `python3 cmake/gen_scenario_map.py --root . --check` (1 632 / 4 513 =
  36.16 %, floor 36.16, 70 gates, read-only pass),
  `python3 cmake/check_test_size.py --root .` (9 rows), and
  `scripts/run-quality-gates.sh`; confirm clean `git status` after commit (or
  report uncommitted if no commit was requested).
