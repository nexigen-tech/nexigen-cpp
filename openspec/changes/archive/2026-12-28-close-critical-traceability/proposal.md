# Proposal

## Why

Critical scenario traceability is the largest remaining quality gap. On clean
`HEAD 393146c5`:

- facts: 19 modules, 553 headers (500 public + 53 `detail/`), 283 `source_cpp`,
  23 CLI tools, **245 capabilities, 1 916 requirements, 5 856 scenarios**,
  126 ADRs, 418 archived changes;
- `quality/scenario-map.tsv` binds **3 036 / 5 856 = 51.84 %** (residual
  2 820), with 70 ratchet rows and 245 risk rows (`critical` 103,
  `standard` 91, `low` 51);
- **`tier:critical` is 1 758 / 2 699 = 65.14 %** against floor 65.13 and target
  100.00 dated `2027-12-31`; **941 critical scenarios remain unbound** across
  66 critical capabilities;
- **49 critical capabilities have floor 0.0** and zero bound scenarios — 731
  scenarios total: `canopen` 2 caps / 55 scenarios, `chrono` 5 / 90, `com` 5 /
  51, `contracts` 1 / 14, `core` 7 / 123, `exec` 9 / 75, `hw` 2 / 60,
  `logging` 3 / 44, `metrics` 4 / 80, `phm` 4 / 47, `sm` 2 / 19, `tracing`
  3 / 46, `wire` 2 / 27;
- another 17 partially bound critical capabilities carry 210 unbound scenarios;
  37 critical capabilities are already 100 % bound. Every affected capability
  already has registered test owners in `quality/traceability.tsv`, so most of
  the gap is missing semantic `@scenario` binding, not absent suites.

ADR 0091 introduced risk tiers and the dated `tier:critical` 100 % target, but
left 49 critical capabilities at floor 0 with a future date and allowed
partially bound critical capabilities to keep temporary floors. This change
closes the critical tier now: it binds all 941 unbound critical scenarios
(existing tests first, new tests for real gaps), raises every critical
capability and `tier:critical` to 100.0, and locks the risk process so no
critical capability or scenario can merge unbound or drop below 100 % again.

## What Changes

- **Close all critical scenario bindings (941 scenarios).** Annotate existing
  test assertions with exact `@scenario <capability>#<Scenario: heading>`
  bindings for the 49 zero-floor capabilities (**731 scenarios**) and the 17
  partially bound critical capabilities (**210 scenarios**), auditing every
  WHEN/THEN against the actual assertion. Add focused tests (to existing test
  executables/sources where possible) only for scenarios with no covering
  assertion; preserve all existing checks, skips, order, CTest names/commands,
  timeouts and labels. Do not delete or weaken critical requirements/scenarios
  to reach 100 %; any genuine spec error is a reviewed delta with tests.
- **Lock `tier:critical` at 100 % in the risk process.** Update
  `quality/traceability-risk.tsv` (all 103 critical rows floor `100.0` with
  refreshed reasons) and `quality/ratchet.tsv` (`traceability.scenario
  tier:critical` floor `100.0`, target `100.0`, date `2027-12-31`; all
  global/module/standard/low floors raised to truncated measured shares by
  `--update-floors`, never lowered). Extend `cmake/gen_scenario_map.py` so a
  `critical` risk row with floor below `100.0` or an unbound critical scenario
  fails closed immediately (no grace period before 2027-12-31), and a new
  critical capability must be fully bound at introduction. Update
  `quality/definition-of-done` with the permanent critical-binding requirement
  and update gate self-tests/fixtures (`traceability_risk_test.py`,
  `traceability_floor_ratchet_test.py`, `scenario_map_soundness_test.py`,
  `quality_gates_docs_gate_test.py`) for the new policy.
- **Closure evidence/gate tests.** Add capability
  `quality/critical-scenario-traceability` (5 requirements, 20 scenarios,
  standard/100.0) and `tests/quality/critical_scenario_traceability_test.py`
  (20 `@scenario` annotations, registered as
  `nexigen_critical_scenario_traceability_test` in both Python CTest branches)
  verifying repository closure (103/103 critical capabilities, 2 699/2 699
  critical scenarios, zero unbound, all critical floors 100), fail-closed
  policy fixtures (partial critical floor, unbound critical scenario, duplicate
  annotation, new critical capability), test/spec preservation invariants and
  documentation/records.
- **Records/docs/traceability.** Add ADR 0128 (closure inventory, 49 zero-floor
  capabilities/731 scenarios, 17 partial/210 scenarios, existing-test-first
  policy, permanent critical 100 % risk policy, rejected alternatives,
  verification); update `docs/agents/quality-gates.md` + generated summary via
  `cmake/check_quality_gates_docs.py --write`, `docs/architecture.md`,
  project overview/brief/Russian docs, CHANGELOG, traceability/risk rows,
  scenario-map and floors, `expected-facts.tsv` and facts after archive.
- **Expected post-archive state:** `tier:critical` **2 699 / 2 699 = 100.00 %**
  (zero unbound critical), all 103 critical capability floors `100.0`, risk
  rows 246 (`standard` 92 including the new guardrail capability), facts
  capabilities `245 -> 246`, requirements `1 916 -> 1 922`, scenarios
  `5 856 -> 5 878`, ADRs `126 -> 127`, archived changes `418 -> 419`, all other
  facts unchanged; scenario map roughly `3 999 / 5 878 = 68.03 %` global with
  no existing floor lowered.

## Capabilities

### New Capabilities

- `quality/critical-scenario-traceability`: full critical binding closure,
  existing-test-first annotation and real-gap test policy, permanent
  `tier:critical` 100 % risk-process lock, closure fixtures/gate evidence and
  final traceability/docs/verification record.

### Modified Capabilities

- `quality/definition-of-done`: add requirement "Critical scenario binding is
  complete and permanent" (critical floor 100 required; new critical capability
  fully bound; unbound critical scenario fails immediately).

## Impact

- **Performance/latency/memory:** no hot-path/performance or normal runtime
  behavior change; the only production edits are the minimal defects documented
  in ADR 0128 (Gauge diagnostic string, ResourceGroupConfig hostile `cpus`
  parsing, Remote+BRS validation, phmd lifecycle diagnostic text, test-only
  chrono fault hook, atomic SM/PHMD stop flags, and shared runtime CPU-set
  conversion for the chrono host-domain probe and execution-manager affinity
  reset); new tests and annotations live in existing suites (no new runtime
  dependency); `gen_scenario_map.py` remains offline linear Python over small
  TSVs; no threshold/budget relaxation.
- **Code/tests/gates:** test assertions/annotations added across existing
  module suites; new Python fixture test (< 1 500 lines) + CTest registration;
  `cmake/gen_scenario_map.py` policy check and fixture updates; no
  `include/`/`src/` production API change expected beyond documented minimal
  defect fixes (if an uncovered scenario reveals a real defect, fix it with a
  focused test and document it in ADR 0128).
- **Contracts/schemas:** unchanged (28 JSON schemas, 14 platform contracts,
  500 public headers, 553 total headers, 283 `source_cpp`, 23 CLI, 19 modules).
- **Docs/quality registries:** ADR 0128 + index, `quality/traceability.tsv`,
  `quality/traceability-risk.tsv`, `quality/scenario-map.tsv`,
  `quality/ratchet.tsv`, historical archive fact amendments/corrections if
  required, generated quality-gates summary, quality-gates/architecture/
  overview/brief/README/CHANGELOG; all existing gates and the canonical
  eight-cell Debug/Release/TSan/ASan COM/COM-free matrix and coverage tiers
  remain green.
