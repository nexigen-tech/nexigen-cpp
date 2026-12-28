# Design

## Context

See proposal.md — Why. Baseline on clean `HEAD 393146c5`
(`streamline-schema-tooling-closeout`, ADR 0127):

- 19 modules, 553 headers (500 public + 53 `detail/`), 283 `source_cpp`, 23 CLI
  tools, **245 capabilities, 1 916 requirements, 5 856 scenarios**, 126 ADRs,
  418 archived changes; 28 JSON schemas, 14 platform contracts;
- `quality/scenario-map.tsv`: 3 036 / 5 856 = **51.84 %** globally (floor
  51.84, residual 2 820); 70 ratchet rows; 245 risk rows (`critical` 103,
  `standard` 91, `low` 51);
- `tier:critical`: 1 758 / 2 699 = **65.14 %** (floor 65.13, target 100.00,
  date `2027-12-31`); **941 critical scenarios unbound** across 66 capabilities;
- breakdown of 103 critical capabilities: **37 fully bound** (each already
  floor 100.0), **49 zero-floor** (0 bound; **731 scenarios**), **17 partially
  bound** (nonzero floor, **210 unbound scenarios**);
- every capability, including all 49 zero-floor critical capabilities, already
  maps to registered test owners in `quality/traceability.tsv`; existing test
  suites for those modules exist (`tests/core`, `tests/chrono`, `tests/com`,
  `tests/contracts`, `tests/exec`, `tests/hw`, `tests/logging`, `tests/metrics`,
  `tests/phm`, `tests/sm`, `tests/tracing`, `tests/wire`, CAN tool tests);
- current policy in `cmake/gen_scenario_map.py`: a critical row may carry any
  floor in `[0, 100]`, and the 100 % target is only enforced at/after its date
  (`2027-12-31`); `quality/definition-of-done` requires critical 100 % target
  dated `2027-12-31` but allows temporary floors before the date;
- quality gates/docs: generated `quality-gates-summary` region in
  `docs/agents/quality-gates.md` must be refreshed with
  `check_quality_gates_docs.py --write` after floor/map changes; archive fact
  drift is handled via `quality/archive-fact-corrections.tsv` and
  `cmake/record_archive_fact_corrections.py --write --successor <slug> --date
  YYYY-MM-DD` (ADR 0127).

### Zero-floor critical inventory (49 capabilities, 731 scenarios)

| Module | Caps | Scenarios | Capabilities (scenarios) |
|---|---:|---:|---|
| canopen | 2 | 55 | `canopen/decode-cli` (12), `canopen/observability` (43) |
| chrono | 5 | 90 | `chrono/provider` (31), `chrono/stamp-source` (11), `chrono/time-sync` (14), `chrono/timestamp` (12), `chrono/worker` (22) |
| com | 5 | 51 | `com/e2e` (21), `com/field` (5), `com/request-response` (7), `com/service-management` (8), `com/waitset` (10) |
| contracts | 1 | 14 | `contracts/shared-contracts` (14) |
| core | 7 | 123 | `core/affinity` (7), `core/integrity` (11), `core/sink-plumbing` (15), `core/spsc-ring-buffer` (24), `core/thread-management` (39), `core/worker-thread` (23), `core/worker-tuning` (4) |
| exec | 9 | 75 | `exec/admission-control` (10), `exec/deterministic-execution` (6), `exec/execution-time-supervision` (13), `exec/function-group-state` (12), `exec/process-lifecycle-events` (10), `exec/state-client-access-control` (6), `exec/state-request-ids` (7), `exec/trusted-executable` (7), `exec/update-state` (4) |
| hw | 2 | 60 | `hw/can/bus` (38), `hw/can/client` (22) |
| logging | 3 | 44 | `logging/log-record` (20), `logging/logger-quiescence` (13), `logging/spam-protection` (11) |
| metrics | 4 | 80 | `metrics/counter-gauge` (23), `metrics/explicit-histogram` (19), `metrics/exponential-histogram` (25), `metrics/state-gauge` (13) |
| phm | 4 | 47 | `phm/health-channel` (4), `phm/recovery` (23), `phm/supervised-entity` (10), `phm/watchdog` (10) |
| sm | 2 | 19 | `sm/recovery-handler` (9), `sm/ucm-coordination` (10) |
| tracing | 3 | 46 | `tracing/scoped-span` (19), `tracing/span-context` (19), `tracing/trace-propagation` (8) |
| wire | 2 | 27 | `wire/can-vocabulary` (15), `wire/schema-layout` (12) |
| **Total** | **49** | **731** | 17 partially bound critical capabilities also have 210 unbound scenarios (`app/supervision`, `core/runtime-boundary`, `exec/application-state`, `exec/resource-groups`, `exec/root-function-group`, `exec/state-client`, `metrics/descriptive-statistics`, `phm/identity`, `phm/manifest`, `phm/supervision`, `sm/ipc`, `sm/lifecycle`, `sm/lightweight-state-machine`, `sm/lsm-runtime`, `sm/manifest`, `sm/state-machine`, `sm/telemetry`) |

## Goals / Non-Goals

**Goals:**

- Reach **tier:critical 100.00 %** (2 699 / 2 699 scenarios, zero unbound
  critical scenarios across all 103 critical capabilities), starting with all
  49 zero-floor capabilities (731 scenarios) and closing the 210 unbound
  scenarios in the 17 partially bound critical capabilities.
- Annotate existing test assertions first; add focused tests only for genuinely
  uncovered scenarios; preserve every existing assertion/test/CTest/spec
  contract and do not weaken or remove critical specs.
- Permanently lock critical tier traceability in the risk process: every
  critical risk row floor `100.0`; ratchet `tier:critical` floor `100.0`
  target `100.0` date `2027-12-31`; gate rejects critical floor `<100` or
  unbound critical scenario immediately; new critical capabilities start fully
  bound.
- Add new capability `quality/critical-scenario-traceability` (5 req/20
  scenarios) and `quality/definition-of-done` permanent critical-binding
  requirement (1 req/2 scenarios), ADR 0128, closure fixture test, updated
  existing gate tests/fixtures/docs/facts/traceability registries.
- No production API/schema/contract/coverage change and no production behavior
  change beyond the minimal defect fixes listed under D2 and ADR 0128; no
  coverage or ratchet floor lowered.

**Non-Goals:**

- No broad production feature work, refactoring, public-surface change, config
  API/schema/contract change, telemetry change or coverage exclusion change
  beyond the documented minimal defect fixes listed under D2 and ADR 0128.
- No deletion/renaming/demotion of critical capabilities or scenarios to hit
  100 %; no marking unasserted scenarios as bound.
- No change to standard/low tier 100 % prohibition or floor-only policy; no
  new standard/low target beyond existing floor rules.
- No change to risk-tier assignment of existing capabilities other than
  floor/reason refresh; new capability is `standard` floor `100.0` like other
  quality guardrails.

## Decisions

### D1 — Closure execution strategy and inventory accounting

Close critical traceability in place (one change, no transient tier re-tiering):

1. **Zero-floor first (49 caps, 731 scenarios)** across 13 modules in the
   table above. For each capability, map every Scenario heading to the existing
   test function/assertion that exercises its WHEN/THEN; add
   `// @scenario <capability>#<Scenario: heading>` (or `#` in Python/shell)
   immediately beside that test. Where a suite already exists but lacks an
   assertion, add the missing assertion/test case to the existing executable
   and test source (avoid new CTest executables unless unavoidable).
2. **Partial critical capabilities (17 caps, 210 unbound scenarios)** — bind
   remaining scenarios using the same rule, including scenarios in existing
   tests that were previously unannotated.
3. **Real gaps** — maintain a closure audit table in the change/ADR 0128
   listing each capability/scenario that had no covering assertion and the
   focused test added (or the justified explicit spec delta); new tests stay
   in existing test executables/sources under `tests/` or tools tests, keep
   files ≤1 500 lines, and compile under all COM modes.
4. No critical scenario heading is removed or renamed merely to reach 100 %;
   baseline snapshot of all critical headings (capability + heading) is saved
   and compared after implementation. If a scenario is factually wrong or
   duplicates another, fix the spec in a reviewed MODIFIED/REMOVED delta with
   rationale and matching tests, recorded in ADR 0128.
5. Target after implementation/archive: critical 2 699 / 2 699 = 100.00 %;
   bound map grows 3 036 → 3 977 (all 941 critical added) plus 22 new
   capability/definition-of-done scenarios = 3 999 / 5 878 ≈ 68.03 % global;
   zero unbound critical; residual critical = 0.

### D2 — Existing-test-first evidence and integrity rules

- Before annotating, capture per-capability baseline `quality/traceability.tsv`
  owners and test-source check counts/suite order/CTest metadata. Annotation
  is placed on the exact test block whose assertions cover WHEN/THEN; no bulk
  header-level scenario lists detached from assertions.
- Only additive changes to existing test sources: add `@scenario` comment lines
  and/or new test functions/cases, includes or support declarations. Do not
  delete, comment out, relax, reorder, split away assertions or change skip
  policy/CLI behavior; existing test names/commands/timeouts/labels/resource
  locks in `tests/CMakeLists.txt`/tools CMake stay identical.
- For a scenario with no covering assertion, write a focused test that fails
  before the fix if a product defect is found; if the scenario describes
  behavior already implemented, add a regression test only. If a genuine product
  defect is found, fix it minimally with the test and document it in ADR 0128.
  If a scenario describes intentionally future unimplemented behavior, do not
  fake a binding: record and resolve via a reviewed spec delta (with
  risk-tier/pattern review) rather than weakening critical traceability.
  **Documented minimal production defect fixes (ADR 0128):** closure work found
  and fixed only the following minimal defects, each with a focused test and
  ADR 0128 record: `Gauge::to_string()` `value_type` diagnostic
  (`include/nexigen/metrics/gauge.hpp`), `ResourceGroupConfig::from_json`
  hostile `cpus` preservation (`src/exec/control/platform_controls.cpp`),
  `CanMessage::validate()` rejection of `Remote` with CAN FD
  `bit_rate_switch` (`src/wire/can/can_message.cpp`), `nexigen-phmd`
  `lifecycle_diagnostics` cold-path naming (`tools/nexigen-phmd/main.cpp`),
  test-only chrono fault-injection hook (`include/nexigen/chrono/timestamp.hpp`,
  `src/chrono/utc_offset.cpp`), lock-free atomic stop flags for
  `nexigen-sm`/`nexigen-phmd` (`tools/nexigen-sm/main.cpp`,
  `tools/nexigen-phmd/main.cpp`), and shared runtime CPU-set conversion for the
  chrono host-domain probe and execution-manager affinity reset
  (`src/chrono/time_base_host_domain.cpp`,
  `src/exec/control/execution_manager_logging.cpp`). These fixes change no
  public API count, schema, contract or normal hot-path behavior.
- New test files must stay ≤1 500 lines (`check_test_size.py`), be added to
  existing executables where possible, and preserve `@scenario` uniqueness and
  static CTest-owner resolution (`gen_scenario_map.py --check`).
- After annotations, regenerate `quality/scenario-map.tsv` with
  `python3 cmake/gen_scenario_map.py --root .` (write mode) and run
  `--check`; no duplicate/unresolved/ambiguous annotations.

### D3 — Permanent 100 % critical policy and gate mechanics

- **Risk registry** (`quality/traceability-risk.tsv`): after all 103 critical
  capabilities reach 100 %, set every critical row floor to `100.0` and refresh
  its reason text to record the closed binding (e.g., "measured N/N scenarios
  bound; critical traceability closed"). Keep tier critical; do not lower or
  change standard/low floors except `--update-floors` raises.
- **Ratchet** (`quality/ratchet.tsv`): after archive/annotations,
  `--update-floors` raises `traceability.scenario tier:critical` to floor
  `100.0` while keeping target `100.0` date `2027-12-31`; global, module,
  standard/low rows raise to truncated measured shares (no lowering); gates
  remain 70 rows.
- **Gate policy** (`cmake/gen_scenario_map.py`):
  - require every `critical` risk row to have floor `100.0`; reporting
    `critical floor must be 100.00%, got <floor>` for any lower floor (even if
    measured is below 100 %, so unbound critical scenarios fail).
  - require any critical capability with unbound scenarios to fail immediately
    naming capability, measured share and unbound count, independent of the
    `2027-12-31` date (keep existing dated target diagnostics for compatibility).
  - `--update-floors`: ensure it can raise stale critical floors to `100.0`
    after closure and refuses to raise a critical floor to `100.0` while its
    measured share is below 100 %; after the one-time closeout, any critical
    row below 100 fails closed in both check and write modes. New critical
    capability with missing annotation/floor<100 fails risk/scenario-map gate.
  - preserve standard/low policy: standard/low rows can still have partial
    floors and 100 % target is forbidden; existing floor-ratchet/ADR behavior
    for standard/low remains.
- **Spec/risk policy:** add `quality/definition-of-done` ADDED requirement
  "Critical scenario binding is complete and permanent" (critical floor 100
  immediately, unbound critical scenario fails before 2027-12-31, new critical
  capability fully bound). Update docs/quality-gates description to match; ADR
  0128 records the policy superseding the temporary-floor allowance for
  critical capabilities.
- **Fixture updates:** update `cmake/gen_scenario_map.py --self-test`,
  `tests/quality/traceability_risk_test.py`,
  `tests/quality/traceability_floor_ratchet_test.py`,
  `tests/quality/scenario_map_soundness_test.py` and
  `tests/quality/quality_gates_docs_gate_test.py`: where fixtures tested
  partial floors or dated critical misses with critical floor 50/0, move
  partial-floor cases to `standard` tier or bind 100 % for critical fixtures;
  add explicit rejection tests for critical floor<100, unbound critical at
  floor 100, new critical capability with unbound scenario, and critical floor
  not lowerable via ADR override (or document existing override conflict and
  enforce floor 100 validation before baseline comparison). All quality tests
  must pass.

### D4 — New capability, closure test, ADR and documentation

- New capability spec `quality/critical-scenario-traceability`:
  5 requirements / 20 scenarios; traceability/risk row `standard` / `100.0`
  (measured 20/20) via `quality/traceability.tsv` and
  `quality/traceability-risk.tsv`.
- New `tests/quality/critical_scenario_traceability_test.py` (≤1 500 lines) with
  one `@scenario quality/critical-scenario-traceability#...` annotation per
  scenario and fixture/repo checks:
  - repository closure check: derive specs/map/risk, assert 103 critical
    capabilities at 100 %, 2 699/2 699 critical scenarios bound, zero unbound,
    all critical floors `100.0`, tier row `floor=100 target=100 date=2027-12-31`,
    49 zero-floor inventory closed, all 20 new scenarios bound;
  - fixture tests using temporary roots for critical floor<100, critical
    unbound at floor 100, new critical capability unbound/fully bound, duplicate
    or unresolved annotation, standard-tier partial floors still valid;
  - spec/test preservation guards (critical scenario heading snapshot unchanged,
    no expected test assertion/skip/CTest metadata regression);
  - docs/ADR/quality-gates summary checks.
  Register in `tests/CMakeLists.txt` in both Python branches as
  `nexigen_critical_scenario_traceability_test` (label `quality`, timeout 300,
  `SKIP_RETURN_CODE 77` fallback). No new production CTest executable expected;
  if new tests are added to existing executables, update their source lists only.
- Add ADR 0128 `docs/adr/0128-critical-traceability-closure.md` (Accepted,
  2026-12-28): baseline inventory, 49 zero-floor/17-partial mapping, total 941
  annotations/added tests/gaps, existing-test-first policy, permanent critical
  policy, rejected alternatives (re-tiering, delaying to 2027-12-31, auto-adding
  fake bindings/removing scenarios, weakening tests), verification.
  Add `docs/adr/README.md` row. Update `quality/traceability.tsv` owner rows
  for new test and capability; refresh `quality-gates.md` generated summary via
  `python3 cmake/check_quality_gates_docs.py --root . --write`; update
  `docs/agents/quality-gates.md`, architecture/overview/brief/Russian docs as
  needed, `CHANGELOG.md`, `expected-facts.tsv` and archive closeout facts.

### D5 — Facts, archive closeout and verification

- Active change `expected-facts.tsv`: before matches current facts (19, 553,
  500, 53, 283, 23, 245, 1 916, 5 856, 126, 418); after:
  capabilities 246, requirements 1 922 (+5 new capability +1 definition-of-done),
  scenarios 5 878 (+20 +2), ADRs 127 (+ADR 0128), archived changes 419;
  modules/headers/source_cpp/cli unchanged.
- On archive: regenerate `quality/scenario-map.tsv`; run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` (raises all
  stale/all critical floors to 100.0, no lowering; expected global floor
  `68.03` for 3 999 / 5 878 = 68.03 %, `tier:critical` 100.0); refresh facts
  using `check_architecture_docs.py --root . --write`; record archive fact
  corrections if needed with
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor close-critical-traceability --date 2026-12-28` (ADR 0127
  ledger, check mode read-only); update `check_quality_gates_docs.py --write`;
  run strict OpenSpec validation for active/specs/archived.
- Validate:
  `python3 cmake/gen_scenario_map.py --root . --check` reports
  `tier:critical 100.00%`, `capabilities_below_floor 0`, zero unbound critical;
  `check_traceability.py`, `check_ratchet.py`, new closure test, updated
  self-tests/fixtures, all static gates, docs links/spec consistency/facts,
  targeted/full quality CTests, sequential `scripts/validate.sh --tier ci
  --j 64`, canonical eight-cell `scripts/run-test-matrix.sh -j 64`, and both
  coverage tiers (floors preserved). No production C++/header/schema/contract
  change beyond the documented minimal defect fixes under D2/ADR 0128; no
  Doxygen/Mermaid change (no public header/architecture change).

## Risks / Trade-offs

- **941 annotations across many suites is a large mechanical change** →
  module-by-module audit with explicit closure inventory, assertion-level
  placement, no bulk header lists; each module task verifies `gen_scenario_map
  --check` and targeted suite; review diff for assertion/skip/CTest integrity.
- **Risk of fake or shallow bindings to hit 100 %** → require every annotation
  next to a real assertion; existing-test-first audit table; new tests for real
  gaps; no spec/check deletion; ADR records dispositions; closure test checks
  heading counts and binding resolution.
- **Stricter critical floor policy breaks existing fixtures/self-tests** →
  update all known fixtures together (`gen_scenario_map --self-test`,
  `traceability_risk_test.py`, `traceability_floor_ratchet_test.py`,
  `scenario_map_soundness_test.py`, `quality_gates_docs_gate_test.py`), move
  partial-floor cases to standard tier, run full quality test set.
- **Floor/update transition inside one change** → implement gate/update-floors
  ordering so `--update-floors` can raise stale critical floors only after
  measured 100 %, then enforce floor=100 in check/write; no intermediate
  lowering; verify with temp fixtures.
- **Archive facts drift** → use ADR 0127 corrections ledger
  (`record_archive_fact_corrections.py --write --successor ... --date ...`)
  rather than hand-editing old archive files; check-mode read-only and fails
  closed.
- **Some unimplemented/future critical scenario might be found** → do not fake
  an annotation or silently delete; record explicit reviewed spec delta or
  defect fix + test, document in ADR 0128; escalate if policy/disposition
  requires a scope decision.

## Migration Plan

1. Snapshot baseline critical headings, test owners, check counts/CTest
   metadata and risk floors; implement gate policy and fixture updates in
   parallel with module annotation waves (annotations do not change production
   behavior).
2. Close annotations/tests module by module, regenerate scenario map after each
   wave; close all 49 zero-floor + 17 partial capabilities; verify critical
   100 % locally before policy enforcement (or use policy-aware `--update-floors`
   to set floors 100 once measured 100).
3. Add ADR 0128, new capability/test, docs, expected facts; run static gates +
   quality tests + CI tier; archive closeout (update floors/map/facts/ledger/
   summaries), then re-run final static gates, coverage tiers and canonical
   eight-cell matrix. Rollback is revert of the change commits; no runtime data
   migration needed.

## Open Questions

- None; closure is implementation work (annotation/gap audit) with an explicit
  fallback for genuine spec errors/defects recorded in ADR 0128.
