# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 9082697f` (after
`suite-platform-orchestration`, ADR 0092): 19 modules, 608 headers (553
public + 55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 564 requirements, 4 503 scenarios, 91 ADRs, 376 archived changes;
`quality/scenario-map.tsv` holds **1 622 / 4 503 = 36.02 %** bound (global
floor 33.79, residual 2 881), 70 ratchet gates, and
`quality/traceability-risk.tsv` holds 198 rows.

Measured shares versus committed `traceability.scenario` floors:

| Scope | Committed floor | Measured | Action |
|---|---:|---:|---|
| `-` | 33.79 | 36.0204 % (1 622 / 4 503) | raise to **36.07** after archive |
| `app` | 59.17 | 62.6335 % (176 / 281) | raise to **62.63** |
| `recorder` | 55.49 | 56.4516 % (105 / 186) | raise to **56.45** |
| `hub` | 40.0 | 40.0000 % (54 / 135) | keep 40.0 |
| `tracing` | 19.55 | 26.1484 % (74 / 283) | raise to **26.14** |
| `com` | 68.02 | 68.0203 % (134 / 197) | keep 68.02 |
| `core` | 8.63 | 8.6331 % (24 / 278) | keep 8.63 |
| `canopen` | 50.45 | 50.4505 % (56 / 111) | keep 50.45 |
| `exec` | 61.43 | 63.8037 % (312 / 489) | raise to **63.80** |
| `metrics` | 23.68 | 28.4091 % (100 / 352) | raise to **28.40** |
| `logging` | 42.06 | 45.6311 % (188 / 412) | raise to **45.63** |
| `chrono` | 24.46 | 24.4635 % (57 / 233) | keep 24.46 |
| `hw` | 45.13 | 45.1351 % (167 / 370) | keep 45.13 |
| `synchro` | 100.0 | 100.0000 % (98 / 98) | keep 100.0 |
| `tier:critical` | 50.05 | 51.5028 % (1 011 / 1 963) | raise to **51.50** |
| `tier:standard` | 25.34 | 29.9930 % (428 / 1 427) | raise to **29.99** |
| `tier:low` | 15.91 | 16.4420 % (183 / 1 113) | raise to **16.44** |

The change adds 4 scenarios to `quality/definition-of-done` (quality module,
low tier) and annotates all 4 in the new fixture test, so the after-archive
measured values are: global **1 626 / 4 507 = 36.0772 %** (reported 36.08 %,
floor **36.07**, residual 2 881), `tier:critical` **1 011 / 1 963 = 51.5028 %**
(floor 51.50), `tier:standard` **428 / 1 427 = 29.9930 %** (floor 29.99),
`tier:low` **187 / 1 117 = 16.7413 %** (floor 16.74); module shares other
than `quality` are unchanged (quality becomes 47 / 423 = 11.11 %; existing
module rows stay the same set of 13).

The gap in per-capability floors is structural: `cmake/gen_scenario_map.py`
compares measured capability shares with the current `floor` column in
`quality/traceability-risk.tsv`, and `cmake/check_ratchet.py` compares only
`quality/ratchet.tsv` against `HEAD`. Neither gate reads the baseline of the
risk registry, so a silent floor decrease passes.

## Goals / Non-Goals

**Goals:**

- Raise every existing `traceability.scenario` floor in `quality/ratchet.tsv`
  to the truncated measured share after archive, preserving the 70-gate set and
  keeping floor-only rows (`target = floor`, date `-`) and the critical
  100 % target dated `2027-12-31`.
- Raise all 198 per-capability floors in `quality/traceability-risk.tsv` to
  the truncated measured share after archive (never lowering any row).
- Make `cmake/check_ratchet.py` compare `quality/traceability-risk.tsv` floors
  and rows against the baseline at `HEAD` (or an explicit fixture baseline),
  failing closed on a lowered floor or removed row unless an accepted ADR
  override is recorded.
- Add one ADDED requirement with 4 scenarios and a fixture test covering the
  new ratchet behavior; keep all existing requirements and scenarios intact.

**Non-Goals:**

- No production `include/`/`src/`/`tools/`/examples/benchmarks` edit, no new
  compiled target, no test removal/relaxation, no coverage exclusion, no
  threshold or existing floor lowering, no scanner-root expansion.
- No change to the scenario-map annotation format, owner resolution, risk-tier
  definitions or the 198-capability classification.
- No new module floor rows for modules that had none (per-capability floors are
  the capability-level protection; staged module rows stay the existing 13).
- No automatic rewriting of `quality/traceability-risk.tsv` floors by
  `gen_scenario_map.py`; floor raises are an explicit archive-closeout edit.

## Decisions

### D1. Raise floors after archive, not before

Pre-archive, the active change's 4 new scenarios are provisional and not
counted, so the map remains 1 622 / 4 503 = 36.02 % and the current floors
must stay unchanged to keep the pre-archive gate green. In archive closeout:

1. Merge the spec delta, archive the change and regenerate
   `quality/scenario-map.tsv` in write mode to **1 626 rows / 4 507 scenarios =
   36.08 %** (measured 36.0772 %, floor 36.07, residual 2 881).
2. Update `quality/ratchet.tsv` per the table above: all 17 existing
   `traceability.scenario` rows keep their scopes; raised rows set both `floor`
   and `target` to the new truncated value (critical keeps target `100.0` and
   date `2027-12-31`); ADR reference becomes
   `0093-traceability-floor-ratchet.md`; total rows stay **70**.
3. Raise every `quality/traceability-risk.tsv` floor to the truncated measured
   per-capability share at archive (using the same truncation rule as ADR 0091;
   `floor(value)` at two decimals). Verify no floor is lower than the current
   committed value and `capabilities_below_floor 0`. The registry stays
   four-column (no row needs an ADR override in this change).

### D2. Baseline comparison for `quality/traceability-risk.tsv`

Extend `cmake/check_ratchet.py`:

- Add `RISK_FILE = "quality/traceability-risk.tsv"` and
  `--risk-file PATH` / `--risk-baseline PATH` options (default risk file
  resolved under `--root`; baseline defaults to `git show <git-ref>:
  quality/traceability-risk.tsv`, mirroring `load_baseline` for the ratchet
  file). An absent baseline (for example a fixture tree without git history)
  skips only the baseline comparison, not registry parsing.
- Parse risk rows with the existing four-column schema
  `capability<TAB>tier<TAB>floor<TAB>reason`, accepting an optional fifth
  column `adr` (default `-`). Validate header, field count 4 or 5, no
  surrounding whitespace, non-empty capability/reason, known tier, percentage
  floor in `[0, 100]`, duplicate capability, and optional ADR filename shape.
  Errors use the `risk:` prefix and name line/capability.
- Compare current rows with the baseline by capability:
  - if a capability spec still exists under
    `openspec/specs/<capability>/spec.md` and the row is missing, fail naming
    the capability (`removed risk row`); if the capability spec itself is gone,
    allow the stale-row cleanup;
  - if the floor decreased, fail naming capability, baseline floor and new
    floor unless the row has a fifth-column ADR that exists under `docs/adr/`
    and whose text mentions both `traceability.risk` and the capability path;
  - a floor increase is accepted; a tier change alone is not a floor ratchet
    error (risk reclassification remains a reviewed edit).
- Keep the existing ratchet output and exit codes; on success print
  `ratchet: <N> gates accepted; <M> risk floors accepted` (or two lines),
  preserving zero exit. Extend `--self-test` with fixtures for lowered floor
  rejection, ADR-backed acceptance, removed row rejection, removed capability
  acceptance, raised floor acceptance and malformed fifth-column/header cases.

### D3. Spec delta, tests and wiring

- Add `quality/definition-of-done` ADDED requirement
  `Scenario-binding floors are mechanically ratcheted` with body 456
  characters (under the 500-character hygiene limit) and 4 scenarios:
  `Measured growth raises the floor`, `Per-capability floor decrease is
  rejected`, `ADR-backed floor decrease is accepted`, `Removed risk row is
  rejected`. Requirement count rises 1 564 -> **1 565**; scenarios rise
  4 503 -> **4 507** (+4) at archive.
- Add `tests/quality/traceability_floor_ratchet_test.py` (fixture trees only,
  never mutating the repository) with one `# @scenario
  quality/definition-of-done#<heading>` annotation beside each of the 4
  scenarios. Fixtures invoke `check_ratchet.py` with explicit
  `--risk-baseline`/`--baseline` files and temporary ADR/spec trees; cover:
  raised ratchet floor accepted and regression below the raised floor rejected
  (`Measured growth raises the floor`), lowered capability floor rejected
  naming capability/baseline/new (`Per-capability floor decrease is rejected`),
  ADR-backed decrease accepted (`ADR-backed floor decrease is accepted`), and
  removed row for an existing capability rejected (`Removed risk row is
  rejected`).
- Register `nexigen_traceability_floor_ratchet_test` in both the
  Python-present and Python-absent branches of `tests/CMakeLists.txt` (existing
  skip-return-77 pattern); no compiled target. Update
  `gen_scenario_map.py` only if the optional fifth risk column needs to be
  accepted by `load_risk` (keep the four-column rows in the real registry).
  Confirm the new annotations remain provisional before archive (map stays
  1 622 / 4 503 = 36.02 %).

### D4. ADR, docs and archive closeout

- Add `docs/adr/0093-traceability-floor-ratchet.md` (Accepted, 2026-12-23,
  after ADR 0092) recording the measured-vs-floor table, the after-archive
  values, the per-capability baseline rule and optional ADR override, rejected
  alternatives (prose-only shrink-only rule, raising only global/tier floors,
  moving 198 floors into `ratchet.tsv`, accepting silent decreases), and
  verification. Add its row to `docs/adr/README.md`.
- Update `docs/agents/quality-gates.md` Scenario binding section for the
  current post-archive state **1 626 / 4 507 = 36.08 %** (floor **36.07**,
  residual **2 881**, 70 gates), raised module and tier floors, the risk
  baseline comparison/optional ADR override, and
  `nexigen_traceability_floor_ratchet_test` registration. Update
  `docs/architecture.md` traceability row, `CHANGELOG.md` Unreleased entry,
  generated facts regions (`check_architecture_docs.py --root . --write`
  twice), `docs/project-overview-rus.doc`, and append-only `amendment.md`
  entries for changed facts (`requirements: 1565`, `scenarios: 4507`,
  `adrs: 92`, `archived_changes: 377`, plus any earlier corrections still
  required). While the change is active, `expected-facts.tsv` `before` must
  equal computed facts; if ADR 0093 is added before archive, rebase `before`
  `adrs` 91 -> 92 (after stays 92).
