# Proposal

## Why

Critical scenario traceability is closed at 100 % (ADR 0128), while standard
zero-bound traceability remains the largest behavior-bearing gap: on clean
`HEAD d18aa5d3` the scenario map binds **4 123 / 5 909 = 69.77 %**, with
**39 standard-tier capabilities at floor `0.0` carrying 658 unbound scenarios**
(plus 250 unbound scenarios in partially bound standard capabilities and 878
unbound low-tier scenarios). All 79 zero-bound capabilities already map to
registered test owners in `quality/traceability.tsv`, so the standard
zero-bound gap is mostly missing assertion-level `@scenario` bindings and a few
focused tests, not missing suites.

Closing the 39 standard zero-bound capabilities raises the existing corpus to
**4 781 / 5 909 = 80.91 %** globally and **1 864 / 2 114 = 88.17 %** for
`tier:standard`, without production behavior changes or floor relaxation. The
work also forces one bounded tooling fix: `recorder/export` (47 scenarios) has
its CLI assertions in `tools/nexigen-export/` outside the current
`tests/` and `tools/*/tests/` annotation roots and omits its export-CLI test
owners from `quality/traceability.tsv`.

## What Changes

- **Bind all 658 unbound scenarios of the 39 standard zero-bound capabilities**
  listed below (`app/telemetry-layout`, `chrono/*`, `core/*`,
  `diagnostics/*`, `exec/*`, `hw/can/virtual-bus`, `logging/*`, `metrics/*`,
  `recorder/*`, `tools/can-support`, `tracing/*`). Existing tests are annotated
  first; focused tests are added only for scenarios without a covering
  assertion; no pre-existing assertion, skip, ordering, CTest metadata or spec
  contract is weakened or removed.
- **Extend tool-local annotation scanning soundly.** Update
  `cmake/gen_scenario_map.py` so registered tool-local test sources outside
  `tests/` and `tools/*/tests/` (starting with `tools/nexigen-export/`'s C++
  and shell test sources) resolve through the existing CMake CTest-owner index,
  failing closed on ambiguous/unresolved scanned sources; update the
  `recorder/export` test-owner row to include the export CLI test owner(s)
  actually annotated and add fixture coverage for the new scanner path.
- **Raise and lock traceability floors.** Refresh the 39 standard capability
  risk rows to floor `100.0` with current `N/N` reasons and run
  `gen_scenario_map.py --update-floors` so the global, module, `tier:standard`,
  `tier:low` (only if affected by new low-tier guardrail scenarios) and
  per-capability floors equal truncated measured shares without lowering any
  floor; keep `tier:standard`/`tier:low` targets below 100 % and preserve the
  permanent critical 100 % policy.
- **Add closure guardrails and evidence.** Add capability
  `quality/standard-scenario-traceability` (5 requirements / 20 scenarios), add
  the zero-floor standard closure requirement to `quality/definition-of-done`
  (1 requirement / 2 scenarios), add
  `tests/quality/standard_scenario_traceability_test.py` (≤1 500 lines, bound
  to all 22 new scenarios, registered in both Python CTest branches), add
  ADR 0142, refresh the generated quality-gates summary and active facts/docs,
  and refresh `CHANGELOG.md`.
- **No production/API/schema/contract change is planned.** If the closure audit
  uncovers a real product defect, fix it minimally with a focused test and an
  explicit reviewed spec delta recorded in ADR 0142.

Baseline facts on clean `HEAD d18aa5d3`: 18 modules, 534 headers (480 public +
54 `detail/`), 276 `source_cpp`, 22 CLI tools, 250 capabilities, 1 922
requirements, 5 909 scenarios, 140 ADRs, 435 archived changes; scenario map
4 123 / 5 909 = 69.77 %, 16 `traceability.scenario` ratchet rows, 250 risk rows
(103 critical / 97 standard / 50 low), standard tier 1 206 / 2 114 = 57.05 %
(floor 57.04), 39 standard zero-bound capabilities (658 scenarios), low tier
218 / 1 096 = 19.89 %, critical 2 699 / 2 699 = 100.00 %.

## Capabilities

### New Capabilities

- `quality/standard-scenario-traceability`: closure of the 39 baseline
  standard zero-bound capabilities (658 scenarios), existing-test-first
  annotation integrity, sound tool-local test-source scanning, ratcheted
  standard/global floors, and closure fixture/evidence policy.

### Modified Capabilities

- `quality/definition-of-done`: add the requirement that standard zero-bound
  scenario binding closure is complete and ratcheted (39 capabilities at floor
  100.0, standard/global floors raised without lowering, unbound regression
  fails through the scenario-map/floors gates).

## Impact

- **Performance/latency/memory:** no production hot-path, latency or
  allocation impact. `@scenario` annotations are comments in test sources;
  new focused tests extend existing test suites where possible and affect only
  test-cycle time, which must remain within the recorded budgets. New
  `quality/standard-scenario-traceability` specs cover test/gate behavior, not
  runtime code; no production header or `src/` change is expected.
- **Code/tests:** test annotations and focused tests across `app`, `chrono`,
  `core`, `diagnostics`, `exec`, `hw`, `logging`, `metrics`, `recorder`,
  `tools`, and `tracing` existing suites; new Python closure/fixture test and
  CTest registration; `cmake/gen_scenario_map.py` tool-local source scanning
  and self-test fixtures; `quality/traceability.tsv` owner update for
  `recorder/export`; possible ADDED/MODIFIED capability deltas only if the
  audit finds a real spec or product defect.
- **Contracts/schemas/dependencies:** unchanged (no public headers, JSON
  schemas, platform contracts, build budgets or third-party dependencies).
- **Quality registries/docs:** `quality/traceability-risk.tsv`,
  `quality/scenario-map.tsv`, `quality/ratchet.tsv`, generated
  `docs/agents/quality-gates.md` summary, ADR 0142 + ADR index,
  `CHANGELOG.md`, architecture/overview/brief facts and archive closeout
  corrections as required. Expected post-archive state: capabilities
  `250 -> 251`, requirements `1 922 -> 1 928`, scenarios `5 909 -> 5 931`,
  ADRs `140 -> 141`, archived changes `435 -> 436`; bound map
  `4 803 / 5 931 = 80.98 %` globally, `tier:standard` `1 884 / 2 134 = 88.28 %`,
  `tier:low` `220 / 1 098 = 20.03 %`, `tier:critical` `2 699 / 2 699 = 100.00 %`.
