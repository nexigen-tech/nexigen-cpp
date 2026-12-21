# Proposal

## Why

After `scenario-traceability-wave3` is archived, the tree is green and the
remaining active static-analysis debt is the clang-tidy baseline:
**143 rows / 450 findings**, all expiring `2027-03-31`. The baseline is
counted, pinned and shrink-only (ADR 0041), but it still contains five
high-signal families that account for **203 findings (45.1 %)**:

| Family | Area | Rows | Findings |
|---|---|---:|---:|
| `bugprone-unchecked-optional-access` | production `include/` + `src/` | 22 | 68 |
| `bugprone-implicit-widening-of-multiplication-result` | production `include/` + `src/` | 6 | 6 |
| `clang-analyzer-optin.core.EnumCastOutOfRange` | tests | 24 | 66 |
| `clang-analyzer-cplusplus.NewDeleteLeaks` | `tests/app/` | 5 | 45 |
| `clang-analyzer-unix.StdCLibraryFunctions` | 1 `include/` + 4 tests | 5 | 18 |
| **Total** | | **62** | **203** |

The production slice fixes unchecked `std::optional` access and implicit
widening before multiplication in library code. The analyzer slice removes
out-of-range enum casts, test leaks and standard-library misuse. Fixing these
families gives a bounded, high-value reduction instead of a noisy baseline
count change.

Baseline on clean `HEAD` (2026-12-21, after archived
`scenario-traceability-wave3`): 19 modules, 620 headers (567 public + 53
detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525
requirements, 4 351 scenarios, **68 ADRs**, **351 archived changes**; no active
changes. `quality/scenario-map.tsv` has 771 data rows / 17.72 % and
`quality/ratchet.tsv` has 63 gates.

Target baseline: **81 rows / 247 findings** (450 − 203), leaving 81 unselected
rows / 247 findings unchanged.

## What Changes

- **Fix production `bugprone-unchecked-optional-access` (22 rows / 68
  findings)** in `include/nexigen/**` and `src/**`: check the optional before
  dereference or use `value_or`/early return; preserve public API, documented
  behavior, allocation/latency contracts and hot-path shape. Files:
  `include/nexigen/app/detail/telemetry_core_impl.hpp`,
  `include/nexigen/com/e2e/{e2e_server,e2e_subscriber}.hpp`,
  `include/nexigen/com/event/{event_consumer,event_consumer_set}.hpp`,
  `include/nexigen/com/pubsub/client.hpp`,
  `include/nexigen/recorder/video_drain.hpp`,
  `include/nexigen/runtime/worker_thread.hpp`,
  `include/nexigen/sm/recovery_handler.hpp`,
  `include/nexigen/synchro/detail/{sync_consumer_impl,sync_generator_impl}.hpp`,
  `src/app/{settings_bootstrap,telemetry_core}.cpp`,
  `src/canopen/decode/{canopen_decoder,canopen_registry}.cpp`,
  `src/canopen/monitor.cpp`,
  `src/exec/control/{control_host_com,execution_time_monitor,recovery_handler}.cpp`,
  `src/exec/state/state_client.cpp`,
  `src/hw/can/com/virtual_can_driver.cpp`, `src/sm/update_coordinator.cpp`.
- **Fix production `bugprone-implicit-widening-of-multiplication-result`
  (6 rows / 6 findings)** in
  `include/nexigen/canopen/eds_limits.hpp`,
  `include/nexigen/logging/iceoryx2_logger.hpp`,
  `include/nexigen/metrics/metric_provider.hpp`,
  `include/nexigen/recorder/wire_types.hpp`,
  `include/nexigen/runtime/worker_thread.hpp`,
  `include/nexigen/tracing/tracer_provider.hpp`: make the widening explicit
  or cast an operand before multiplication; preserve intended arithmetic and
  overflow semantics.
- **Fix `clang-analyzer-optin.core.EnumCastOutOfRange` (24 rows / 66
  findings)** in the affected tests (`tests/canopen`, `tests/chrono`,
  `tests/com`, `tests/core`, `tests/diagnostics`, `tests/exec`, `tests/hub`,
  `tests/logging`, `tests/metrics`, `tests/phm`, `tests/recorder`, `tests/sm`,
  `tests/synchro`, `tests/tracing`): avoid forming out-of-range enum values
  while preserving negative-path assertions and test intent.
- **Fix `clang-analyzer-cplusplus.NewDeleteLeaks` (5 rows / 45 findings)** in
  `tests/app/{command_line,self_metrics,telemetry_core,telemetry_layout,time_base_e2e}_test.cpp`:
  use RAII/`std::unique_ptr`/stack ownership so no test allocation leaks.
- **Fix `clang-analyzer-unix.StdCLibraryFunctions` (5 rows / 18 findings)** in
  `include/nexigen/core/sink_io.hpp`, `tests/app/app_runtime_test.cpp`,
  `tests/core/core_test.cpp`, `tests/hub/http_server_test.cpp`,
  `tests/logging/console_logger_test.cpp`: handle return values/short reads
  with the correct standard API and preserve behavior.
- **Shrink the baseline only through the pinned analyzer**:
  `clang-tidy==19.1.0.1` (`cmake/tidy-toolchain.txt`) on a fresh
  `build-tidy`, `python3 cmake/check_tidy.py --build-dir build-tidy --scope all
  --clang-tidy .venv-tidy/bin/clang-tidy --write-baseline`; target
  **81 rows / 247 findings**. Never add `NOLINT`/suppressions, never change
  checks, scope, pin, deadline, exclusions or thresholds. If a selected
  finding is a confirmed false positive, keep its row and record the site and
  rationale; never grow the baseline.
- **Sync documentation**: `docs/agents/quality-gates.md` tidy section,
  `quality/traceability.tsv` `quality/tidy-baseline` note,
  `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc`), `docs/project-overview.md`,
  `docs/project-brief.md` and `CHANGELOG.md` where tidy counts appear. No new
  ADR and no spec delta: ADR 0041 policy, deadline and gate behavior are
  unchanged and documented behavior/public API do not change.

## Capabilities

### Modified Capabilities

None. Internal safety/analyzer fixes preserve documented behavior and public
API; no OpenSpec requirement or scenario text changes, so `.openspec.yaml`
sets `skip_specs: true`.

## Impact

- **Code:** 17 headers under `include/nexigen/`, 11 `.cpp` files under
  `src/`, 32 test files under `tests/` (60 files total; production fixes in
  28 rows / 74 findings, analyzer fixes in 34 rows / 129 findings).
- **Quality metadata:** `cmake/tidy-baseline.tsv` only; no changes to
  `cmake/check_tidy.py`, `cmake/tidy-toolchain.txt`, `.clang-tidy`,
  `quality/scenario-map.tsv`, `quality/ratchet.tsv`, coverage exclusions,
  compile budgets or test-cycle budgets.
- **Docs:** `docs/agents/quality-gates.md`, `quality/traceability.tsv`,
  `docs/project-overview-rus.md` + `.doc`, affected active overview/brief
  prose and `CHANGELOG.md`.
- **Gates:** `openspec validate tidy-critical-burndown --strict`;
  `python3 cmake/check_tidy.py --self-test`;
  `tests/quality/tidy_gate_test.py`; pinned `scripts/validate.sh --tier tidy
  --j 64`; `gen_scenario_map.py --self-test` / `--root . --check` (771
  bindings, 17.72 %, 63 ratchet gates); `check_ratchet.py`;
  `check_traceability.py`; `check_architecture_docs.py --root .`;
  `check_docs_links.py`; `check_vocabulary.py`; `check_complexity.py
  --threshold 15`; `scripts/run-quality-gates.sh`; affected unit suites in
  COM and COM-free builds; sequential coverage tiers and sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19, headers 620 (567 public + 53
  detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 525, scenarios 4 351, ADRs **68** unchanged; archived changes
  **351 → 352**.
