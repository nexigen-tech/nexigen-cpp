# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 76959815` (after
`test-size-budget`, ADR 0095): 19 modules, 608 headers (553 public + 55
detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 566 requirements,
4 513 scenarios, 94 ADRs, 379 archived changes; `quality/scenario-map.tsv`
holds 1 632 / 4 513 = 36.16 % (floor 36.16, residual 2 881), 70 ratchet gates
and 198 risk floors. `cmake/test-size-budget.tsv` has 13 rows and
`# ceiling 13`; the four largest remaining files are:

| File | Lines | Existing executable |
|---|---:|---|
| `tests/chrono/time_base_test.cpp` | 3 581 | `nexigen_chrono_time_base_tests` |
| `tests/core/core_test.cpp` | 3 460 | `nexigen_core_tests` |
| `tests/chrono/chrono_test.cpp` | 2 847 | `nexigen_chrono_tests` |
| `tests/metrics/metric_provider_test.cpp` | 2 681 | `nexigen_metrics_tests` |

`quality/ratchet.tsv` `tier:low` floor is 16.89 while the current
`quality/scenario-map.tsv` measures 17.19 % (187 / 1 117 became
193 / 1 123 after `test-size-budget`; truncated 17.18). The other traceability
floors already equal their truncated measured values.

## Goals / Non-Goals

**Goals:**

- Split the four largest remaining test files along their existing suite
  seams into files of at most 1 500 lines, preserving CTest names, scenario
  annotations, `main` and allocation-trap ownership.
- Lower `cmake/test-size-budget.tsv` from 13 rows / `# ceiling 13` to
  **9 rows / `# ceiling 9`**.
- Raise `tier:low` floor 16.89 -> **17.18** and record the correction in ADR
  0096; keep all other floors unchanged.

**Non-Goals:**

- No production `include/`/`src/`/`tools/`/examples/benchmarks` edit, no new
  compiled target or CTest name, no test removal, assertion weakening or
  threshold/floor lowering.
- No split of the remaining nine budget files in this change (they keep their
  existing ceilings and `2027-03-31` deadlines).
- No spec delta (`skip_specs: true`): the test-size requirement and risk-tier
  policy already cover this change; scenario counts and requirements stay
  unchanged.
- No change to the test-size threshold (1 500) or scanner scope.

## Decisions

### D1. Split plan per file (suite seams, one `main`/trap)

- `tests/chrono/time_base_test.cpp` -> 3 files under `tests/chrono/` grouped
  by existing sections: vocabulary/layout/seqlock/segment/daemon-config,
  host-domain/estimator, and client/contracts; each <= 1 500 lines. Keep one
  `main` and the `run_suite` harness in one TU; share declarations via
  `time_base_test_support.hpp`.
- `tests/core/core_test.cpp` -> 3 files under `tests/core/` grouped by
  result/SPSC/JSON/settings/worker/related seams; keep the single allocation
  trap (`operator new`/`delete`), `main` and harness in one TU; share
  declarations via `core_test_support.hpp`.
- `tests/chrono/chrono_test.cpp` -> 3 files under `tests/chrono/` grouped by
  timestamp/format/domain/maps/JSON/snapshot/sinks and
  provider/worker/affinity/related seams; keep the single allocation trap,
  `main` and harness in one TU; share declarations via
  `chrono_test_support.hpp`.
- `tests/metrics/metric_provider_test.cpp` -> 2-3 files under `tests/metrics/`
  grouped by capacity/config/change-detection/races and provider/worker/
  nested-sink-settings seams; `nexigen_metrics_tests` already has a separate
  `metrics/main.cpp` and link target, so add the new files to its existing
  `add_executable` list without changing the executable or test name.
- Every split file stays <= 1 500 lines; no new `.cpp`/`.hpp` file may exceed
  the threshold. Update the existing `add_executable` source lists in
  `tests/CMakeLists.txt`; no new compiled target and no CTest rename.
- Preserve every `@scenario` annotation and scenario heading; regenerate
  `quality/scenario-map.tsv` for shifted source line numbers only (row and
  bound counts remain 1 632 / 4 513 = 36.16 %).
- Verify targeted executables run in Debug and COM/COM-free configurations
  where applicable, CCN <= 15, `clang-format`, and all registered test cases
  keep executing. Renderer/harness changes are test-only.

### D2. Lower the test-size registry

Remove rows for the four split files from `cmake/test-size-budget.tsv` and set
`# ceiling 9`; keep the other nine rows byte-identical
(`tests/chrono/...` remaining files, `metric_provider` removed, etc.). Run
`python3 cmake/check_test_size.py --root . --report` and verify 9 rows, no
file > 1 500 lines outside the registry, and every new split file <= 1 500.

### D3. `tier:low` floor correction and records

In archive closeout update `quality/ratchet.tsv` `traceability.scenario`
scope `tier:low` floor (and its floor-only target) from 16.89 to **17.18**,
using ADR `0096-test-suites-wave2.md` (the ADR mentions `traceability.scenario`
so `check_ratchet.py` accepts the row); leave every other ratchet row
byte-identical, keeping 70 gates and 198 risk floors. Add ADR 0096
(Accepted, 2026-12-23) recording the inventory, split seams, `# ceiling
13 -> 9`, low floor correction, rejected alternatives (defer to deadline,
raise threshold, split only two files, merge executables, add a new test
target) and verification; update `docs/agents/architecture-rules.md`
refinement log, `docs/agents/quality-gates.md` test-size section/current
state, `docs/architecture.md` current traceability values, `CHANGELOG.md`,
generated facts (`check_architecture_docs.py --root . --write` twice),
Russian overview `.doc`, and append-only `amendment.md` entries. There is no
spec delta; `expected-facts.tsv` keeps requirements 1 566 and scenarios 4 513,
ADRs 94 -> 95 and archived changes 379 -> 380. While active, `before` must
equal computed facts; if ADR 0096 is added before archive, rebase `before`
`adrs` 94 -> 95 (after stays 95).
