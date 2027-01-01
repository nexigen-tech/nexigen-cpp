# ADR 0145: Decompose the second tier of tool translation units

- **Status:** Accepted
- **Date:** 2027-01-01
- **Deciders:** nexigen-cpp maintainers
- **Change:** `decompose-tool-monoliths-wave2`
- **Related:** ADR 0041, ADR 0049, ADR 0080, ADR 0102, ADR 0106, ADR 0122, ADR 0138, ADR 0143, ADR 0144

## Context

After ADR 0143 (`decompose-tool-monoliths`) and ADR 0144
(`split-phmd-supervision`), eight non-generated, non-test production tool
translation units at or above 850 lines still mixed several concerns: protocol
JSON, CLI and offline capture, SM daemon state/control, export formats,
`/proc` host parsers, metrics-bridge runtime/session, logview model and log
daemon storage/dispatch.

Baseline on clean `HEAD 35e4b06e`: 18 modules, 534 headers (480 public + 54
detail), 276 `source_cpp`, 22 CLI tools, 251 capabilities, 1,928 requirements,
5,931 scenarios, 143 ADRs, 439 archived changes; `header_ratio` ceiling
`0.8955223880597015` (480 public headers / 536 `.cpp` under `src/` + `tools/`),
ledger 2,918 rows, tidy baseline 79 rows / 236 findings (20 in
`include/`/`src/`).

| File | Baseline lines |
|---|---:|
| `tools/probe-protocol/src/probe_types.cpp` | 1,257 |
| `tools/nexigen-probe/src/probe_cli.cpp` | 1,252 |
| `tools/nexigen-sm/main.cpp` | 1,167 |
| `tools/nexigen-export/main.cpp` | 1,089 |
| `tools/host-facts/src/host_parsers_proc.cpp` | 1,085 |
| `tools/nexigen-metrics-bridge/src/bridge_runtime.cpp` | 1,067 |
| `tools/nexigen-logview/model/log_view_model.cpp` | 880 |
| `tools/nexigen-logd/main.cpp` | 870 |

## Decision

### D1 — Eight-tool seam map

Decompose exactly the eight non-generated, non-test production tool `.cpp`
files at or above 850 lines into behavior-preserving private translation
units. No public/tool header, module, schema, contract, install entry or
CTest name is added or changed except the tool-private `nexigen_sm_runtime`
static library (not installed, no public include directories).

| Removed file | Replacement private units (lines) |
|---|---|
| `tools/probe-protocol/src/probe_types.cpp` | `probe_types_util.hpp` (158), `probe_types_control.cpp` (414), `probe_types_metrics.cpp` (612), `probe_types_offline.cpp` (147) |
| `tools/nexigen-probe/src/probe_cli.cpp` | `probe_cli_options.{hpp,cpp}` (50/271), `probe_cli_commands.cpp` (464), `probe_cli_offline.{hpp,cpp}` (10/595) |
| `tools/nexigen-sm/main.cpp` | thin `main.cpp` (13), `sm_options.{hpp,cpp}` (26/155), `sm_state.hpp` (182), `sm_transitions.cpp` (234), `sm_channels.cpp` (302), `sm_runtime.cpp` (452) |
| `tools/nexigen-export/main.cpp` | thin `main.cpp` (6), `export_internal.hpp` (69), `export_options.{hpp,cpp}` (26/166), `export_jsonl.cpp` (303), `export_formats.cpp` (329), `export_commands.cpp` (308) |
| `tools/host-facts/src/host_parsers_proc.cpp` | `host_parsers_proc_util.hpp` (56), `host_parsers_proc_cpu.cpp` (425), `host_parsers_proc_io.cpp` (285), `host_parsers_proc_irq.cpp` (288), `host_parsers_proc_rt.cpp` (128) |
| `tools/nexigen-metrics-bridge/src/bridge_runtime.cpp` | `bridge_runtime_internal.hpp` (248), `bridge_runtime_collectors.cpp` (424), `bridge_runtime_session.cpp` (407), `bridge_runtime_control.cpp` (74) |
| `tools/nexigen-logview/model/log_view_model.cpp` | `log_view_model_views.cpp` (369), `log_view_model_ingest.cpp` (169), `log_view_model_query.cpp` (350) |
| `tools/nexigen-logd/main.cpp` | thin `main.cpp` (56), `logd_internal.hpp` (104), `logd_storage.cpp` (463), `logd_session.cpp` (292) |

- The `probe_types_util.hpp` private header holds shared JSON scalar/fixed/
  array/struct/enum helpers and cross-family parse declarations; public
  protocol headers under `tools/probe-protocol/include/` are byte-identical.
- `nexigen_probe_service` keeps `probe_cli_options.cpp`,
  `probe_cli_commands.cpp` and `probe_cli_offline.cpp` under
  `tools/nexigen-probe/src/`; the privileged-tool CMake contract, exact
  capability token set `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE`,
  read-only behavior, no `include/nexigen/` CMake reference and no new install
  entry are preserved.
- `nexigen_sm_runtime` is a tool-private `STATIC` library built from
  `sm_options.cpp`, `sm_transitions.cpp`, `sm_channels.cpp` and
  `sm_runtime.cpp`, linked `PRIVATE` by `nexigen-sm` and by
  `nexigen_sm_tests`, `nexigen_sm_observability_tests` and
  `nexigen_sm_internal_tests`; the three internal test sources include the
  private `sm_options.hpp`/`sm_state.hpp` headers instead of textually
  including `main.cpp`, preserving every CTest name, assertion, timeout,
  mutual-exclusion property and `@scenario` binding. `sm_telemetry.hpp` is
  unchanged.
- `nexigen-export` preserves `NEXIGEN_HAS_MCAP` conditional compilation in
  `export_internal.hpp`, `export_formats.cpp` and `export_commands.cpp`;
  `tests/recorder/recorder_telemetry_test.cpp` scans the deterministic split
  source set with every searched marker, assertion and `@scenario` binding
  preserved.
- `nexigen_host_facts` keeps `host_facts_internal.hpp` declarations and
  `quality/host-facts.tsv` unchanged; the private `host_parsers_proc_util.hpp`
  lives under `tools/host-facts/src/` with the four proc parser units in
  `nexigen_host_facts` (both COM and COM-free configure fixtures updated).
- `nexigen_metrics_bridge_publisher` keeps its public tool header and EM/PHM/
  spool/logging/metrics lifecycle/failure text; `CollectorState` and
  `BridgeSession` live in `bridge_runtime_internal.hpp` with definitions
  split across collector/session/control units.
- `log_view_model.hpp` stays unchanged; `NEXIGEN_LOGVIEW_MODEL_SOURCES`
  replaces `log_view_model.cpp` with the three private method units and
  `ui/logview_ui_tests.cpp` is untouched.
- `nexigen-logd` keeps `session_counters.hpp`/test and shell tests unchanged;
  `logd_internal.hpp` carries `Sink`/`ConfigLoad`/`Options` and cross-unit
  declarations, `logd_storage.cpp` owns rendering/rotation/retention/drain,
  `logd_session.cpp` owns config/options/placement/transport/waitset/session
  and thin `main.cpp` keeps signal handling and `run_daemon`/`main`.

### D2 — Behavior, layout and concurrency preservation

- Loop/WaitSet/poll ordering, CLI parsing/errors/exit codes, offline snapshot
  bytes, JSON/JSONL/Perfetto/MCAP output, SM arbitration/EM/recovery/UCM/LSM
  behavior, host-fact parsing/edge behavior, bridge EM/PHM/spool/logging/
  metrics lifecycle, logview model behavior and logd rotation/retention/status
  output are unchanged.
- Struct layouts, field order, `alignas(64)`, sizes and `static_assert`s are
  unchanged; every `std::atomic` load/store/RMW/wait/notify keeps its exact
  `memory_order` and operand order. No new lock, shard, capacity, allocation or
  copy is introduced on hot paths.
- Every touched/new function passes `check_complexity.py --threshold 12`
  (hard gate 15) and all changed C++ files are `clang-format` clean.
  Behavior-equivalent helper extraction reduced the previously over-target
  functions in the touched tools to CCN ≤ 12 where they moved into new units
  (for example `serve_one_request`, `run_loop`, `run_sm`, `poll_probe`, `tick`,
  `load_manifest`, `parse_options`, `export_mcap`, `export_elementary`,
  `collect_proc_stat`, `collect_proc_meminfo`, `compute_rates` and
  `run_session`).

### D3 — Build, fixtures, traceability and build budget

- Added new tool-private `.cpp` units to the existing `nexigen_probe_protocol`,
  `nexigen_probe_service`, `nexigen-export`, `nexigen_host_facts`,
  `nexigen_metrics_bridge_publisher`, `nexigen_logview_model`, `nexigen-logd`
  and `nexigen-sm` targets; only `nexigen_sm_runtime` is a new tool-private
  `STATIC` target. Configure fixtures (`configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv`) record the updated source lists and the new
  target; `nexigen_configure_equivalence` passes in both modes.
- `tests/quality/standard_scenario_traceability_test.py` gains second-wave
  `DECOMPOSED_TOOL_SOURCES` groups; source allowlists/patterns in
  `tests/quality/test_suite_retirement_test.py` and
  `tests/quality/quality_gates_docs_gate_test.py` name the split paths without
  relaxing fail-closed gates.
- The `.cpp` denominator grows from 536 to **557** (`src/` + `tools/`, net +21
  units: `probe_types` -1/+3, `probe_cli` -1/+3, `sm` -1/+4 plus unchanged
  thin `main.cpp`, `export` -1/+4 plus unchanged thin `main.cpp`,
  `host_parsers_proc` -1/+4, `bridge_runtime` -1/+3, `log_view_model` -1/+3,
  `logd` -1/+2 plus unchanged thin `main.cpp`). Public headers stay 480, so
  the shrink-only `header_ratio` ceiling in `quality/build-budget.tsv` is
  lowered from `0.8955223880597015` to the exact measured ratio
  **0.8617594254937163** (480 / 557, reported as `0.8618`). No other budget
  row is changed or raised.
- `cmake/tidy-baseline.tsv` remaps the `tools/nexigen-logd/main.cpp` (1
  `bugprone-unchecked-optional-access`) and `tools/nexigen-sm/main.cpp`
  (14 `bugprone-unchecked-optional-access`, 2 `performance-enum-size`) rows
  after a pinned clang-tidy run onto the new files:
  `tools/nexigen-logd/logd_storage.cpp` (`bugprone-unchecked-optional-access` 1),
  `tools/nexigen-sm/sm_runtime.cpp` (`bugprone-unchecked-optional-access` 9)
  and `tools/nexigen-sm/sm_options.cpp` (`performance-enum-size` 1). The
  optional checks in `sm_channels.cpp` and `sm_transitions.cpp` were eliminated
  with behavior-equivalent checked/guarded bindings. The baseline stays at
  **79 rows / 230 findings** (≤ 79 rows / 236 findings, production
  `include/`/`src/` findings stay 20, per-check totals `bugprone-unchecked-optional-access`
  169 → 164 and `performance-enum-size` 14 → 13, no added check row).
  `cmake/check_tidy.py --self-test` and `tests/quality/tidy_gate_test.py` pass.

### D4 — Verification evidence

- Targeted suites pass: `nexigen_probe_protocol_tests`, explicit probe
  configure/build with `-DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON`
  (`nexigen-probe`, `nexigen_probe_core_tests`, `nexigen_probe_l2_tests`,
  `nexigen_probe_service_tests`, `nexigen_probe_cli_tests`,
  `nexigen_probe_build_contract`), all `nexigen_sm_*` unit and shell suites,
  `nexigen_export_cli`, `nexigen_export_cli`, `nexigen_export_cli_errors`,
  `nexigen_recorder_tests`, host-facts/observe/bridge suites,
  `nexigen_metrics_bridge_*` suites, all `nexigen_logview_*` headless/transport/
  CLI suites and all `nexigen_logd_*` suites.
- Privileged probe/contract gates pass (`check_privileged_tools.py --root .
  --report`, `privileged_tools_gate_test.py`); host-facts gate passes
  (`check_host_facts.py --root . --report`); configure-equivalence passes in
  both COM and COM-free modes; no `include/nexigen/` or `src/` production file
  changes and no new module/header/schema/contract appears.
- Both coverage tiers pass sequentially with every unchanged floor, including
  `coverage.file tools/nexigen-phmd/main.cpp 85.0`; `check_ratchet.py --root .`
  passes with no floor or ratchet row lowered/removed. Measured coverage:
  non-COM tools 94.3 % lines / 81.2 % branches (2 638/2 798, 1 547/1 904),
  total 96.8 % lines / 86.2 % branches (33 838/34 940, 19 006/22 038); COM
  tools 94.0 % lines / 79.5 % branches (19 048/20 267, 11 836/14 889), total
  95.6 % lines / 83.3 % branches (71 307/74 614, 39 874/47 867).
- `scripts/run-quality-gates.sh`, docs/architecture/quality-gates gates,
  traceability/ratchet gates, explicit probe tests and the canonical eight-cell
  Debug/Release/TSan/ASan × COM/COM-free matrix pass with only existing named
  skips.

## Rejected alternatives

- **Keep one translation unit with `#include` fragments** — rejected: no real
  translation-unit boundary, targeted-analysis or compile-isolation benefit.
- **Create new library modules or public headers for the tool seams** —
  rejected: violates the tool-local boundary and the public-surface budget
  (480/534); only private units under existing tool directories and the
  tool-private `nexigen_sm_runtime` static target are added.
- **Move tests or change CTest names/assertions/`@scenario` bindings** —
  rejected: existing tests remain the behavior-preserving oracle; only
  source-inclusion/source-inspection plumbing and quality source maps changed.
- **Split files below 850 lines or the UI test harness** — rejected as scope
  creep: deferred candidates include
  `tools/nexigen-observe/src/model/config.cpp` (849),
  `tools/nexigen-observe/src/model/types.cpp` (840),
  `tools/nexigen-metrics-bridge/src/metric_catalog.cpp` (811),
  `tools/nexigen-exec/main.cpp` (745) and `tools/nexigen-logview/ui/logview_ui_tests.cpp`.

## Consequences

- All eight monolith translation units are removed or reduced to thin entry
  points; the new private units are focused and each stays well below the
  baseline sizes, preserving exact behavior, layouts, atomics, WaitSet/poll
  ordering, output bytes, CLI contracts and privileged-probe guarantees.
- Public surface stays 480 public / 534 total headers (`source_cpp` 276,
  modules 18, CLI tools 22, capabilities 251, requirements 1,928, scenarios
  5,931); only the tool-private `nexigen_sm_runtime` static target is added.
- `header_ratio` ceiling is lowered to `0.8617594254937163` (480/557,
  reported as 0.8618), governed by this ADR; coverage and ratchet floors are
  unchanged and both coverage tiers stay green.
- `expected-facts.tsv` records computed `before` facts with ADR 0145 present
  (`adrs` 144) and expects only `archived_changes 439 -> 440` at archive.
- Records: archived 2027-01-01 as `2027-01-01-decompose-tool-monoliths-wave2`;
  `quality/archive-fact-corrections.tsv` gained 108 implementation-closeout and
  108 archive-closeout successor-snapshot rows with successor
  `decompose-tool-monoliths-wave2` (2 918 → 3 026 → 3 134 rows, zero preflight);
  ADR index, `CHANGELOG.md`, architecture-rules refinement log, active
  architecture/README/project/quality-gates docs, generated facts and quality
  summary were refreshed, active tests reflect `adrs` 144 and
  `archived_changes` 440, and the paired Russian overview `.doc` was
  regenerated after the Markdown update.
