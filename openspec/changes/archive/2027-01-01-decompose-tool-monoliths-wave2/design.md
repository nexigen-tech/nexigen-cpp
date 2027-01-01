# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 35e4b06e` (`2027-01-01`):
facts `18/534/480/54/276/22/251/1928/5931/143/439`, ledger 2,918 rows,
`header_ratio` ceiling `0.8955223880597015` (480/536), tidy baseline 79 rows /
236 findings (20 in `include/`/`src/`), clean worktree, no active changes.

The eight targets are the largest non-generated, non-test production tool
`.cpp` files at or above 850 lines. Relevant existing seams/constraints:

- `nexigen_probe_protocol` (`tools/probe-protocol/CMakeLists.txt`) owns
  `probe_types.cpp` + codec split units + `probe_auth.cpp`; protocol headers
  under `tools/probe-protocol/include/` stay unchanged.
- `nexigen_probe_service` (`tools/nexigen-probe/CMakeLists.txt`) owns
  `probe_cli.cpp`; `tools/nexigen-probe` is the registered privileged tool
  (`NEXIGEN_BUILD_PROBE=OFF` default, exact capability token set, read-only,
  no `include/nexigen/` CMake refs, no install changes, tests under
  `tools/nexigen-probe/tests/`). Probe verification needs an explicit
  `-DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON` configure/build.
- `nexigen-sm` (`tools/CMakeLists.txt`) is a COM-only executable built from
  `nexigen-sm/main.cpp`; three test sources include `main.cpp` textually:
  `tests/tools/sm_internal_test.cpp` (`nexigen_sm_internal_tests`),
  `tests/sm/sm_ipc_wiring_test.cpp` (`nexigen_sm_observability_tests`) and
  `tests/sm/sm_daemon_behaviour_test.cpp` (`nexigen_sm_tests`). `sm_telemetry.hpp`
  stays unchanged. A tool-private `nexigen_sm_runtime` static library can be
  linked by the executable and those three tests.
- `nexigen-export` (`tools/CMakeLists.txt`) builds `main.cpp` + optional MCAP
  `nx_mcap_export` sources; `tests/recorder/recorder_telemetry_test.cpp` reads
  `tools/nexigen-export/main.cpp` as text and checks markers/includes
  (`SessionReader::open`, no `nexigen/com/`/`iceoryx2`, `int run_info(`,
  `dataset->fields`, `field.to_string()`).
- `nexigen_host_facts` (`tools/host-facts/CMakeLists.txt`) owns
  `host_parsers_proc.cpp` and `src/host_facts_internal.hpp` declarations;
  configure fixtures pin its `SOURCES` row in both COM and COM-free files;
  `cmake/check_host_facts.py`/`quality/host-facts.tsv` must stay green.
- `nexigen_metrics_bridge_publisher`
  (`tools/nexigen-metrics-bridge/CMakeLists.txt`) owns
  `src/bridge_runtime.cpp`; configure COM fixture pins its `SOURCES` row.
- `nexigen_logview_model` (`tools/nexigen-logview/CMakeLists.txt`) owns
  `model/log_view_model.cpp` through `NEXIGEN_LOGVIEW_MODEL_SOURCES`;
  `model/log_view_model.hpp` is the existing tool header; UI/gui sources and
  `ui/logview_ui_tests.cpp` stay out of scope.
- `nexigen-logd` (`tools/CMakeLists.txt`) is a COM-only executable built from
  `nexigen-logd/main.cpp`; `tools/nexigen-logd/session_counters_test.cpp`
  includes `nexigen-logd/session_counters.hpp` (not `main.cpp`); shell tests
  `smoke_test.sh`, `storage_exit_test.sh`, `cli_test.sh`, `required_spec_test.sh`
  remain the oracle.
- `tests/quality/test_suite_retirement_test.py` and
  `tests/quality/quality_gates_docs_gate_test.py` hardcode source-path lists
  and docs-drift allowlist regexes that include `probe_types.cpp`,
  `bridge_runtime.cpp`, `nexigen-logd/main.cpp` and `nexigen-sm/sm_telemetry.hpp`;
  `tests/quality/standard_scenario_traceability_test.py` has
  `DECOMPOSED_TOOL_SOURCES` groups for assertion aggregation.
- `cmake/tidy-baseline.tsv` has path-scoped rows `tools/nexigen-logd/main.cpp`
  (`bugprone-unchecked-optional-access` 1) and `tools/nexigen-sm/main.cpp`
  (`bugprone-unchecked-optional-access` 14, `performance-enum-size` 2).

## Goals / Non-Goals

**Goals:**

- Decompose all eight files into cohesive private `.cpp` units (target each
  ≤ ~500 lines; split further if a seam remains >~600) with unchanged
  behavior/layout/atomics/ordering and unchanged public/tool headers.
- Keep all existing tests/CTest names/assertions/`@scenario` bindings as the
  oracle; update only source-inclusion/inspection plumbing and source-list/
  quality allowlists where path names changed.
- Update CMake/configure fixtures, `header_ratio` ceiling (shrink-only, ADR
  0145), tidy baseline (without increasing total findings), and keep every
  coverage/ratchet floor green.

**Non-Goals:**

- No files below 850 lines, no test-harness split (`logview_ui_tests.cpp`), no
  new features/flags/wire/JSON/output changes, no new public/installed headers,
  modules, schemas, contracts or CTest names.
- No relaxation of budgets/floors; no new concurrency/atomic/layout semantics;
  no code cleanup beyond behavior-preserving moves and equivalent tidy fixes.

## Decisions

### D1 — `probe_types.cpp`: JSON helpers + family JSON units

Replace `tools/probe-protocol/src/probe_types.cpp` in `nexigen_probe_protocol`
with:

- `probe_types_util.hpp` — private scalar/fixed/array/struct JSON helpers and
  enum parse helpers moved verbatim from the current anonymous namespace;
- `probe_types_control.cpp` — enum `to_json`/`from_json`, `to_string` and JSON
  codecs for `ProbeProtocolVersion`, `ProbeHello`, `ProbeHelloAck`,
  `ProbeRequest`, `ProbeResponse`, `ProbeSourceHealth`,
  `ProbePlacementStatus`, `ProbeResourceLimitsStatus`;
- `probe_types_metrics.cpp` — health status, series labels, gap marker, series
  envelope, batch, metric catalog entry/catalog, metric value, value snapshot,
  client status/list;
- `probe_types_offline.cpp` — offline snapshot/record header types.

Keep all tool headers under `tools/probe-protocol/include/` unchanged; update
`tools/probe-protocol/CMakeLists.txt` and the
`nexigen_probe_protocol SOURCES` configure fixture row; no new header target.

### D2 — `probe_cli.cpp`: options / commands / offline pipeline

Replace `tools/nexigen-probe/src/probe_cli.cpp` in `nexigen_probe_service`
with:

- `probe_cli_options.{hpp,cpp}` — `CliMode`, `CliOptions`, option specs and
  `apply_*` parsers, `parse_cli`, help text and `probe_cli_help`;
- `probe_cli_commands.cpp` — `make_request`, config loading, JSON/validate/
  help/default-disabled, client connection and status/clients/metrics/values/
  watch/offline-inspect command implementations, `run_live` and
  `run_probe_cli` dispatch;
- `probe_cli_offline.{hpp,cpp}` — offline collectors/runtime/source state,
  emitter/threads/writer, prepare/start/join/drain loops, health enqueue,
  capture loop/failure handling and `run_offline_capture`.

Private headers live under `tools/nexigen-probe/src/`; CMake
`nexigen_probe_service` source list and configure baseline rows update if
present. Preserve exact CLI parsing/errors/exit codes, offline snapshot bytes,
thread/atomic layout and timing. Run `check_privileged_tools.py --root . --report`,
`privileged_tools_gate_test.py`, and explicit Linux probe build/tests.

### D3 — `nexigen-sm/main.cpp`: private runtime library + test migration

Create private units under `tools/nexigen-sm/`:

- `sm_options.{hpp,cpp}` — `Options`, option parsing/usage/numeric helpers;
- `sm_state.hpp` — shared tool-private aliases/structs (`PendingTransition`,
  `TriggerServer`, `EmClient`, `UpdateServer`, `Session`, `StartupGate`,
  `BackgroundPlacement`) and declarations for cross-TU helpers;
- `sm_transitions.cpp` — request metrics/`serve_one_request`/
  `journal_final_outcome`/`drive_pending` and recovery actuation;
- `sm_channels.cpp` — manifest loading, placement/runtime application,
  transport/state/control channel setup;
- `sm_runtime.cpp` — WaitSet loop, startup gate, update coordinator/LSM runtime,
  platform startup advance, background placement, telemetry start, audit/
  lifecycle helpers, `run_sm` and `main` (or keep `main.cpp` thin calling
  `run_sm`).
- Add tool-private `nexigen_sm_runtime` `STATIC` target from the non-main
  sources, linked `PRIVATE` by `nexigen-sm` and by `nexigen_sm_internal_tests`,
  `nexigen_sm_observability_tests` and `nexigen_sm_tests`; not installed and
  no public include directories. Update the three test sources
  (`tests/tools/sm_internal_test.cpp`, `tests/sm/sm_ipc_wiring_test.cpp`,
  `tests/sm/sm_daemon_behaviour_test.cpp`) to include private headers instead
  of `../../tools/nexigen-sm/main.cpp`, preserving every existing check/name/
  timeout/mutual-exclusion/`@scenario`; update `tools/CMakeLists.txt`,
  `tests/CMakeLists.txt`, and configure-baseline-COM add target/source rows.
  Keep `sm_telemetry.hpp`, state-machine behavior, atomics/WaitSet ordering and
  daemon shell tests unchanged.

### D4 — `nexigen-export/main.cpp`: options / JSONL / formats / commands

Create private `export_internal.hpp` and replace content in `nexigen-export`
with:

- `export_options.{hpp,cpp}` — `Options`, option predicates/parses, usage;
- `export_jsonl.cpp` — JSONL context, typed payload/native resolution/time
  base, line creation/visitor, time-base collectors, `export_jsonl`;
- `export_formats.cpp` — MCAP context/time mapping/visitor and `export_mcap`,
  time-sync/perfetto/video contexts/visitors and `export_elementary`;
- `export_commands.cpp` — dataset/schema lookup, inspect/list/info, resolution,
  extract/verify and `main` dispatch (thin `main.cpp` remains entry).
Update `tools/CMakeLists.txt` (`nexigen-export` source list) and preserve
`NEXIGEN_HAS_MCAP` conditional inclusion/compilation in every affected unit.
Update `tests/recorder/recorder_telemetry_test.cpp` source-inspection helper to
read the deterministic split source set (options/jsonl/formats/commands/main)
while keeping every searched marker/include/assertion/`@scenario`; run export
CLI/error/MCAP/recorder suites.

### D5 — `host-facts/src/host_parsers_proc.cpp`: CPU / IO / IRQ / RT units

Replace `host_parsers_proc.cpp` in `nexigen_host_facts` with:

- `host_parsers_proc_cpu.cpp` — CPU line/field parsing, usage computation,
  `collect_proc_stat`, CPU sysfs/cpuidle/caches/one-cpu/cpuinfo/NUMA/observe;
- `host_parsers_proc_io.cpp` — `collect_proc_loadavg`, `collect_proc_meminfo`,
  `collect_proc_diskstats`, `collect_proc_net_dev`;
- `host_parsers_proc_irq.cpp` — interrupt/softirq table parsing, rates/previous
  rows, PCIe/IRQ affinity/interrupt sources/observe;
- `host_parsers_proc_rt.cpp` — RT CPU append/scan/task-policy/task-status and
  `collect_rt_cpus`.

Keep `host_facts_internal.hpp` declarations unchanged; update
`tools/host-facts/CMakeLists.txt` and both configure baseline `SOURCES` rows;
run `check_host_facts.py --root . --report`, host-facts tests,
observe host tests and bridge L1 tests; preserve exact parsing/edge behavior
and no new headers outside `src/`.

### D6 — `nexigen-metrics-bridge/src/bridge_runtime.cpp`: collectors/session/control

Create private `bridge_runtime_internal.hpp` with shared `CollectorState` and
`BridgeSession` declarations, and replace `bridge_runtime.cpp` in
`nexigen_metrics_bridge_publisher` with:

- `bridge_runtime_collectors.cpp` — signal/startup failure/warning helpers,
  rlimit/cgroup helpers, publish-frame thunk and `CollectorState` state logic;
- `bridge_runtime_session.cpp` — `BridgeSession` reporting/logging/counters/
  failure helpers, startup preconditions, node/reporter/placement/profiles/
  time-base/PHM/spool/recorder/sinks/providers/logger/collector startup and
  `initialize`;
- `bridge_runtime_control.cpp` — wait-for-stop, shutdown/run,
  `run_bridge_process` and remaining control/entry paths.

Keep the public tool header unchanged; update
`tools/nexigen-metrics-bridge/CMakeLists.txt` and COM configure fixture
`nexigen_metrics_bridge_publisher SOURCES`; run metrics-bridge config/catalog/
L1/L2/publisher/runtime/suite/EM-gating tests; preserve EM/PHM/spool/logging/
metrics lifecycle and failure messages exactly.

### D7 — `logview/model/log_view_model.cpp`: views/ingest/query units

Replace `log_view_model.cpp` in `NEXIGEN_LOGVIEW_MODEL_SOURCES` with:

- `log_view_model_views.cpp` — create/construct, focus/view/view_at/counts,
  defaults/choose_focus, create/restore/clone/close views, configs/eviction
  notifications, rebuild/reset/reset-config/restart_required;
- `log_view_model_ingest.cpp` — push/ingest frame/gap/transport-gap, drain,
  index sizing, eviction capture/view, tick and resource mode;
- `log_view_model_query.cpp` — filter rebuild steps, find next/previous,
  pause/selection/bookmarks/attention, counters, export/import and
  `to_string`.

Keep `tools/nexigen-logview/model/log_view_model.hpp` unchanged and no new
header; update `tools/nexigen-logview/CMakeLists.txt` `NEXIGEN_LOGVIEW_MODEL_SOURCES`
and affected configure fixture rows if present; run logview headless/model/
views/transport/UI action/mock/offline suites and preserve coverage floors.
Leave `ui/logview_ui_tests.cpp` and UI window files unchanged.

### D8 — `nexigen-logd/main.cpp`: storage/session/entry

Create private `logd_internal.hpp` and split into:

- `logd_storage.cpp` — frame UTC/format, write_all, hour key/size/copy,
  `Sink` state/reporting, open-hour/initial, flush/fsync/close/reopen, archive
  parsing/next index, retention/size rotation, append/drain/flush-close;
- `logd_session.cpp` — `ConfigLoad`/`load_config`, `Options`/`parse_args`,
  placement, daemon node/UTC offset/service name/shape checks, subscribers/
  listeners/waitset, dispatch loop and `run_session`;
- thin `main.cpp` — `run_daemon`, signal handler and `main`.

Update `tools/CMakeLists.txt` `nexigen-logd` source list (no new target needed;
no `main.cpp` textual include test); keep `session_counters.hpp`/test and shell
tests unchanged; run logd help/hostile/smoke/storage-exit/required-spec/cli
tests and preserve exact JSON/rotation/retention/status behavior.

### D9 — Cross-cutting layout, test and build mechanics

- **Layout/concurrency invariant:** all moved structs retain exact fields,
  order, `alignas(64)`, sizes and `static_assert`s; no per-thread shard/capacity
  change and every `std::atomic` load/store/RMW/wait/notify keeps its exact
  `memory_order` and operand order. No new lock/allocation/copy on hot paths;
  all touched/new production functions target CCN ≤ 12 (hard gate 15) and are
  `clang-format` clean.
- **Build/fixtures:** add new `.cpp` to existing tool targets; add only
  tool-private `nexigen_sm_runtime` for SM internal tests. Update affected
  configure baseline fixtures (COM/COM-free where target rows exist); run
  `nexigen_configure_equivalence`/`check_configure_baseline.py` in both modes.
- **Header ratio:** expected net +21 tool `.cpp` files (536 → approximately
  557) — exact count measured after implementation; lower shrink-only
  `header_ratio` ceiling in `quality/build-budget.tsv` to the full-precision
  measured ratio (expected 480/557 ≈ 0.8618) with ADR 0145
  (`0145-decompose-tool-monoliths-wave2.md`), no other budget row raised.
- **Tidy:** after pinned clang-tidy run, remap the `nexigen-logd/main.cpp`
  (1 `bugprone-unchecked-optional-access`) and `nexigen-sm/main.cpp`
  (14 `bugprone-unchecked-optional-access`, 2 `performance-enum-size`) rows to
  actual new files; keep total ≤79 rows / 236 findings and
  `include/`/`src/` production findings ≤20; fix only behavior-equivalent
  equivalent warnings if counts decrease; no added/increased rows.
- **Coverage:** preserve all module/total/branch floors and
  `coverage.file tools/nexigen-phmd/main.cpp 85.0`; run both coverage tiers
  sequentially and verify tools/host-facts/bridge/logview/logd/phm/etc coverage
  does not fall below floors; record measured values in ADR 0145.
- **Source/quality tests:** update `DECOMPOSED_TOOL_SOURCES` in
  `tests/quality/standard_scenario_traceability_test.py` with second-wave
  groups, and source allowlists/maps in
  `tests/quality/test_suite_retirement_test.py`,
  `tests/quality/quality_gates_docs_gate_test.py` and any grep-found hardcoded
  old-path assertions to exact new paths without relaxing gates; preserve all
  `@scenario` annotations/assertions. Update `recorder_telemetry_test.cpp`
  export source-scanning helper and the three SM internal-include tests as
  described; no new CTest executable names unless truly unavoidable (extend
  existing test binaries only for coverage gaps).
- **Privileged probe:** keep all probe/probe-protocol production sources under
  `tools/nexigen-probe/src` and `tools/probe-protocol/src`; run
  `check_privileged_tools.py --root . --report` and
  `privileged_tools_gate_test.py`; verify exact capability token set, no banned
  tokens, no `include/nexigen/` CMake reference, no install change, tests
  under `tools/nexigen-probe/tests/`, and explicit probe configure/build/tests.

### D10 — ADR, documentation and archive closeout

Write ADR 0145 `docs/adr/0145-decompose-tool-monoliths-wave2.md` (Accepted
2027-01-01) with baseline/after line counts, per-tool seam map, configure/
coverage/tidy/budget/privileged evidence, rejected alternatives (fragment
includes, new library module/public headers, moving tests, splitting <850-line
files) and deferred candidates. Update ADR index, `CHANGELOG.md`,
`docs/agents/architecture-rules.md` refinement log, active `docs/architecture.md`
tool descriptions and quality-gates/README/project docs as required; refresh
generated facts/quality summary and expected-facts (baseline/after; only
`archived_changes` changes on archive; `adrs` reflects ADR 0145 once present per
repo convention). Archive closeout updates facts (`143 -> 144` ADRs,
`439 -> 440` archived changes), ledger corrections, active docs/tests and frozen
archive records.

## Risks / Trade-offs

- **[Textual include/source-inspection breakage]** →
  `sm_internal_test.cpp`, `sm_ipc_wiring_test.cpp`, `sm_daemon_behaviour_test.cpp`
  and `recorder_telemetry_test.cpp` are updated with private headers/runtime
  library/deterministic split scan; preserve every assertion/annotation and
  review diff; run those exact test binaries before full matrix.
- **[Anonymous-namespace cross-TU linkage]** → Put shared declarations/seams in
  one private header per tool (`probe_types_util.hpp`, `probe_cli_internal.hpp`,
  `sm_state.hpp`, `export_internal.hpp`, `bridge_runtime_internal.hpp`,
  `logd_internal.hpp`); keep anonymous helpers in their owning unit; no public
  headers.
- **[Privileged probe regression]** → Preserve exact capability token set,
  read-only behavior and CMake packaging; run privileged gate + explicit probe
  build/tests; all new probe files under `src/`.
- **[Host-facts gate/registry regression]** → Keep `host_facts_internal.hpp`
  declarations and report-source markers intact; run
  `check_host_facts.py --report`, host-facts and observe/bridge consumers.
- **[Coverage/tidy/build-budget drift]** → Run both coverage tiers, pinned
  clang-tidy, and configure-equivalence; update `header_ratio` ceiling only via
  ADR 0145; remap findings without increasing counts; no floor lowered.
- **[Quality allowlist tests block or silently weaken]** → Update exact
  path lists/patterns in quality tests to include new files while preserving
  fail-closed checks; run all affected quality tests and static gates.
- **[Scope creep]** → Strictly eight files ≥850 lines; defer below-threshold
  files and test harness `logview_ui_tests.cpp` to a later wave.

## Migration Plan

1. Snapshot baseline line counts/test lists/fixtures/coverage/tidy and create
   `expected-facts.tsv`; verify baseline gates.
2. Land tool-private seams tool-by-tool (probe-protocol/probe, sm, export,
   host-facts, metrics-bridge, logview, logd), updating CMake/tests/fixtures
   and running each targeted suite and missing checks after each move.
3. Update quality source maps/allowlists, tidy baseline, header-ratio ceiling,
   ADR 0145/docs/facts; verify static gates, privileged/host-facts gates and
   configure equivalence both modes.
4. Run `scripts/validate.sh --tier ci --j 64`, explicit probe configure/tests,
   both coverage tiers and canonical eight-cell matrix sequentially; then
   archive and closeout facts/ledger/active docs and re-verify. Rollback is a
   normal revert (no API/schema/data migration).
