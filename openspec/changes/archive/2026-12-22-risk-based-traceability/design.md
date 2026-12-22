# Design

## Context

See `proposal.md` — Why. The baseline is clean `HEAD ab99ec58` (after
`zero-header-size-budget`, ADR 0090): 19 modules, 604 headers (549 public +
55 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 534
requirements, 4 387 scenarios, 89 ADRs, 373 archived changes;
`quality/scenario-map.tsv` holds **1 478 / 4 387 = 33.69 %** bound (global
floor 33.69, residual 2 909), 67 ratchet gates. `quality/ratchet.tsv` has 14
`traceability.scenario` rows: the global scope `-` and 13 module scopes, all
with target 100 % and `2027-03-31` (except `synchro` at 100 % with `-`).
`cmake/gen_scenario_map.py` hard-codes that every target must be 100 % and
does not enforce a target date once it has passed.

Measured distribution on the baseline:

- 198 capabilities, 4 387 scenarios; 1 478 bound;
- **28 capabilities at 100 %** (for example `core/result`, `com/event-system`,
  `com/publish-subscribe`, `synchro/*`, `canopen/core`, `canopen/decoders`,
  `hw/can/transport`, `exec/process-supervision`, `recorder/raw-storage`,
  `logging/multi-producer`, `metrics/metric-provider`, `chrono/time-base`,
  `app/runtime`, `tracing/tracer-provider`);
- **166 capabilities at 0 %**; only 32 capabilities have any binding;
- module shares range from 0 % (`sm`, `phm`, `wire`, `contracts`,
  `diagnostics`, `logview`, `videoview`, `examples`, `tools`, `quality`) to
  100 % (`synchro`, `packaging`), with the 13 staged floors covering 13
  top-level modules.

The fast quality gates must stay build-free and deterministic. The scenario
map schema (five tab-separated columns), scanner roots (`tests/` and
`tools/*/tests/`) and owner resolution stay unchanged.

## Goals / Non-Goals

**Goals:**

- Give every capability one explicit risk tier and a shrink-only per-capability
  scenario-binding floor in one tracked registry.
- Make 100 % scenario binding a real dated obligation for `critical`
  capabilities, and remove the blanket 100 % target for `standard` and `low`
  capabilities without lowering any existing floor.
- Make the scenario-map gate enforce per-capability floors, tier rules and
  dated targets, and report global, module, tier and per-capability shares.
- Preserve all 13 existing module floors and the global floor's shrink-only
  ratchet; record target changes and tier classification in ADR 0091.
- Modify one existing `quality/definition-of-done` requirement (+7 scenarios)
  and add fixture tests for every new failure mode.

**Non-Goals:**

- No production `include/`/`src/`/`tools/`/examples/benchmarks` edit, no new
  compiled target, no test removal/relaxation, no coverage exclusion, no
  budget or threshold floor lowering, no scanner-root expansion.
- No automatic risk inference from file paths or names: tiers are explicit,
  reviewed rows with reasons.
- No new audit registry/gate in this change; sampled review of `standard`/`low`
  capabilities is a documented release-checklist practice recorded in the ADR
  and quality-gates page, not a new automated artifact.
- No new capability path: the requirement already lives in
  `quality/definition-of-done`.

## Decisions

### D1. Per-capability risk registry

Add `quality/traceability-risk.tsv`:

```tsv
# capability	tier	floor	reason
core/result	critical	100.0	core result contract; all 24 scenarios bound
...
```

- Exactly one row per capability under `openspec/specs/**/spec.md`; row count
  equals the 198 capabilities.
- `tier` is one of `critical`, `standard`, `low`; any other value fails naming
  capability and tier.
- `floor` is a percentage in `[0, 100]`, parsed like the ratchet percentages
  and reported to two decimals; measured share below floor fails naming
  capability, measured share and floor. Floors are shrink-only: a new lower
  value needs the same ADR discipline as `quality/ratchet.tsv`; no row may be
  removed while the capability exists.
- `reason` is a non-empty, tab-free rationale; malformed rows, duplicates,
  missing capabilities and stale rows naming a capability absent from the
  specs fail with deterministic diagnostics.
- Initial floors are the truncated measured per-capability share on the
  baseline (0 for the 166 unbound capabilities, 100 for the 28 fully bound
  ones, truncated share for the 4 partially bound capabilities). Floors may be
  raised in the same change if a capability gains bindings; they are never
  rounded up above the measured share.

### D2. Tier policy and classification

Tier criteria, applied per capability (not per module):

- **`critical`** — safety, real-time hot path, wire/transport contract, or
  supervision/lifecycle/failure semantics. Examples of the intended area
  include `core/result`, `core/runtime-boundary`, `core/spsc-ring-buffer`,
  `wire/*`, `contracts/shared-contracts`, `com/e2e`, `com/event-system`,
  `com/publish-subscribe`, `com/waitset`, `synchro/*`, `canopen/*`, `phm/*`,
  `sm/*`, `hw/can/transport`, `hw/can/bus`, `exec/process-supervision`,
  `exec/admission-control`, `exec/state-client`, `recorder/raw-storage`,
  `logging/multi-producer`, `logging/spam-protection`, `metrics/metric-provider`,
  `chrono/time-base`. The final row-by-row classification and exact tier
  totals are recorded in ADR 0091; a capability is never `critical` merely
  because it is currently at 100 %.
- **`standard`** — behavior-bearing capabilities with user-visible or
  operational contracts that are not safety/real-time critical (for example
  settings, diagnostics, sinks, daemons, format/serialization surfaces and
  tool-support behavior).
- **`low`** — examples, viewers/presentation, documentation, quality-tooling
  and other low-risk surfaces whose unbound scenarios do not carry a 100 %
  obligation.

Policy:

- `critical` capabilities carry a 100 % target dated **`2027-12-31`**. Before
  that date the gate enforces their per-capability floor and tier floor; at or
  after the date every critical capability must have 100 % bound scenarios
  (fail naming each capability, bound share and unbound count).
- `standard` and `low` capabilities keep shrink-only floors and have **no
  100 % target**: their tier rows use target equal to floor and no target date
  (`-`). A `tier:standard` or `tier:low` row with target 100 fails.
- A tier row with a target above its floor must carry a target date; if the
  date has passed and the measured share is below target, the gate fails naming
  scope, measured share, target and date. `--today YYYY-MM-DD` overrides the
  clock for deterministic fixtures.

### D3. Scenario-map gate changes (`cmake/gen_scenario_map.py`)

- Load and validate `quality/traceability-risk.tsv` against the capability
  specs; merge its floors with the existing scenario map and `traceability.tsv`
  owner checks. Risk validation errors are emitted with the existing
  `scenario:` diagnostic prefix and make the gate exit non-zero without
  writing in `--check` mode.
- Replace the hard-coded `target must stay 100%` rule for global/module scopes
  with the ratchet grammar: `target >= floor`; `target > floor` requires an
  ISO target date; a target date in the past requires `measured >= target`.
  Keep the existing unknown-scope, duplicate-scope, malformed-row and
  `--check` read-only behavior.
- Add `tier:critical`, `tier:standard` and `tier:low` scopes. A scope is a
  known module (from the capability first path segment) or a known tier.
  `tier:critical` must have `target == 100.0`; `tier:standard` and
  `tier:low` must have `target < 100.0`. The global row (`-`) remains a floor
  row and is not restricted to 100 %.
- Report in the summary line the global share, the three tier shares and the
  number of capabilities below their per-capability floor (all zero on a green
  tree); `--check` stays read-only and writes nothing on validation errors.
- Add `--today YYYY-MM-DD` (default `date.today()`), used by target-date
  expiry checks and self-tests so fixtures never depend on wall-clock time.

### D4. Ratchet rows and floor preservation

`quality/ratchet.tsv` after the change:

- all 14 existing `traceability.scenario` rows keep their **floor** values
  byte-identical (global 33.69 before archive, 13 module floors unchanged);
- existing global and module rows become floor-only: target = floor,
  target_date `-`, ADR reference `0091-risk-based-traceability.md` (the
  target reduction is recorded in ADR 0091; `check_ratchet.py` permits it
  because the ADR names `traceability.scenario`);
- add three rows with ADR `0091-risk-based-traceability.md`:
  - `tier:critical` — floor = truncated measured critical share on the
    baseline, target `100.0`, target_date `2027-12-31`;
  - `tier:standard` — floor = truncated measured standard share, target =
    floor, target_date `-`;
  - `tier:low` — floor = truncated measured low share, target = floor,
    target_date `-`;
- after archive, raise the global floor from 33.69 to the truncated measured
  share **33.79** (1 485 / 4 394 = 33.7961 %, reported 33.80 %), residual
  2 909; all module and tier floors stay unchanged except the measured initial
  values recorded at implementation. Total ratchet rows: 67 -> **70**.

The per-capability floors live in `quality/traceability-risk.tsv`, not in the
ratchet file, to keep the 198-row registry reviewable; both are shrink-only
and both are validated by the scenario-map gate.

### D5. Spec delta, tests and fixture updates

- `quality/definition-of-done` delta is a MODIFIED requirement
  `Capabilities are bound to tests and scenario binding ratchets` (body 498
  characters, under the 500-character hygiene limit) with 13 scenarios: keep
  `Unmapped capability fails`, `Dangling test identifier fails`,
  `Scenario share falls`, `Per-module staged floor falls`,
  `Declared target is reached`, `Duplicate scenario heading fails`; add `Critical
  capability misses a scenario`, `Missing risk tier fails`, `Unknown risk tier
  fails`, `Stale risk row fails`, `Per-capability floor falls`, `Dated target
  is missed`, `Standard or low tier cannot target 100%`.
  Requirement count stays 1 534; scenarios rise 4 387 -> **4 394** (+7) at
  archive.
- Add `tests/quality/traceability_risk_test.py` (fixture trees only, never
  mutates the repository) with one `# @scenario
  quality/definition-of-done#<heading>` annotation beside each of the 7 new
  scenarios and positive/negative assertions for registry validation,
  per-capability floors, tier rules, dated-target expiry and target-100
  rejection for standard/low tiers. Register it as CTest
  `nexigen_traceability_risk_test` in both Python-present and Python-absent
  branches of `tests/CMakeLists.txt` (existing skip-return-77 pattern); no
  compiled target.
- Extend `gen_scenario_map.py --self-test` fixtures to create a valid risk
  registry and tier rows; add cases for missing/unknown/stale/duplicate risk
  rows, per-capability floor failure, critical target requirement, standard/
  low target-100 rejection and expired dated target with `--today`.
- Update `tests/quality/scenario_map_soundness_test.py` fixture roots to write
  a valid `quality/traceability-risk.tsv` for their capabilities so existing
  soundness scenarios keep passing.

### D6. Records, docs and archive closeout

- Add `docs/adr/0091-risk-based-traceability.md` (Accepted, 2026-12-22,
  after ADR 0090) recording the baseline distribution, tier criteria, initial
  per-tier counts and floors, target revision rationale (`2027-12-31` for
  critical; no 100 % target for standard/low), rejected alternatives (flat
  100 % target, module-only tiers, prose-only policy, immediate 100 % for all
  critical capabilities with no transition, removing module/global floors,
  automatic path-based tier inference) and final verification. Add its row to
  `docs/adr/README.md`.
- Update `docs/agents/quality-gates.md` Scenario binding section for the risk
  registry, tier scopes, per-capability floors, dated targets and current
  state after archive; update `quality/traceability.tsv` note for
  `quality/definition-of-done`; add `CHANGELOG.md` Unreleased entry; refresh
  generated facts regions with `check_architecture_docs.py --root . --write`
  twice; regenerate `docs/project-overview-rus.doc`.
- Archive closeout order: pre-archive gates pass with 1 478 / 4 387 = 33.69 %
  and 70 ratchet gates; add ADR 0091 and archive the change (merging the
  modified requirement); regenerate `quality/scenario-map.tsv` in write mode
  to 1 485 rows (7 new scenario annotations); raise the global floor to 33.79
  and set the tier/global/module rows per D4; refresh facts and verify:
  19 modules, 604 headers (549 + 55), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 534, scenarios 4 387 -> 4 394, ADRs
  89 -> 90, archived changes 373 -> 374. Append same-commit `amendment.md`
  entries to all predecessor archives with `expected-facts.tsv` for changed
  actual facts (`scenarios: 4394`, `adrs: 90`, `archived_changes: 374`, plus
  any earlier corrections still required). While the change is active,
  `expected-facts.tsv` `before` must equal computed facts; if ADR 0091 is
  added before archive, rebase `before` `adrs` 89 -> 90 (after stays 90).
