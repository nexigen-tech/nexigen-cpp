# Design

## Context

Baseline on clean `HEAD d3a3c5eb` (after `public-surface-wave3`, ADR 0098):
19 modules, 633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI
tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs, 385
archived changes; `quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 % (global
floor 36.16, residual 2 872), 70 ratchet gates + 206 risk floors.

`gen_scenario_map.py --check` currently fails when measured share is below a
floor, but never when a floor is stale below the measured share. Measured
truncated shares versus recorded floors:

| Scope | Floor | Measured | Truncated | Stale? |
|---|---:|---:|---:|---|
| `-` | 36.16 | 39.7777 % (1 897 / 4 769) | 39.77 | yes |
| `app` | 62.63 | 66.9935 % (205 / 306) | 66.99 | yes |
| `recorder` | 56.45 | 62.3256 % (134 / 215) | 62.32 | yes |
| `hub` | 40.0 | 40.0000 % (54 / 135) | 40.0 | no |
| `tracing` | 26.14 | 26.6667 % (76 / 285) | 26.66 | yes |
| `com` | 68.02 | 72.6087 % (167 / 230) | 72.6 | yes |
| `core` | 8.63 | 8.6331 % (24 / 278) | 8.63 | no |
| `canopen` | 50.45 | 50.4505 % (56 / 111) | 50.45 | no |
| `exec` | 63.80 | 68.3729 % (374 / 547) | 68.37 | yes |
| `metrics` | 28.40 | 28.8136 % (102 / 354) | 28.81 | yes |
| `logging` | 45.63 | 46.0241 % (191 / 415) | 46.02 | yes |
| `chrono` | 24.46 | 26.0504 % (62 / 238) | 26.05 | yes |
| `hw` | 45.13 | 45.1351 % (167 / 370) | 45.13 | no |
| `synchro` | 100.0 | 100.0 % (98 / 98) | 100.0 | no |
| `tier:critical` | 51.50 | 57.3303 % (1 267 / 2 210) | 57.33 | yes |
| `tier:standard` | 29.99 | 30.4318 % (437 / 1 436) | 30.43 | yes |
| `tier:low` | 17.18 | 17.1861 % (193 / 1 123) | 17.18 | no |

**17 of 206** capability risk floors are below their truncated measured
share. Build-budget already rejects a stale ceiling (`value < ceiling`); the
traceability ratchet has no symmetric stale-floor failure.

## Goals / Non-Goals

**Goals:**

- Fail `gen_scenario_map.py --check` on stale global, existing-module, tier
  and per-capability floors, naming the scope/capability, floor and truncated
  measured share.
- Provide deterministic `--update-floors` that raises floors to the truncated
  measured share, keeps floor-only rows at `target = floor`, preserves the
  critical `100.0` / `2027-12-31` target and ADR references, never lowers and
  never writes on invalid input.
- Raise the currently stale floors (global 39.77; module/tier values in the
  table; all 206 capability floors to truncated measured shares).
- Keep requirement/scenario/map/gate counts unchanged; no production behavior
  or header change.

**Non-Goals:**

- No change to `check_ratchet.py` baseline comparison (already enforces
  no-lowering with ADR override for risk rows).
- No new module floor rows for the remaining top-level modules; existing
  scopes stay the same.
- No threshold/target change, no coverage-floor change, no new test binary or
  CTest, no production code edit.

## Decisions

### D1. Stale-floor check in `gen_scenario_map.py`

Truncation uses exact integer arithmetic on each measured pair `(bound, total)`:
`trunc = (bound * 10000 // total) / 100.0` (0 for `total = 0`), matching the
two-decimal floors already stored. For every validated risk capability, every
`traceability.scenario` row scope (`-`, existing module scopes,
`tier:critical`, `tier:standard`, `tier:low`):

- if `measured + 1e-9 < floor` keep the existing below-floor diagnostic;
- else if `floor + 1e-9 < trunc`: add
  `scenario: <scope|capability> floor {floor:.2f}% is stale; raise to
  truncated measured share {trunc:.2f}% ({bound}/{total})` (wording names
  `scope` or `capability`), and exit non-zero in `--check`;
- equality passes; all diagnostics deterministic and read-only.

This applies in `--check`; normal write mode still writes the scenario map
only when validation is error-free (unchanged). No floors are accepted below
the truncated measured share after this change.

### D2. `--update-floors`

Add `gen_scenario_map.py --update-floors` (optionally with `--root`):

- load and validate specs, annotations/owners, risk registry and ratchet rows;
  stale-floor errors are expected and ignored for the write gate, but any
  other validation error (below-floor, malformed row, unknown scope,
  missing/duplicate risk row, unvalidated evidence, etc.) refuses the update
  and writes nothing;
- for every `traceability.scenario` row: set `floor` to the truncated measured
  share; for floor-only scopes (`-`, module, `tier:standard`, `tier:low`) set
  `target` equal to the new floor and `target_date` `-`; for `tier:critical`
  keep `target = 100.0`, `target_date = 2027-12-31`; preserve `adr` cell;
- for every `quality/traceability-risk.tsv` row: set `floor` to the truncated
  measured share; preserve `tier`, `reason` and optional fifth `adr` column;
- assert no floor is lowered (if a current floor is above the truncated
  measured share, fail without writing), write files atomically in the
  existing TSV formatting/order, print counts of updated rows, and do not
  rewrite `quality/scenario-map.tsv` in this mode. Idempotent second run
  reports zero changes;
- extend `gen_scenario_map.py --self-test`: stale global/module/tier/risk
  floor rejected; `--update-floors` raises both registries, keeps floor-only
  targets = floors and critical target/date, preserves ADR/reason columns,
  no-write on invalid input, no-lower refusal, idempotent second run.

### D3. Raise floors at archive closeout

After archive run `python3 cmake/gen_scenario_map.py --root . --update-floors`
and verify: global 39.77, modules `app` 66.99, `recorder` 62.32, `hub` 40.0,
`tracing` 26.66, `com` 72.6, `core` 8.63, `canopen` 50.45, `exec` 68.37,
`metrics` 28.81, `logging` 46.02, `chrono` 26.05, `hw` 45.13, `synchro` 100.0;
tiers `tier:critical` 57.33 (target 100.0 / 2027-12-31), `tier:standard` 30.43,
`tier:low` 17.18; all 206 risk floors at truncated measured shares. Scenario
map stays 1 897 / 4 769 = 39.78 %, residual 2 872, 70 gates, 206 risk floors.
The new requirement is already existing (MODIFIED, not added): requirement
count stays 1 634 and scenario count stays 4 769.

### D4. Spec delta, tests, ADR and docs

- MODIFY `quality/definition-of-done` requirement
  `Scenario-binding floors are mechanically ratcheted` (body 489 chars, all 4
  existing scenarios retained; `Measured growth raises the floor` now states
  `--check` fails on a stale floor and `--update-floors` raises it).
- Update `tests/quality/traceability_floor_ratchet_test.py` fixtures so their
  risk/ratchet floors match the fixture's measured share (or exercise
  `--update-floors`); keep the 4 existing `@scenario` bindings; add assertions
  for stale floor failure and `--update-floors` raising both registries without
  lowering/rewriting on errors. No new test file/CTest.
- Add ADR **0099** (Accepted, 2026-12-24) recording the stale-floor table,
  symmetric ratchet design, `--update-floors` contract, raised values, rejected
  alternatives (document-only reminder, manual raises, putting measured checks
  in `check_ratchet.py`, auto-lowering floors, updating outside archive) and
  verification. Update `docs/adr/README.md`; update
  `docs/agents/quality-gates.md` scenario-binding section (stale-floor gate,
  `--update-floors`, current floors/39.78 %), `docs/architecture.md` current
  state, `CHANGELOG.md`, generated facts (`check_architecture_docs.py --root .
  --write` twice), `docs/project-overview-rus.doc`, and append-only
  `amendment.md` entries. While active, `expected-facts.tsv` `before` must
  match computed facts; if ADR 0099 is added before archive, rebase `before`
  `adrs` 97 -> 98 (after stays 98).
- Expected facts after archive: 19 modules, 633 headers (575 public + 58
  detail), 272 `source_cpp`, 20 CLI tools, 206 capabilities, 1 634
  requirements, 4 769 scenarios, ADRs 97 -> **98**, archived changes 385 ->
  **386**.
