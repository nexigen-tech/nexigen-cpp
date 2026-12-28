# ADR 0128: Critical traceability closure

- **Status:** Accepted
- **Date:** 2026-12-28
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0091, ADR 0093, ADR 0099, ADR 0124, ADR 0125, ADR 0127

## Context

On clean `HEAD 393146c5` (`streamline-schema-tooling-closeout`), the
risk-tiered traceability policy from ADR 0091 had not yet closed the
`critical` tier:

- facts: 19 modules, 553 headers (500 public + 53 `detail/`), 283
  `source_cpp`, 23 CLI tools, 245 capabilities, 1 916 requirements, 5 856
  scenarios, 126 ADRs, 418 archived changes;
- `quality/scenario-map.tsv`: **3 036 / 5 856 = 51.84 %** globally (residual
  2 820), 70 ratchet rows, 245 risk rows (`critical` 103, `standard` 91,
  `low` 51);
- `tier:critical`: **1 758 / 2 699 = 65.14 %** against floor 65.13 and target
  100.00 dated `2027-12-31`; **941 critical scenarios remained unbound** across
  66 critical capabilities;
- **49 zero-floor critical capabilities** had floor `0.0` and zero bound
  scenarios — **731 scenarios** total: `canopen` 2/55, `chrono` 5/90, `com`
  5/51, `contracts` 1/14, `core` 7/123, `exec` 9/75, `hw` 2/60, `logging`
  3/44, `metrics` 4/80, `phm` 4/47, `sm` 2/19, `tracing` 3/46, `wire` 2/27;
- **17 partially bound critical capabilities** carried **210 unbound
  scenarios**: `app/supervision` (9), `core/runtime-boundary` (5),
  `exec/application-state` (4), `exec/resource-groups` (11),
  `exec/root-function-group` (13), `exec/state-client` (22),
  `metrics/descriptive-statistics` (18), `phm/identity` (11), `phm/manifest`
  (26), `phm/supervision` (26), `sm/ipc` (16), `sm/lifecycle` (4),
  `sm/lightweight-state-machine` (10), `sm/lsm-runtime` (7), `sm/manifest`
  (12), `sm/state-machine` (14), `sm/telemetry` (2);
- **37 critical capabilities** were already 100 % bound.

Every affected capability already named registered test owners in
`quality/traceability.tsv`. The gap was mostly missing semantic `@scenario`
binding rather than absent suites. ADR 0091 allowed critical capabilities to
keep temporary partial floors and deferred the 100 % target to `2027-12-31`;
that left critical requirements unbound and allowed regression before the
date.

## Decision

### Close all critical bindings

Bind all **941** previously unbound critical scenarios so `tier:critical`
measures **2 699 / 2 699 = 100.00 %** with zero unbound scenarios across all
103 critical capabilities. Every critical capability, including the 49
zero-floor capabilities (731 scenarios) and the 17 partial capabilities (210
scenarios), reaches `bound == total` and floor `100.0`.

Each `@scenario <capability>#<Scenario: heading>` annotation sits beside the
test/assertion exercising its WHEN/THEN text and resolves statically to one
registered CTest owner already named in `quality/traceability.tsv` (or a
validated gate/fixture test added to that owner set). No critical requirement
or scenario heading was deleted or renamed to reach 100 %, and no existing
assertion, check, skip, test order, CTest name/command/timeout/label/resource
lock or CLI behavior was weakened or changed.

### Existing-test-first annotation and focused tests

Existing tests are annotated first. A scenario whose WHEN/THEN was exercised
by an existing assertion receives its annotation on that existing test source
without a redundant executable. A scenario with no covering assertion receives
a focused new test with real assertions in an existing test source/executable
where possible, annotated with the scenario. The closure audit (below) records
the disposition of the closure work; any real product defect found would have
been fixed minimally with a test and recorded here.

### Permanent 100 % critical policy

- `quality/traceability-risk.tsv` sets every one of the 103 critical risk rows
  to floor `100.0` with refreshed reasons recording the closed binding
  (`critical traceability closed`). Tier assignments are unchanged; the new
  quality guardrail capability is `standard` / `100.0`.
- `quality/ratchet.tsv` records `traceability.scenario tier:critical` floor
  `100.0`, target `100.0`, date `2027-12-31`; all stale global/module/tier
  floors are raised to truncated measured shares by `--update-floors`, never
  lowered.
- `cmake/gen_scenario_map.py` rejects any critical risk row with floor other
  than `100.0` (`critical floor must be 100.00%, got <floor>%`) and any
  critical capability with an unbound scenario immediately, naming the
  capability, measured share, unbound count and missing scenarios,
  independent of the `2027-12-31` date (the dated target diagnostic is
  retained). A new critical capability therefore passes only when fully bound
  at floor `100.0`; standard/low partial floors remain valid.
  `--update-floors` raises stale critical floors to `100.0` only when the
  critical capability/tier is measured at 100 % and refuses an unbound
  critical capability, while preserving standard/low behavior and ADR/reason
  columns.
- `cmake/check_ratchet.py` rejects a lowered critical risk floor immediately,
  even with an ADR override; existing standard/low ADR-backed decrease
  behavior is preserved.
- `quality/definition-of-done` gains requirement "Critical scenario binding is
  complete and permanent" with two scenarios; `docs/agents/quality-gates.md`
  and the generated numeric summary describe the permanent policy.

### Evidence and records

Add capability `quality/critical-scenario-traceability` (5 requirements / 20
scenarios, standard/100.0) and
`tests/quality/critical_scenario_traceability_test.py` (<=1 500 lines) binding
its 20 scenarios plus the 2 new `quality/definition-of-done` scenarios and
proving repository closure, fail-closed fixtures, preservation invariants and
documentation/records. Register `nexigen_critical_scenario_traceability_test`
in both Python CTest branches (`LABELS "quality"`, timeout 300,
`SKIP_RETURN_CODE 77` fallback). Updated self-tests/fixtures cover critical
floor/unbound rejection, new critical capability policy, critical ADR override
rejection and standard-tier partial floors:
`cmake/gen_scenario_map.py --self-test`, `cmake/check_ratchet.py --self-test`,
`tests/quality/traceability_risk_test.py`,
`tests/quality/traceability_floor_ratchet_test.py`,
`tests/quality/scenario_map_soundness_test.py` and
`tests/quality/quality_gates_docs_gate_test.py`.

Post-archive expected state: `tier:critical` **2 699 / 2 699 = 100.00 %**
(zero unbound critical), all 103 critical floors `100.0`, risk rows 246
(`standard` 92 including the new guardrail capability), scenario map roughly
**3 999 / 5 878 = 68.03 %** global, facts capabilities `245 -> 246`,
requirements `1 916 -> 1 922`, scenarios `5 856 -> 5 878`, ADRs `126 -> 127`,
archived changes `418 -> 419`, with modules 19, headers 553 (500 public + 53
detail), `source_cpp` 283 and CLI 23 unchanged. No new public API signatures,
header files, schemas, platform contracts or build-budget rows were added; the
existing production header/src/tool fixes are the closure-audit items listed
below (including the test-only `Chrono_clock_gettime` fault-injection path under
`NEXIGEN_ENABLE_FAULT_INJECTION`).

## Closure audit

This record is `docs/adr/0128-critical-traceability-closure.md`. Baseline
evidence was snapshotted before editing (all 103 critical capability headings
/ 2 699 scenario titles, capability test owners, zero-floor/partial inventory,
source check counts and `tests/CMakeLists.txt` CTest metadata) and compared
after implementation. The 941 closed scenarios were bound with assertion-level
annotations on existing test suites first; new focused tests were added only
where no existing assertion covered a critical scenario (existing-test-first;
disposition of added tests below), and no critical requirement/scenario was
removed or renamed. One production defect surfaced by the audit was fixed
minimally: `Gauge::to_string()` in `include/nexigen/metrics/gauge.hpp` omitted
the gauge value type required by `metrics/counter-gauge#Gauge diagnostics
render`; the diagnostic now renders `value_type=int64` / `value_type=double`
with regression assertions in `tests/metrics/gauge_test.cpp`. No spec delta
was required. All pre-existing assertions/checks/skips/order, CTest
names/commands/timeouts/labels/resource locks and all test-source line ceilings
(<=1 500 lines) are preserved.

### Added focused tests (existing executables)

- **canopen/wire/contracts:** `canmon_decode_output_test.cpp`
  (`test_decode_mode_builds_headless`), observability cold-path/allocation
  tests, wire `test_wire_header_inventory`,
  `test_compiled_units_are_under_wire`, contract header inventory/shims tests and
  existing gate self-test additions.
- **chrono/core:** `chrono_test.cpp` fault-injection checks for timestamp,
  calibration, sampling and UTC offset, `chrono_provider_test.cpp` calibration
  recovery/daemon ownership, `provider_counters_test.cpp` calibration counter,
  `core_runtime_test.cpp` affinity shim/thread placement/loader tests,
  `core_contract_test.cpp` integrity race invariant, `core_test.cpp` race test,
  `worker_thread_test.cpp` ordering/placement edges, and the new
  `nexigen_spsc_capacity_negative_compile` negative probe.
- **com/tracing/logging/metrics:** existing-suite additions plus
  waitset/callback/status tests, logging producer/spam/config boundary tests,
  metrics progress/window/slot-exhaustion/histogram/state tests, and gauge
  value-type assertions.
- **exec/app/sm:** admission/deterministic/resource-group assertions in the
  existing suite sources, execution-time supervisor tick/benchmark checks,
  transition/update/request-id/lifecycle tests, `sm_ipc_wiring_test.cpp` and
  `sm_daemon_behaviour_test.cpp` daemon wiring tests.
- **hw/phm:** CAN vocabulary/bridge/client shape, counter, callback and
  publisher tests; PHM recovery/manifest/identity/entity/lifecycle/daemon idle
  tests plus lifecycle diagnostics.
- **Quality:** `tests/quality/critical_scenario_traceability_test.py` (22
  scenarios), updated risk/ratchet/soundness/docs fixture tests and the new
  negative-compile CTest.

### Production defects fixed with tests

- `Gauge::to_string()` now reports `value_type=int64` / `value_type=double`
  (`include/nexigen/metrics/gauge.hpp`, `tests/metrics/gauge_test.cpp`).
- `ResourceGroupConfig::from_json` preserves `cpus` on hostile JSON types
  (`src/exec/control/platform_controls.cpp`, `tests/exec/registry_test.cpp`).
- `CanMessage::validate()` rejects `Remote` with the CAN FD
  `bit_rate_switch` flag (`src/wire/can/can_message.cpp`,
  `tests/hw/can/can_vocabulary_test.cpp`).
- `nexigen-phmd` exposes cold-path `lifecycle_diagnostics` naming the scoped
  lifecycle service and applied notification count
  (`tools/nexigen-phmd/main.cpp`, `tests/phm/phmd_internal_test.cpp`).
- `nexigen-sm`/`nexigen-phmd` use a lock-free `std::atomic<bool>` stop flag so
  the internal `run_loop` tests are TSan-clean and signal-handler safe
  (`tools/nexigen-sm/main.cpp`, `tools/nexigen-phmd/main.cpp`,
  `tests/tools/sm_internal_test.cpp`, `tests/phm/phmd_internal_test.cpp`).
- The chrono host-domain probe and execution-manager affinity reset route
  CPU-set conversion/application through shared runtime thread-management
  helpers, and the affinity audit test rejects private `CPU_SET`/`CPU_ZERO`
  conversions outside `src/runtime/thread_management.cpp`
  (`src/chrono/time_base_host_domain.cpp`,
  `src/exec/control/execution_manager_logging.cpp`,
  `tests/core/core_runtime_test.cpp`).
- Test-only `Chrono_clock_gettime` fault injection now instruments
  `Timestamp::now()` and `sample_utc_offset()` under
  `NEXIGEN_ENABLE_FAULT_INJECTION` (`include/nexigen/chrono/timestamp.hpp`,
  `src/chrono/utc_offset.cpp`).

### Explicit spec corrections (reviewed MODIFIED deltas)

The following stale or factually wrong statements from earlier archived moves
were corrected in this change's delta specs without removing or renaming a
critical scenario heading: wire vocabulary header count (nine, event codes in
`can_message.hpp`), consumer rank/current edge and header counts, retired
contracts shims/vocabulary helper inventory/23 headers, CAN FD remote flag
semantics, duplicate-channel and canonical CamelCase kind wording, current
counter fields, timeout-driven SM preparation handshake, daemon
`TimeBasePublisher`/`TimeBaseClient` ownership, remaining metrics/tracing
affinity forwarders, retired `nexigen::exec` integrity aliases, and the
`runtime/thread_management.hpp` complexity path.

## Rejected alternatives

- **Re-tier critical capabilities to standard/low:** would hide safety,
  real-time, wire and supervision requirements from the permanent 100 % lock
  and defeat the purpose of the critical tier.
- **Defer closure to the dated `2027-12-31` target:** leaves 941 critical
  scenarios unbound and allows further regression until the deadline.
- **Auto-add fake bindings or delete/rename unbound scenarios:** violates
  assertion-level traceability and weakens the critical specs; every binding
  names a real test assertion and specs stay intact.
- **Weaken or delete existing assertions/CTests to fit annotations:** is
  forbidden by the existing-test-first integrity rule; only additive
  annotations/tests are allowed.
- **Allow ADR-overridden critical floor decreases or partial new critical
  capabilities:** would reopen the exact gap closed here; critical floors
  stay 100 % with no grace period.
- **Add a production runtime dependency or new test executables for every
  capability:** unnecessary; existing suites already own the critical
  behavior, and focused tests stay in existing sources/executables.

## Verification

- `python3 cmake/gen_scenario_map.py --root . --check` reports
  `tier:critical 100.00%`, `capabilities_below_floor 0` and zero unbound
  critical scenarios; `quality/scenario-map.tsv` holds all 2 699 critical
  scenarios exactly once.
- `python3 cmake/check_traceability.py --root .` and
  `python3 cmake/check_ratchet.py --root .` pass with all critical risk floors
  `100.0`, tier ratchet `100.0/100.0/2027-12-31` and no lowered floor.
- `python3 tests/quality/critical_scenario_traceability_test.py`,
  `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/check_ratchet.py --self-test`,
  `tests/quality/traceability_risk_test.py`,
  `tests/quality/traceability_floor_ratchet_test.py`,
  `tests/quality/scenario_map_soundness_test.py`,
  `tests/quality/quality_gates_docs_gate_test.py`, strict OpenSpec validation
  and the static gates pass.
- Sequential `scripts/validate.sh --tier ci --j 64`, the canonical eight-cell
  `scripts/run-test-matrix.sh -j 64` (Debug/Release/TSan/ASan x COM/COM-free)
  and both coverage tiers `scripts/validate.sh --tier coverage --j 64` /
  `--coverage-com --j 64` pass with zero failures, only existing named skips
  and no coverage/ratchet/budget floor lowered.
- Post-archive facts and the generated quality summary are refreshed with
  `python3 cmake/check_architecture_docs.py --root . --write`,
  `python3 cmake/gen_scenario_map.py --root . --update-floors`,
  `python3 cmake/check_quality_gates_docs.py --root . --write` and, if
  archive-fact drift remains, the ADR 0127 corrections ledger via
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor close-critical-traceability --date 2026-12-28`.

## Migration

No runtime or data migration is required; rollback is revert of the change
commits. Future critical capability/scenario additions must ship with their
`@scenario` test bindings and floor `100.0` in the same change.

## Correction note (2026-12-28)

The summary above previously stated that all production API, header, schema,
platform contract and build budget changes were absent. That meant no new
public API signatures, header files, schemas, platform contracts or
build-budget rows were added; the existing production header/src/tool fixes
are the closure-audit items recorded under "Closure audit" and "Production
defects fixed with tests" (including the test-only chrono fault-injection path
under `NEXIGEN_ENABLE_FAULT_INJECTION`). The original closure-audit evidence is
unchanged.
