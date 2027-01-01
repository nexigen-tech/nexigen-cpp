# Proposal

## Why

The first tool-decomposition waves (ADR 0143/ADR 0144) removed the six
translation units over 1,300 lines and the 931-line phmd supervision unit.
The next tier of large hand-written production tool sources remains: eight
non-generated, non-test tool `.cpp` files at or above 850 lines still mix
several concerns (protocol JSON, CLI/offline capture, SM daemon state/control,
export formats, `/proc` host parsers, bridge runtime/session, logview model and
log daemon storage/dispatch). Decomposing this tier now keeps the tool
codebase navigable, testable and reviewable before further features land.

Baseline on clean `HEAD 35e4b06e`: 18 modules, 534 headers (480 public + 54
`detail/`), 276 `src/` `.cpp`, 22 CLI tools, 251 capabilities, 1,928
requirements, 5,931 scenarios, 143 ADRs, 439 archived changes; ledger 2,918
rows; `header_ratio` ceiling `0.8955223880597015` (480 public / 536 `.cpp`),
tidy baseline 79 rows / 236 findings (20 in `include/`/`src/`). The eight
targets and their approximate line counts are:

| File | Lines |
|---|---:|
| `tools/probe-protocol/src/probe_types.cpp` | 1,257 |
| `tools/nexigen-probe/src/probe_cli.cpp` | 1,252 |
| `tools/nexigen-sm/main.cpp` | 1,167 |
| `tools/nexigen-export/main.cpp` | 1,089 |
| `tools/host-facts/src/host_parsers_proc.cpp` | 1,085 |
| `tools/nexigen-metrics-bridge/src/bridge_runtime.cpp` | 1,067 |
| `tools/nexigen-logview/model/log_view_model.cpp` | 880 |
| `tools/nexigen-logd/main.cpp` | 870 |

The existing unit suites, privileged-probe contract, host-facts registry, full
Debug/Release/TSan/ASan COM/COM-free matrix and both coverage tiers provide the
behavior-preserving oracle.

## What Changes

- **`probe_types.cpp`**: extract private `probe_types_util.hpp` JSON scalar/
  array/struct helpers and split type JSON/string definitions into private
  `probe_types_control.cpp` (enum JSON + version/hello/hello_ack/request/
  response/source health/placement/resource limits), `probe_types_metrics.cpp`
  (health/series/gap/envelope/batch/catalog/value/client list) and
  `probe_types_offline.cpp` (offline snapshot/record headers) in
  `nexigen_probe_protocol`; public tool headers unchanged.
- **`probe_cli.cpp`**: split into private `probe_cli_options.{hpp,cpp}`
  (CLI mode/options/spec/parse/help), `probe_cli_commands.cpp` (validation/
  queries/watch/live driver) and `probe_cli_offline.{hpp,cpp}` (offline capture
  collectors/threads/writer pipeline), added to `nexigen_probe_service`; keep
  privileged-tool CMake/read-only/capability constraints exact.
- **`nexigen-sm/main.cpp`**: split into private `sm_options.{hpp,cpp}`,
  `sm_state.hpp`, `sm_transitions.cpp`, `sm_channels.cpp` and `sm_runtime.cpp`
  with a thin `main.cpp`; add a tool-private `nexigen_sm_runtime` static target
  (not installed) linked by `nexigen-sm` and all internal test targets that
  currently textually include `main.cpp` (`sm_internal_test.cpp`,
  `sm_ipc_wiring_test.cpp`, `sm_daemon_behaviour_test.cpp`), updating them to
  private headers without weakening checks or `@scenario` bindings.
- **`nexigen-export/main.cpp`**: split into private `export_options.{hpp,cpp}`,
  `export_jsonl.cpp`, `export_formats.cpp` (MCAP/Perfetto/video/jsonl),
  `export_commands.cpp` and a thin `main.cpp`; preserve `NEXIGEN_HAS_MCAP`
  conditional compilation and update the source-inspection helper in
  `tests/recorder/recorder_telemetry_test.cpp` to scan the deterministic split
  source set with every assertion/binding intact.
- **`host-facts/src/host_parsers_proc.cpp`**: split into private
  `host_parsers_proc_cpu.cpp`, `host_parsers_proc_io.cpp`,
  `host_parsers_proc_irq.cpp` and `host_parsers_proc_rt.cpp` in
  `nexigen_host_facts`; keep `host_facts_internal.hpp` declarations/registry
  and host-facts gate unchanged.
- **`nexigen-metrics-bridge/src/bridge_runtime.cpp`**: introduce private
  `bridge_runtime_internal.hpp` and split collector state/helpers,
  `BridgeSession` startup/lifecycle and runtime/entry control into
  `bridge_runtime_collectors.cpp`, `bridge_runtime_session.cpp` and
  `bridge_runtime_control.cpp` in `nexigen_metrics_bridge_publisher`; preserve
  EM/PHM/spool/logging/metrics runtime semantics.
- **`nexigen-logview/model/log_view_model.cpp`**: split `LogViewModel` method
  definitions into private `log_view_model_views.cpp`,
  `log_view_model_ingest.cpp` and `log_view_model_query.cpp` in
  `nexigen_logview_model`; keep `log_view_model.hpp` public/tool header
  unchanged; leave the UI test harness source out of scope.
- **`nexigen-logd/main.cpp`**: split into private `logd_internal.hpp`,
  `logd_storage.cpp` (format/append/rotation/retention/archive) and
  `logd_session.cpp` (config/options/service/waitset/dispatch/run_session),
  leaving a thin `main.cpp`; keep `session_counters.hpp`/test and daemon shell
  tests unchanged.
- **Build/tests/budgets/records:** add new tool-private sources to existing
  targets and add only the tool-private `nexigen_sm_runtime` static library;
  update affected configure-baseline fixtures (COM/COM-free where present);
  update hardcoded source allowlists/source-group maps in quality tests
  (`standard_scenario_traceability_test.py`, `test_suite_retirement_test.py`,
  `quality_gates_docs_gate_test.py`, etc.) without weakening gates; lower the
  shrink-only `header_ratio` ceiling to the measured value after the expected
  +21 tool `.cpp` files (536 → ~557) with ADR 0145; remap tidy findings for
  `nexigen-logd/main.cpp` and `nexigen-sm/main.cpp` onto the new files without
  increasing totals; preserve all coverage floors; add ADR 0145, CHANGELOG,
  docs/facts/ledger closeout.
- **Out of scope:** files below 850 lines (`nexigen-observe/src/model/config.cpp`
  849, `types.cpp` 840, `metrics-bridge/src/metric_catalog.cpp` 811,
  `nexigen-exec/main.cpp` 745, etc.), test-harness `logview_ui_tests.cpp`,
  features/flags/outputs/wire formats, new public headers/modules/schemas/
  contracts or CTest names.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — behavior-preserving internal translation-unit decomposition with
`.openspec.yaml` `skip_specs: true`; existing requirements/scenarios remain
unchanged.

## Impact

- **Performance/latency/memory:** zero runtime, hot-path, allocation or latency
  impact (`0 ns`, `0 bytes`); only translation-unit boundaries change. All
  WaitSet/poll/loops, log/metric/JSON/output bytes, parse/router/collector/
  storage ordering, struct layouts/`alignas(64)` and atomic `memory_order`s
  stay identical; no new concurrency primitives, locks, shards or allocations.
- **Code/API:** private `.cpp/.hpp` files only under existing tool directories;
  no `include/nexigen/` or `src/` change, no new public/installed header, no
  module/target graph change except the tool-private `nexigen_sm_runtime`
  static library (not installed, no public include directories). Public headers
  stay 480/534, `source_cpp` 276, CLI 22, capabilities 251, requirements 1,928,
  scenarios 5,931.
- **Tests/build:** existing tool tests and CTest names/commands/timeouts/
  labels/mutual-exclusion remain the oracle; internal/source-inspection test
  plumbing is updated without weakening assertions/bindings. Configure
  fixtures and quality source allowlists are updated; explicit Linux probe
  build/tests and privileged gate remain green; no floor/budget relaxed except
  the shrink-only header-ratio ceiling update.
- **Docs/records:** ADR 0145 + ADR index, CHANGELOG, active architecture/
  architecture-rules/quality-gates/README/project docs, generated facts/quality
  summary and archive-fact corrections ledger. Post-archive facts: ADRs
  `143 -> 144`, archived_changes `439 -> 440`; all other facts unchanged.
