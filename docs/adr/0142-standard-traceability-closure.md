# ADR 0142: Standard traceability closure

- **Status:** Accepted
- **Date:** 2026-12-31
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0091, ADR 0093, ADR 0099, ADR 0128, ADR 0141; `docs/adr/0142-standard-traceability-closure.md`

## Context

On clean `HEAD d18aa5d3`, the risk-tiered traceability policy from ADR 0091
had closed the `critical` tier at 100 % (ADR 0128), while the standard
zero-bound gap remained the largest behavior-bearing traceability debt:

- facts: 18 modules, 534 headers (480 public + 54 `detail/`), 276
  `source_cpp`, 22 CLI tools, 250 capabilities, 1 922 requirements, 5 909
  scenarios, 140 ADRs, 435 archived changes;
- `quality/scenario-map.tsv`: **4 123 / 5 909 = 69.77 %** globally (residual
  1 786), 250 risk rows (`critical` 103, `standard` 97, `low` 50);
- `tier:critical`: **2 699 / 2 699 = 100.00 %**;
- `tier:standard`: **1 206 / 2 114 = 57.05 %** against floor `57.04`;
  **39 standard capabilities at floor `0.0` carried 658 unbound scenarios**
  (plus 250 unbound partial standard scenarios outside this scope);
- `tier:low`: 218 / 1 096 = 19.89 % (floor `19.89`, unchanged by this
  change because no low-tier capability is in scope);
- all 39 baseline standard zero-floor capabilities already named registered
  test owners in `quality/traceability.tsv`, so the gap was mostly missing
  semantic `@scenario` annotations and a few focused tests;
- `recorder/export` (47 scenarios) keeps its CLI regression suite in
  tool-local sources under `tools/nexigen-export/` (`export_cli_test.cpp`,
  `cli_errors_test.sh` and optional `mcap_output_test.cpp`), outside the
  scanner's original `tests/` and `tools/*/tests/` roots.

## Decision

### Close all 39 standard zero-floor capabilities (658 scenarios)

Bind all **658** previously unbound scenarios of the 39 baseline standard
zero-floor capabilities so every one reaches `bound == total`, floor `100.0`
and zero unbound scenarios:

| Module | Caps | Scenarios | Capabilities (scenarios) |
|---|---:|---:|---|
| app | 1 | 21 | `app/telemetry-layout` (21) |
| chrono | 5 | 86 | `chrono/chrono-settings` (38), `chrono/chrono-sink` (23), `chrono/time-domain` (9), `chrono/chrono-snapshot` (8), `chrono/time-format` (8) |
| core | 9 | 107 | `core/meter-concepts` (20), `core/serialization` (18), `core/app-id` (13), `core/json-declarations` (11), `core/sink-concepts` (11), `core/log-level` (10), `core/settings-vocabulary` (9), `core/concepts` (8), `core/diagnostics` (7) |
| diagnostics | 3 | 47 | `diagnostics/stopwatch` (26), `diagnostics/scoped-stopwatch` (12), `diagnostics/stopwatch-state` (9) |
| exec | 4 | 48 | `exec/process-types` (14), `exec/machine-manifest` (12), `exec/subareas` (12), `exec/manifest-accessor` (10) |
| hw | 1 | 28 | `hw/can/virtual-bus` (28) |
| logging | 5 | 73 | `logging/log-daemon` (29), `logging/logger-concept` (27), `logging/null-logger` (7), `logging/log-level` (6), `logging/format-api` (4) |
| metrics | 2 | 47 | `metrics/metric-sinks` (36), `metrics/metric-concepts` (11) |
| recorder | 3 | 81 | `recorder/export` (47), `recorder/video-storage` (31), `recorder/schema-codegen` (3) |
| tools | 1 | 14 | `tools/can-support` (14) |
| tracing | 5 | 106 | `tracing/trace-daemon` (31), `tracing/trace-sinks` (28), `tracing/record-format` (20), `tracing/span-enums` (16), `tracing/tracer-concepts` (11) |
| **Total** | **39** | **658** | |

Every `@scenario <capability>#<Scenario: heading>` annotation sits beside the
test/assertion exercising its WHEN/THEN text and resolves statically to one
registered CTest owner named in `quality/traceability.tsv` (or a validated
owner added to that row, such as `nexigen_app_tests` and the export CLI
owners). No standard requirement or scenario heading was deleted or renamed
to reach 100 %, and no pre-existing assertion, check, skip policy, test order,
CTest name, command, timeout, label, resource lock or CLI behavior was
weakened or changed.

### Existing-test-first annotation and focused tests

Existing tests are annotated first. A scenario whose WHEN/THEN was exercised
by an existing assertion receives its annotation on that existing test source
without a redundant executable. A scenario with no covering assertion receives
a focused new test with real assertions in an existing test source/executable
where possible, annotated with the scenario. The closure audit (below) records
the disposition of the closure work; any spec correction is an explicit
OpenSpec change delta with rationale and matching tests.

The closure audit also produced explicit MODIFIED capability deltas where
existing standard specs had drifted from long-settled product behavior:
`app/telemetry-layout` (`NEXIGEN_EXEC_DIR`, metrics/traces resolution and
launch-time derivation); `chrono/chrono-settings` (legacy sink blocks ignored
after per-instance sink removal) and `chrono/time-format` (reachable int64-ns
year range and defensive clamp); `exec/process-types` (rejected report leaves
state unchanged; non-reporting lifecycle enters `Running` without `Starting`)
and `exec/subareas` (61 headers / 41 public / 20 detail, 67 direct module
edges, checkable split/surface/test invariants); `hw/can/virtual-bus`
(implemented fault/loopback semantics without status/counters; explicit
latency, bus-off, batch and seeded fault assertions added);
`logging/log-daemon` (startup/stop executable diagnostics instead of a
removed `LogDaemon` type), `logging/null-logger` (inline no-op compiled loop
proved by `-O2` assembly check) and `logging/format-api` (negative-compile
proof); `core/sink-concepts` (`stop()` is noexcept-only in the concept) and
`core/app-id` (value-only attribution, claim verification is separate);
`tools/can-support` (480/534/13 header facts, 67 edges, current docs gates);
and `tracing/trace-sinks`/`tracing/record-format` (consumer legacy-line
reading, canonical `Int64` tag, schema-rejected out-of-range poll interval).
No new public header, schema, platform contract or build budget changed;
existing implementation units and one existing public header
(`span_record.hpp`) received minimal defect fixes recorded below
(`chrono/time-format` extreme-bound overflow and verification follow-ups).

### Sound tool-local test-source scanning

Extend `cmake/gen_scenario_map.py` conservatively instead of moving export
tests or adding wrapper sources:

- keep the existing `tests/` and `tools/*/tests/` roots unchanged;
- add tool-local test sources outside those roots that the build-free
  `CMakeIndex` resolves to at least one registered CTest owner through
  `add_executable` sources or `add_test` command paths; sources with no owner
  (production-only or unregistered tool files) are not scanned or counted,
  while scanned sources resolving to multiple owners fail closed naming the
  candidate tests;
- update `quality/traceability.tsv` for `recorder/export` to include the
  registered export CLI test owners (`nexigen_export_cli`,
  `nexigen_export_cli_errors`, and `nexigen_export_mcap` when annotated) and
  update `check_traceability.py` to recognize `tools/CMakeLists.txt` CTest
  registrations;
- document the rule in `cmake/gen_scenario_map.py` and
  `docs/agents/quality-gates.md`, with self-test and end-to-end fixture
  coverage for unique binding, ambiguous owners and non-test tool annotations.

Rejected alternatives:

- *Move export tests under `tools/nexigen-export/tests/`:* larger CMake
  path/include churn without a soundness benefit when the index already knows
  the test sources.
- *Add wrapper/alias test files under `tests/` or copy annotations:* creates
  duplicate sources/owners and disconnects annotations from real assertions.
- *Blanket-scan all files under `tools/*/`:* would expose production-tool
  annotations to ambiguous/owner handling; least-privilege test-owned path
  selection is safer and easier to prove sound.

### Floors and risk registry

- `quality/traceability-risk.tsv`: the 39 baseline standard zero-floor rows
  move from floor `0.0` to `100.0` with current `N/N scenarios bound` reasons
  referencing `standard zero-floor closure (ADR 0142)`; tier assignments are
  unchanged and no row is removed, re-tiered or lowered.
- `quality/ratchet.tsv`: `--update-floors` raises stale global, module and
  `tier:standard` floors to truncated measured shares (global 80.91,
  `tier:standard` 88.17, affected module rows app 80.86, recorder 100.0,
  tracing 81.49, core 94.60, exec 100.0, metrics 80.20, logging 79.71,
  chrono 100.0, hw 68.91, com/canopen/synchro 100.0; `tier:low` stays 19.89,
  `tier:critical` stays 100.0/100.0/2027-12-31) without adding module scope
  rows or lowering any floor; `tier:standard`/`tier:low` targets remain below
  100 %.
- Active-change guardrail scenarios stay provisional until archive. After
  archive the 22 new scenarios (20 new capability + 2 DoD) are merged and
  `--update-floors` is run again for the final post-archive shares (global
  80.98, `tier:standard` 88.28, `tier:low` 20.03, DoD floor 35.29; new
  capability risk row `standard` / `100.0` 20/20 and traceability owner row
  naming `nexigen_standard_scenario_traceability_test`). `--update-floors` is
  idempotent on the closed state and never lowers floors.

### Guardrails, fixtures and records

Add `quality/standard-scenario-traceability` (5 requirements / 20 scenarios),
add the standard zero-bound closure requirement to
`quality/definition-of-done` (1 requirement / 2 scenarios), and add
`tests/quality/standard_scenario_traceability_test.py` (≤1 500 lines, 22
`@scenario` annotations) registered in both Python CTest branches as
`nexigen_standard_scenario_traceability_test` (`LABELS "quality"`, timeout
300, `SKIP_RETURN_CODE 77` fallback). The test proves repository closure and
fail-closed scanner/policy fixtures through the real gates and re-runs the
existing traceability self-tests; `gen_scenario_map.py --self-test`,
`scenario_map_soundness_test.py`, `traceability_risk_test.py`,
`traceability_floor_ratchet_test.py` and `quality_gates_docs_gate_test.py`
carry matching tool-local/floor/closure expectations.

## Closure audit

Existing-test annotations versus focused new tests per capability (all 658
baseline scenarios are annotated beside real assertions; focused tests were
added only where no existing assertion covered a scenario):

| Capability | Existing-test annotations | Focused new tests |
|---|---|---|
| `app/telemetry-layout` | 18 | 3 focused scenarios: complete environment, incomplete inputs and tick-path allocation/source check in `telemetry_layout_test.cpp`; additive assertions strengthen explicit-instance precedence |
| `chrono/chrono-settings` | 27 | 11 legacy-sink scenarios covered by the focused `test_legacy_sink_ignored()` (explicit spec delta); remaining annotations on existing/strengthened loader and provider-config assertions |
| `chrono/chrono-sink` | 23 | Existing sink tests annotated; focused assertions add concept negatives, null/console/file/composite edge contracts and allocation-free callback checks |
| `chrono/chrono-snapshot` | 8 | Existing snapshot tests annotated; focused ordering/register assertions added |
| `chrono/time-domain` | 9 | Existing domain tests annotated; focused hostile-enum, device-id and allocation-free assertions added |
| `chrono/time-format` | 8 | Existing format tests annotated; focused `-O2`/extreme-bound and floor/concurrency assertions added; the extreme-bound assertion exposed and fixed a signed overflow in `civil_from_utc_ns` at `INT64_MIN` (`src/chrono/civil_time.cpp`, remainder arithmetic) |
| `core/app-id` | 11 | 2 focused additions: attribution-only value/header check in `diagnostic_test.cpp`; health-claim UID/process verification and manifest uniqueness/reuse annotations reuse existing `phm`/`app-suite` assertions (explicit spec delta) |
| `core/concepts` | 8 | 0 (all existing assertions) |
| `core/diagnostics` | 7 | 0 (all existing assertions) |
| `core/json-declarations` | 11 | Existing JSON-free suite assertions plus 8 focused gate/fixture checks and JSON-free vocabulary assertions |
| `core/log-level` | 10 | Existing core assertions; focused log-call rendering annotation reuses existing `console_logger_test.cpp` assertion |
| `core/meter-concepts` | 20 | Existing assertions plus focused compile-time meter/instrument concept fixtures |
| `core/serialization` | 18 | Existing serialization assertions plus focused build/pin, single-definition-site and JSON-field preservation assertions |
| `core/settings-vocabulary` | 9 | Existing vocabulary assertions; focused steady-state loop annotation reuses existing `chrono_wave1_test.cpp` zero-allocation assertion |
| `core/sink-concepts` | 11 | Existing concept assertions; focused `ValueStopSink` assertion pins the current noexcept-only `stop()` constraint (explicit spec delta) |
| `diagnostics/scoped-stopwatch` | 12 | 0 (all existing assertions) |
| `diagnostics/stopwatch` | 26 | 0 (all existing assertions) |
| `diagnostics/stopwatch-state` | 9 | 0 (all existing assertions) |
| `exec/machine-manifest` | 12 | Existing registry assertions; focused `test_machine_reference_resolution` and `test_machine_manifest_roundtrip` cover resolution/round-trip/capacity gaps |
| `exec/manifest-accessor` | 10 | Existing accessor/policy assertions; focused `test_format_roundtrip` and `test_machine_load_errors` cover format and malformed-machine gaps |
| `exec/process-types` | 12 | 2 focused assertions for rejected non-reporting report invariants and the non-reporting lifecycle in `app_suite_state_test.cpp` (explicit spec delta) |
| `exec/subareas` | 7 | 5 focused tests in `link_graph_gate_test.py` for module graph/rank/paths, INTERFACE facts, split complexity, public surface and preserved test registration (explicit spec delta) |
| `hw/can/virtual-bus` | 20 | 8 focused assertions/phases: explicit bus-off frame check, batch field/order/clock/sequence checks, per-message faults, duplicate/drop phases, latency measurement, `--status` rejection and no-counter-summary check (explicit spec delta) |
| `logging/format-api` | 3 | Existing format API assertions; focused runtime negative-compile probe rejects a mismatched replacement type (explicit spec delta) |
| `logging/log-daemon` | 28 | 7 focused real-daemon tests + skipped-line status test; focused startup/stop-line assertion covers the state diagnostic (explicit spec delta) |
| `logging/log-level` | 6 | 0 (all existing producer/level/latency assertions) |
| `logging/logger-concept` | 27 | Existing assertions plus focused concept/location/literal-shape assertions and runtime-strengthened logger tests |
| `logging/null-logger` | 6 | 1 focused `-O2` assembly probe checking the null loop emits no call, alongside arithmetic-identity and zero-output assertions (explicit spec delta) |
| `metrics/metric-concepts` | 11 | Existing concept fixtures plus focused compile-time concept pins for published/readable/write-only instruments |
| `metrics/metric-sinks` | 36 | Existing sink tests plus focused allocation-free, JSONL append/failure/flush/overflow, legacy-line, app-field and three-member fan-out contracts |
| `recorder/export` | 47 | Existing CLI/recorder assertions plus focused inspect/info/JSONL/integrity/Perfetto-gap contracts in `tools/nexigen-export/` and `recorder_tail_test.cpp`; 47/47 bound via listed tool-local CLI owners |
| `recorder/schema-codegen` | 3 | Focused schema-codegen contract checks in `recorder_storage_test.cpp` |
| `recorder/video-storage` | 31 | Existing video tests plus focused declaration/epoch, reference/default, name/JSON and gap-payload contracts |
| `tools/can-support` | 10 | 4 focused repository-invariant tests for non-installed public surface, 67-edge graph, rank-3 architecture diagram and generated docs/traceability parity (explicit spec delta) |
| `tracing/record-format` | 18 | 2 focused checks for canonical `Int64` attribute rejection and out-of-range poll-interval rejection, plus agent-added format/helper/complexity assertions |
| `tracing/span-enums` | 16 | Existing enum/record assertions plus focused completeness/size/record agreement pins |
| `tracing/trace-daemon` | 31 | Existing daemon/session tests plus focused ring interval, idle blocking, write containment, mlock reporting and dump/complexity checks |
| `tracing/trace-sinks` | 27 | 1 focused legacy-line reader test (explicit spec delta) plus focused monotonic/typed-attribute/app/chrome cross-thread and live-sink non-deserializable assertions |
| `tracing/tracer-concepts` | 11 | Existing concept/null tests plus focused old-delivery rejection, concrete tracer and non-deserializable pins |

## Verification

- `python3 cmake/gen_scenario_map.py --root . --check` reports 4 781 / 5 909 =
  80.91 % pre-archive (4 803 / 5 931 = 80.98 % post-archive), `tier:standard`
  88.17 % (88.28 % post-archive), `tier:critical` 100.00 %, 39/39 zero-floor
  capabilities at 100 % (658 bound) and `capabilities_below_floor 0`.
- `python3 cmake/gen_scenario_map.py --self-test`,
  `tests/quality/standard_scenario_traceability_test.py`,
  `tests/quality/traceability_risk_test.py`,
  `tests/quality/traceability_floor_ratchet_test.py`,
  `tests/quality/scenario_map_soundness_test.py`,
  `tests/quality/quality_gates_docs_gate_test.py`,
  `scripts/run-quality-gates.sh`, the static docs/spec gates and OpenSpec
  strict validation pass.
- Sequential verification: `scripts/validate.sh --tier ci --j 64`, the
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`
  (Debug/Release/TSan/ASan × COM/COM-free), `scripts/validate.sh --tier
  coverage --j 64` and `scripts/validate.sh --tier coverage-com --j 64` pass
  with zero failures and only existing named skips; no coverage/ratchet floor
  or test-cycle budget is lowered.
- Facts: pre-archive active change records before
  `18/534/480/54/276/22/250/1922/5909/141/435` and after
  `18/534/480/54/276/22/251/1928/5931/141/436`; no public header, schema,
  platform-contract or build-budget change. Minimal implementation defect
  fixes: `src/chrono/civil_time.cpp`'s `civil_from_utc_ns` overflowed signed
  `int64` at `INT64_MIN` while splitting days and sub-day fields; it now uses
  a floor-adjusted non-negative remainder, preserving all rendered values and
  the defensive year clamp pinned by the spec delta.
- Verification follow-up fixes (2027-01-01): launch and suite instance-directory
  derivation now reuse `app::derive_instance_dir`/trim trailing `/`
  (`src/exec/control/execution_manager.cpp`,
  `include/nexigen/exec/process/detail/path_utils.hpp`) with a launch-level
  trailing-slash test; `tools/nexigen-canvbus/main.cpp` updates its external
  timer only on publication so `--external` emits periodic `ExternalDevice`
  frames (asserted repeatedly by `can_virtual_e2e.sh`); unresolved/ambiguous
  scanner diagnostics name `capability#scenario` and source/line; and the
  existing public `span_record.hpp` plus `src/tracing/record_format.cpp`
  provide the shared production `parse_trace_line` parser/classifier used by
  `SpanRecord::from_json` and the trace-sink tests to distinguish canonical
  monotonic lines from legacy ISO-only lines.
