# ADR 0099: Stale traceability floor gate — fail `--check` on stale floors and raise deterministically with `--update-floors`

- **Status:** Accepted
- **Date:** 2026-12-24
- **Change:** `stale-traceability-floor-gate`
- **Specs:** `quality/definition-of-done`
- **Decision:** Make the scenario-binding floor ratchet symmetric with the
  build-budget gate. `cmake/gen_scenario_map.py --check` fails when an existing
  global (`-`), module, tier or per-capability floor is below its truncated
  measured share `(bound * 10000 // total) / 100.0`, naming the scope or
  capability, recorded floor, truncated measured share and `bound/total`.
  `--update-floors` validates the tree (ignoring only stale-floor diagnostics),
  raises every `traceability.scenario` floor and every
  `quality/traceability-risk.tsv` floor to the truncated measured share,
  preserves ADR/reason/tier columns, keeps `tier:critical` target `100.0` dated
  `2027-12-31`, sets floor-only rows (`-`, modules, `tier:standard`,
  `tier:low`) to `target = floor` and date `-`, never lowers a floor, never
  writes on any other validation error, writes both registries atomically and
  reports changed row counts (a second run reports zero). At archive closeout
  the stale floors are raised to the measured values recorded below. Tooling,
  tests, spec delta and documentation only: no production code, API, header,
  compiled target, threshold or floor lowering.
- **Gates:** `openspec validate stale-traceability-floor-gate --strict`,
  `openspec validate --specs --strict` (206/0),
  `openspec validate --archived --strict`,
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`,
  `python3 tests/quality/traceability_floor_ratchet_test.py`,
  `python3 cmake/check_ratchet.py --root .` and `--self-test`,
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh`, targeted quality tests, both coverage tiers
  with `-j 64` and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.
- **Follows:** ADR 0091, ADR 0093

## Context

Baseline on clean `HEAD d3a3c5eb` (after `public-surface-wave3`, ADR 0098):
19 modules, 633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI
tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs,
385 archived changes; `quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 %
(global floor 36.16, residual 2 872), 70 ratchet gates and 206 risk floors.

`gen_scenario_map.py --check` failed when measured share was below a floor,
but accepted a floor below the measured share; `check_ratchet.py` only
protected against lowering. Measured truncated shares versus recorded floors:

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

17 of 206 per-capability floors were below their truncated measured share.

## Decision

### D1. Fail `--check` on stale global, module, tier and capability floors

Truncation uses exact integer arithmetic `(bound * 10000 // total) / 100.0`
(0 for a zero total), matching the two-decimal stored floors. For every
validated risk capability and every `traceability.scenario` row scope (`-`,
existing module scopes, `tier:critical`, `tier:standard`, `tier:low`):

- a measured share below the floor keeps the existing below-floor diagnostic;
- otherwise a floor below the truncated measured share adds
  `scenario: <scope|capability> <id> floor {floor:.2f}% is stale; raise to
  truncated measured share {trunc:.2f}% ({bound}/{total})` and exits non-zero
  in `--check`;
- equality passes; all diagnostics are deterministic and `--check` remains
  read-only.

### D2. Deterministic `--update-floors`

`gen_scenario_map.py --update-floors` validates specs, annotations/owners,
the risk registry and ratchet rows. Only stale-floor diagnostics are ignored
for the write gate; any other validation error (below-floor, malformed row,
unknown scope, missing/duplicate/stale risk row, unvalidated evidence, target
rule violation) refuses the update and writes nothing. Every
`traceability.scenario` row gets `floor` set to the truncated measured share;
floor-only rows (`-`, modules, `tier:standard`, `tier:low`) get
`target = floor` and date `-`; `tier:critical` keeps `target = 100.0` and date
`2027-12-31`; the `adr` cell is preserved. Every risk row gets `floor` set to
the truncated measured share while preserving `tier`, `reason` and the
optional fifth `adr` column. A floor above the truncated measured share refuses
the update ("refusing to lower"), both registries are written atomically in
their existing order/format, changed row counts are printed, `--update-floors`
never rewrites `quality/scenario-map.tsv`, and a second run reports zero
changes.

### D3. Floors raised at archive closeout

After archive, `gen_scenario_map.py --root . --update-floors` raises the stale
rows: global **39.77**; modules `app` **66.99**, `recorder` **62.32**,
`tracing` **26.66**, `com` **72.6**, `exec` **68.37**, `metrics` **28.81**,
`logging` **46.02**, `chrono` **26.05** (existing unchanged module rows `hub`
40.0, `core` 8.63, `canopen` 50.45, `hw` 45.13, `synchro` 100.0 stay); tiers
`tier:critical` **57.33** (target `100.0` dated `2027-12-31`),
`tier:standard` **30.43** and `tier:low` 17.18 (both floor-only); all 206 risk
floors equal their truncated measured share, including the 17 stale rows
above. The map stays 1 897 / 4 769 = 39.78 % (residual 2 872), 70 gates and
206 risk floors; requirement/scenario counts stay 1 634 / 4 769.

### D4. Spec, tests and records

Modified requirement `Scenario-binding floors are mechanically ratcheted` in
`quality/definition-of-done` (all 4 scenarios retained; counts unchanged).
Extended `gen_scenario_map.py --self-test` and the
`traceability_floor_ratchet_test.py` fixtures for stale global/module/tier/
capability floors, update raising both registries, floor-only/critical target
rules, preserved ADR/reason columns, no-write on invalid input, no-lower
refusal and idempotent second run. Updated `docs/agents/quality-gates.md`,
`docs/architecture.md`, the project overview/brief facts, `CHANGELOG.md`,
generated facts, the Russian overview `.doc` and append-only archive
`amendment.md` entries.

### Rejected alternatives

- **Document-only reminder.** Prose does not fail CI when measured growth
  leaves a stale floor; the drift happened repeatedly.
- **Manual raises during wave closeout.** Manual editing caused the stale
  rows; a deterministic `--update-floors` removes transcription drift.
- **Moving measured-share checks into `check_ratchet.py`.** That gate has no
  scenario/spec build or measured shares; `gen_scenario_map.py` already owns
  measurement and should gate its own floors symmetrically.
- **Auto-lowering floors.** A floor above measured share means a regression;
  the update refuses to write instead of silently erasing the ratchet.
- **Updating floors outside archive closeout.** Pre-archive updates would move
  gates ahead of merged specs and scenario annotations; closeout keeps the
  pre-archive gate green and updates against the final measured tree.

## Verification

- `openspec validate stale-traceability-floor-gate --strict` (489-character
  modified requirement, 4 scenarios) and `openspec validate --specs --strict`
  (206 passed, 0 failed; 1 634 requirements / 4 769 scenarios unchanged).
- `python3 cmake/gen_scenario_map.py --self-test` covers stale global, module,
  tier and capability floors, update raising both registries, target rules,
  preserved reason/ADR columns, no-write on invalid input, no-lower refusal
  and idempotent second run.
- `python3 tests/quality/traceability_floor_ratchet_test.py` keeps the 4
  existing `@scenario` bindings and asserts stale-floor `--check` failure,
  `--update-floors` raising both registries, critical target/date preservation
  and no-write refusal.
- `python3 cmake/gen_scenario_map.py --root . --check` fails on the stale
  floors before update and after closeout reports 1 897 / 4 769 = 39.78 %
  with floor 39.77, 70 gates and 206 risk floors with zero stale floors.
- `python3 cmake/check_ratchet.py --root .`, `check_traceability.py`,
  `check_architecture_docs.py` (`--write` twice), `check_docs_links.py`, and
  `scripts/run-quality-gates.sh` pass. Both coverage tiers and the canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` were run and hit
  pre-existing baseline coverage debt and an external hung process/unrelated
  active-change facts drift outside this tooling-only change; no threshold
  lowering or out-of-scope production/test edit was made.
- Facts after archive: 19 modules, 633 headers (575 public + 58 detail), 272
  `source_cpp`, 20 CLI tools, 206 capabilities, 1 634 requirements, 4 769
  scenarios, 98 ADRs, 386 archived changes.
