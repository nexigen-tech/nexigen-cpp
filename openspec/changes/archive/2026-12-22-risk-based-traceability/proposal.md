# Proposal

## Why

Scenario traceability currently applies one flat rule to every capability:
`quality/ratchet.tsv` requires a global and per-module floor plus a 100 %
target dated `2027-03-31` for all 13 staged module scopes, and
`cmake/gen_scenario_map.py` hard-codes that every target stays 100 %. The
measured tree shows why that policy is neither honest nor risk-focused:

- `quality/scenario-map.tsv` binds **1 478 / 4 387 scenarios = 33.69 %**
  (global floor 33.69, residual 2 909, 67 ratchet gates);
- **166 of 198 capabilities have zero bound scenarios** and only **28
  capabilities are fully bound**, while the remaining 2 909 unbound scenarios
  sit mostly in low-risk docs, examples, UI viewers and internal tooling;
- 13 of 24 top-level modules have a staged floor; 11 have no traceability
  floor at all, and several of those (for example `sm`, `phm`, `wire`,
  `contracts`) have 0 % bound;
- a blanket 100 % target by `2027-03-31` forces either massive mechanical
  annotation of low-risk scenarios or a silent target miss; it does not
  distinguish safety, real-time and external-contract capabilities from
  presentation and tooling scenarios.

The repository needs a risk-tiered policy that keeps shrink-only floors for
every capability, makes 100 % binding a real dated obligation for critical
capabilities, and removes the blanket 100 % target for standard and low-risk
capabilities. This is a quality-policy and tooling change: no production
behavior, API, header, target, test removal or floor lowering.

Baseline on clean `HEAD ab99ec58` (after `zero-header-size-budget`, ADR 0090):
19 modules, 604 headers (549 public + 55 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 534 requirements, 4 387 scenarios, 89 ADRs,
373 archived changes; `quality/scenario-map.tsv` 1 478 / 4 387 = 33.69 %
(floor 33.69, residual 2 909); 67 ratchet gates.

## What Changes

- **Add a per-capability risk registry.** Add
  `quality/traceability-risk.tsv` with header
  `# capability<TAB>tier<TAB>floor<TAB>reason`, one row for each of the 198
  capabilities. Every row carries a tier (`critical`, `standard` or `low`), a
  shrink-only scenario-binding floor percentage and a non-empty reason.
  Missing, duplicate, unknown-capability, malformed or invalid-tier rows fail.
- **Define the risk policy.**
  - `critical`: safety, real-time hot path, wire/transport contract or
    supervision/lifecycle capability; it carries a 100 % target dated
    `2027-12-31` and must bind every scenario by that date; its per-capability
    floor never decreases.
  - `standard`: behavior-bearing capability; its floor never decreases and it
    carries no 100 % target (floor-only, plus sampled review).
  - `low`: examples, viewers/presentation, documentation and internal quality
    tooling; floor-only, no 100 % target.
  - Every capability keeps a per-capability shrink-only floor (0 for currently
    unbound capabilities) so no capability can silently lose existing
    bindings.
- **Extend the scenario-map gate and ratchet.**
  - `cmake/gen_scenario_map.py` validates the risk registry, computes global,
    module, tier and per-capability shares, enforces per-capability floors and
    tier floors, rejects a 100 % target on `tier:standard`/`tier:low`, requires
    `tier:critical` to target 100 %, and enforces a dated target once its date
    has passed (deterministic `--today` hook for tests). It no longer hard-codes
    `target == 100` for every scope.
  - `quality/ratchet.tsv` keeps all existing global and module floors
    byte-identical, changes existing module targets to their floor with no date
    (the blanket 100 % target is retired by ADR 0091), raises the global floor
    after archive to the measured share and adds three tier rows:
    `tier:critical` (floor measured, target 100, date `2027-12-31`),
    `tier:standard` (floor measured, target = floor, date `-`) and
    `tier:low` (floor measured, target = floor, date `-`). Ratchet gates rise
    67 -> **70**.
  - `quality/scenario-map.tsv` is regenerated after archive:
    1 478 -> **1 485 / 4 394 = 33.80 %** (floor 33.79, residual 2 909).
- **Tests and spec delta.** Modify the existing
  `quality/definition-of-done` requirement
  `Capabilities are bound to tests and scenario binding ratchets` (13
  scenarios: 6 existing kept, 7 added; net +7 scenarios) and add
  `tests/quality/traceability_risk_test.py` with one annotation per new
  scenario, registered as CTest `nexigen_traceability_risk_test` in both
  Python-present and Python-absent branches. Extend
  `gen_scenario_map.py --self-test` and update
  `tests/quality/scenario_map_soundness_test.py` fixtures for the required
  risk registry.
- **Record and document.** Add ADR **0091** (Accepted, 2026-12-22) recording
  the baseline, tier criteria, initial classification counts, floor/target
  values, rejected alternatives, measured share and verification; update
  `docs/agents/quality-gates.md`, `CHANGELOG.md`, generated facts and Russian
  overview `.doc`, and append-only archive fact amendments.
- **No production behavior, API, header, target, threshold or floor
  lowering:** no `include/`, `src/`, `tools/`, examples or benchmarks edit; no
  new compiled CMake target; no existing floor lowered; no test removed; no
  scanner-root expansion.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: MODIFIED requirement
  `Capabilities are bound to tests and scenario binding ratchets` adding the
  risk registry, tier policy, per-capability floors, critical 100 % dated
  target and non-critical target rules (13 scenarios; existing requirement
  count unchanged, scenario count +7 after archive).

## Impact

- **Performance, latency, memory:** tooling-only change. Zero runtime effect
  (0 ns, 0 bytes) and no production binary layout change; the gate and
  registry checks are cold Python/TSV work without a compiler or build tree.
- **Tooling/tests:** new `quality/traceability-risk.tsv` (198 rows);
  `cmake/gen_scenario_map.py` (registry loading, tier shares, per-capability
  floors, dated-target enforcement, updated self-test fixtures);
  `quality/ratchet.tsv` (3 new tier rows, global floor raised, module targets
  to floor-only); new `tests/quality/traceability_risk_test.py` and two
  Python CTests in `tests/CMakeLists.txt`; fixture updates in
  `tests/quality/scenario_map_soundness_test.py`; regenerated
  `quality/scenario-map.tsv`. No new compiled target.
- **Specs/docs/records:** `quality/definition-of-done` delta;
  `docs/adr/0091-risk-based-traceability.md` + `docs/adr/README.md`;
  `docs/agents/quality-gates.md`; `CHANGELOG.md`; generated facts regions and
  Russian overview `.doc`; append-only `amendment.md` entries for changed
  facts.
- **Gates:** `openspec validate risk-based-traceability --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (after archive 1 485 / 4 394 = 33.80 %, floor 33.79, 70 gates);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 tests/quality/traceability_risk_test.py`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`; targeted quality tests; canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage tiers with
  `-j 64` because `tests/CMakeLists.txt` and the spec/test flow change.
- **Expected facts after archive:** modules 19; headers 604 (549 public + 55
  detail); `source_cpp` 249; CLI tools 20; capabilities 198; requirements
  **1 534 (unchanged)**; scenarios **4 387 -> 4 394**; ADRs **89 -> 90**;
  archived changes **373 -> 374**.
