# ADR 0091: Risk-based traceability — per-capability tiers, floors and dated targets

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `risk-based-traceability`
- **Decision:** Replace the blanket 100 % scenario-binding target for every
  capability with an explicit risk-tiered policy recorded in
  `quality/traceability-risk.tsv` (one row per capability: `tier`, shrink-only
  `floor`, `reason`) and enforce it in `cmake/gen_scenario_map.py`. Every
  capability is `critical` (85), `standard` (62) or `low` (51); every
  capability keeps a per-capability floor (initial truncated measured share:
  100.0 for the 28 fully bound capabilities, 0.0 for the 166 unbound ones and
  20.51 / 21.42 / 36.0 / 12.9 for the four partially bound ones).
  `critical` carries a 100 % target dated `2027-12-31`; `standard` and `low`
  are floor-only with no 100 % target. `quality/ratchet.tsv` keeps all 14
  existing `traceability.scenario` floors byte-identical, turns the global and
  13 module rows into floor-only rows (`target = floor`, date `-`) and adds
  `tier:critical` (floor 50.05, target 100.0, `2027-12-31`), `tier:standard`
  (floor 25.34, target 25.34, `-`) and `tier:low` (floor 15.91, target 15.91,
  `-`), raising ratchet gates 67 → 70. The scenario-map gate validates the
  registry, computes global/module/tier/per-capability shares, enforces
  per-capability and tier floors, rejects 100 % targets for `standard`/`low`,
  requires a 100 % target for `critical`, and enforces dated targets with a
  deterministic `--today` hook. No production code, API, header, compiled
  target, threshold, floor lowering, coverage exclusion or test removal.
- **Gates:** `openspec validate risk-based-traceability --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` (pre-archive 1 478 /
  4 387 = 33.69 % with 70 gates; post-archive 1 485 / 4 394 = 33.80 % with
  floor 33.79), `python3 cmake/check_traceability.py --root .` and
  `--self-test`, `python3 tests/quality/traceability_risk_test.py`,
  `python3 tests/quality/scenario_map_soundness_test.py`,
  `python3 cmake/check_ratchet.py --root .` (70 gates),
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/report_test_cycle.py --self-test`,
  `scripts/run-quality-gates.sh`, targeted quality CTests, both coverage tiers
  with `-j 64`, canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`, and archive-fact checks.

## Context

### Baseline

Baseline on clean `HEAD ab99ec58` (after `zero-header-size-budget`, ADR 0090):
19 modules, 604 headers (549 public + 55 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 534 requirements, 4 387 scenarios, 89 ADRs and 373
archived changes. `quality/scenario-map.tsv` bound **1 478 / 4 387 scenarios =
33.69 %** (global floor 33.69, residual 2 909), with 67 ratchet gates:
14 `traceability.scenario` rows (global `-` and 13 module scopes), all
targeting 100 % dated `2027-03-31` except `synchro` at 100 % with `-`.

The distribution exposed the policy gap:

- 166 of 198 capabilities had zero bound scenarios and only 28 were fully
  bound; 4 were partially bound (`quality/architecture-facts` 8/39 = 20.51 %,
  `quality/definition-of-done` 15/70 = 21.42 %,
  `quality/header-cost` 9/25 = 36.0 %, `quality/module-layering` 4/31 =
  12.9 %);
- 13 of 24 top-level modules had a staged floor; 11 had no floor at all and
  several (for example `sm`, `phm`, `wire`, `contracts`) were at 0 %.

A blanket 100 % target made every low-risk example, viewer and internal
tooling scenario equal to safety, real-time hot-path, wire-contract and
supervision capabilities, while the remaining 2 909 unbound scenarios sat
mostly in those low-risk areas.

## Decision

### D1. Risk registry and tier criteria

`quality/traceability-risk.tsv` is a strict four-column tab-separated registry
with header `# capability<TAB>tier<TAB>floor<TAB>reason`, exactly one row per
capability under `openspec/specs/**/spec.md` (198 rows). Validation rejects a
missing/malformed header, wrong field count, surrounding/trailing whitespace,
empty capability, unknown tier, malformed or out-of-range floor, missing
reason, duplicate row, missing capability and stale row; diagnostics name the
row/line, capability and invalid tier/floor. Tiers are assigned by explicit
reviewed criteria, never inferred from paths or current share:

- **`critical` (85 capabilities, 953 / 1 904 scenarios bound = 50.05 %):**
  safety, real-time hot-path, wire/transport contract, or
  supervision/lifecycle/failure semantics. This includes `core/result`,
  `core/runtime-boundary`, `core/spsc-ring-buffer`, `core/integrity`,
  `core/affinity`, `core/thread-management`, `core/worker-thread`,
  `core/worker-tuning`, `core/sink-plumbing`, `wire/*`,
  `contracts/shared-contracts`, `com/e2e`, `com/event-system`,
  `com/publish-subscribe`, `com/waitset`, `com/field`, `com/request-response`,
  `com/service-management`, `synchro/*`, `canopen/*`, `phm/*`, `sm/*`,
  `chrono/time-base`, `chrono/provider`, `chrono/stamp-source`,
  `chrono/time-sync`, `chrono/timestamp`, `chrono/worker`, `hw/can/bus`,
  `hw/can/transport`, `hw/can/client`, the lifecycle/failure `exec/*`
  capabilities, `recorder/raw-storage`, `recorder/telemetry-capture`,
  `logging/multi-producer`, `logging/spam-protection`, `logging/log-record`,
  `logging/logger-quiescence`, the `metrics` hot-path instruments and
  `metrics/metric-provider`, and the `tracing` hot-path capability set.
- **`standard` (62 capabilities, 349 / 1 377 scenarios bound = 25.34 %):**
  behavior-bearing user-visible or operational capabilities that are not
  safety/real-time critical: settings, diagnostics, sinks, daemons,
  format/serialization surfaces, CLI/policy behavior and tool-support
  behavior (for example `app/application`, `app/command-line`,
  `diagnostics/*`, `logging/file-logger`, `metrics/metric-sinks`,
  `recorder/export`, `tools/can-support`, `packaging`).
- **`low` (51 capabilities, 176 / 1 106 scenarios bound = 15.91 %):**
  examples, viewers/presentation, documentation and internal quality-tooling
  surfaces (`examples*`, `logview/*`, `videoview/*`, `hw/can/viewer*`,
  `quality/*`, `hub/web-ui`, compile-surface/structural policy capabilities
  and `*/examples` capabilities).

Each floor is the truncated measured baseline share for that capability
(`floor(value)` at two decimal places): 28 rows at 100.0, 166 rows at 0.0,
and the four partial rows 20.51, 21.42, 36.0 and 12.9. Measured share below
the registered floor fails naming capability, measured share and floor; floors
are shrink-only and require ADR/review discipline to lower, and no row may be
removed while the capability exists.

### D2. Tier policy and targets

- `critical` capabilities target 100 % dated `2027-12-31`. Before that date
  the gate enforces their per-capability floor and the `tier:critical` floor;
  at or after the date every critical capability must have 100 % bound
  scenarios, failing with capability, measured share and unbound count.
- `standard` and `low` capabilities are floor-only with no 100 % target;
  their tier rows use `target = floor` and no date (`-`). A `tier:standard` or
  `tier:low` row with target 100 is rejected (must be below 100 %).
- `tier:critical` must target 100 %. Any scope with `target > floor` requires
  an ISO `YYYY-MM-DD` target date; once the date has passed, measured share
  below target fails naming scope, measured share, target and date.
- The global scope `-` and module scopes are no longer restricted to target
  100 %; they follow the general `target >= floor` and dated-target rules.
- `--today YYYY-MM-DD` overrides the target-date clock for deterministic
  fixtures; default is the current date.

### D3. Gate, ratchet and reporting

`cmake/gen_scenario_map.py` loads and validates the risk registry, checks
per-capability floors in write and check modes, computes global, module, tier
and per-capability shares, and in `--check` mode enforces every
`traceability.scenario` row (global, module and tier scopes). The summary line
reports global share, `tier:critical`, `tier:standard`, `tier:low` shares and
the count of capabilities below floor (all zero on a green tree); `--check`
stays read-only and writes nothing on validation errors.

`quality/ratchet.tsv` keeps all 14 existing `traceability.scenario` floors
byte-identical, converts those rows to floor-only (`target = floor`, date `-`)
with ADR `0091-risk-based-traceability.md`, and adds the three tier rows:

| Gate | Scope | Floor | Target | Date | ADR |
|---|---|---:|---:|---|---|
| `traceability.scenario` | `tier:critical` | 50.05 | 100.0 | 2027-12-31 | 0091 |
| `traceability.scenario` | `tier:standard` | 25.34 | 25.34 | - | 0091 |
| `traceability.scenario` | `tier:low` | 15.91 | 15.91 | - | 0091 |

Total ratchet gates rise 67 → **70**. Pre-archive the global floor stays
33.69; archive closeout raises only the global floor to **33.79** while every
module and tier floor stays unchanged.

### D4. Spec, tests and fixtures

The `quality/definition-of-done` requirement `Capabilities are bound to tests
and scenario binding ratchets` is modified (body 498 characters, 13 scenarios:
6 existing plus 7 added: `Critical capability misses a scenario`, `Missing
risk tier fails`, `Unknown risk tier fails`, `Stale risk row fails`,
`Per-capability floor falls`, `Dated target is missed`, `Standard or low tier
cannot target 100%`). Requirements stay 1 534; scenarios rise 4 387 → **4 394**
(+7 after archive).

Added `tests/quality/traceability_risk_test.py` (fixture trees only, never
mutates the repository) with one `@scenario` annotation per new scenario and
positive/negative checks for registry validation, per-capability floors, tier
rules, dated-target expiry and target-100 rejection; registered as
`nexigen_traceability_risk_test` in both Python branches of
`tests/CMakeLists.txt`. Extended `cmake/gen_scenario_map.py --self-test` and
updated `tests/quality/scenario_map_soundness_test.py` fixtures with valid
risk registries.

### Rejected alternatives

- **Keep a flat 100 % target for every capability** — treats low-risk
  examples/viewers/tooling equal to safety and real-time contracts and forces
  mechanical annotation or a silent miss.
- **Tier modules instead of capabilities** — capability granularity is already
  the traceability authority and module mixing would misclassify safety and
  presentation capabilities in one module.
- **Prose-only risk policy** — a written policy without a registry-driven
  gate cannot enforce floors or reject tier/target violations.
- **Immediate 100 % for every critical capability** — would block the current
  tree; the `2027-12-31` transition date makes 100 % binding a real dated
  obligation while floors preserve current bindings.
- **Remove module/global floors when targeting tiers** — staged module and
  global floors still catch broad regressions and remain shrink-only.
- **Automatic risk inference from paths or names** — risk is a reviewed
  judgment; tiers are explicit rows with reasons and an ADR record.

## Measurements and verification

Pre-archive (2026-12-22):

- risk registry: 198 rows, 3 tiers (`critical` 85, `standard` 62, `low` 51),
  floors 28 at 100.0 / 166 at 0.0 / 4 partial; 0 capabilities below floor;
- `gen_scenario_map.py --root . --check`: **1 478 / 4 387 = 33.69 %**,
  `tier:critical` 50.05 %, `tier:standard` 25.34 %, `tier:low` 15.91 %,
  capabilities_below_floor 0, 70 ratchet gates, read-only pass;
- `check_ratchet.py`: 70 gates; `check_traceability.py` and `--self-test`
  pass; both new fixtures and updated soundness test pass; static gates and
  `scripts/run-quality-gates.sh` green.

Archive closeout:

- scenario map regenerated to **1 485 / 4 394 = 33.80 %** (measured
  33.7961 %, floor **33.79**, residual 2 909) and global ratchet floor raised
  to 33.79; `gen_scenario_map.py --root . --check` read-only pass with 70
  gates;
- facts: 19 modules, 604 headers (549 public + 55 detail), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 534, scenarios 4 387 → 4 394,
  ADRs 89 → 90, archived changes 373 → 374; generated facts regions refreshed
  twice; `docs/project-overview-rus.doc` regenerated; ADR index lists 90 ADRs;
  `openspec list` empty;
- targeted quality CTests, both coverage tiers with `-j 64` and the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` pass (zero
  failures, existing named skips only); all archive fact checks pass with
  append-only amendments.

## Consequences

Quality-policy, generator, fixture, spec and documentation changes only. Zero
runtime behavior, latency, memory, public API/ABI, header, CMake target,
threshold or floor lowering; no test removed; no scanner-root expansion. Every
capability now has an explicit risk tier and shrink-only floor, critical
capabilities carry a real dated 100 % obligation, standard/low capabilities
are floor-only, and the scenario-map gate reports global, module, tier and
per-capability accountability. Generated facts, ADR index, Russian overview
`.doc` and archive amendments are refreshed in closeout.
