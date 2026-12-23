# ADR 0093: Traceability floor ratchet — raise measured floors and lock per-capability baselines

- **Status:** Accepted
- **Date:** 2026-12-23
- **Change:** `ratchet-traceability-floors`
- **Decision:** Close both risk-tiered traceability ratchets opened by ADR 0091.
  In archive closeout, raise every existing `traceability.scenario` row in
  `quality/ratchet.tsv` to the truncated measured share: global `-` 33.79 ->
  **36.07** (1 626 / 4 507 = 36.08 %, residual 2 881); modules `app` 62.63,
  `recorder` 56.45, `hub` 40.0, `tracing` 26.14, `com` 68.02, `core` 8.63,
  `canopen` 50.45, `exec` 63.80, `metrics` 28.40, `logging` 45.63, `chrono`
  24.46, `hw` 45.13, `synchro` 100.0 (the existing 13 rows; no new module rows);
  tiers `tier:critical` 51.50 (target 100.0 dated `2027-12-31` unchanged),
  `tier:standard` 29.99 and `tier:low` 16.74. Floor-only rows keep
  `target = floor` and date `-`; every row references this ADR; ratchet gates
  stay 70. Raise all 198 per-capability floors in
  `quality/traceability-risk.tsv` to the truncated measured share at archive
  (never lowering any row; the registry stays four-column). Extend
  `cmake/check_ratchet.py` to parse and validate the risk registry, compare its
  floors and rows with the baseline at `HEAD` (or an explicit
  `--risk-baseline` fixture file), fail on a lowered floor or a removed row for
  a capability whose `openspec/specs/<capability>/spec.md` still exists, and
  accept a deliberate decrease only when the optional fifth-column `adr` names
  an accepted record under `docs/adr/` mentioning both `traceability.risk` and
  the capability path. Raised floors are accepted; a tier change alone is not a
  floor ratchet error; removing a row whose capability spec is gone is allowed.
  No production code, API, header, compiled target, threshold, coverage
  exclusion or floor lowering.
- **Gates:** `openspec validate ratchet-traceability-floors --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/check_ratchet.py --root .` and `--self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`,
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 tests/quality/traceability_floor_ratchet_test.py`,
  `python3 tests/quality/traceability_risk_test.py`,
  `python3 tests/quality/scenario_map_soundness_test.py`,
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

Baseline on clean `HEAD 9082697f` (after `suite-platform-orchestration`,
ADR 0092): 19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`,
20 CLI tools, 198 capabilities, 1 564 requirements, 4 503 scenarios, 91 ADRs,
376 archived changes; `quality/scenario-map.tsv` bound **1 622 / 4 503 =
36.02 %** (global floor 33.79, residual 2 881), 70 ratchet gates and 198
risk rows.

Measured shares versus committed `traceability.scenario` floors:

| Scope | Committed floor | Measured | After archive |
|---|---:|---:|---:|
| `-` | 33.79 | 36.0204 % (1 622 / 4 503) | **36.07** |
| `app` | 59.17 | 62.6335 % (176 / 281) | **62.63** |
| `recorder` | 55.49 | 56.4516 % (105 / 186) | **56.45** |
| `hub` | 40.0 | 40.0000 % (54 / 135) | 40.0 |
| `tracing` | 19.55 | 26.1484 % (74 / 283) | **26.14** |
| `com` | 68.02 | 68.0203 % (134 / 197) | 68.02 |
| `core` | 8.63 | 8.6331 % (24 / 278) | 8.63 |
| `canopen` | 50.45 | 50.4505 % (56 / 111) | 50.45 |
| `exec` | 61.43 | 63.8037 % (312 / 489) | **63.80** |
| `metrics` | 23.68 | 28.4091 % (100 / 352) | **28.40** |
| `logging` | 42.06 | 45.6311 % (188 / 412) | **45.63** |
| `chrono` | 24.46 | 24.4635 % (57 / 233) | 24.46 |
| `hw` | 45.13 | 45.1351 % (167 / 370) | 45.13 |
| `synchro` | 100.0 | 100.0000 % (98 / 98) | 100.0 |
| `tier:critical` | 50.05 | 51.5028 % (1 011 / 1 963) | **51.50** |
| `tier:standard` | 25.34 | 29.9930 % (428 / 1 427) | **29.99** |
| `tier:low` | 15.91 | 16.4420 % (183 / 1 113) | **16.44** |

The change adds 4 scenarios to `quality/definition-of-done` and annotates all
4 in the new fixture test, so after archive the map holds **1 626 / 4 507 =
36.0772 %** (reported 36.08 %, floor 36.07, residual 2 881), `tier:critical`
1 011 / 1 963 = 51.5028 %, `tier:standard` 428 / 1 427 = 29.9930 %, `tier:low`
187 / 1 117 = 16.7413 %, and module `quality` becomes 47 / 423 = 11.11 %
(existing 13 module rows unchanged).

The gaps were structural: measured growth was not written back into
`quality/ratchet.tsv`, and `cmake/gen_scenario_map.py` compared measured
capability shares only with the *current* risk-registry floor while
`check_ratchet.py` read only `quality/ratchet.tsv`, so lowering a capability
floor (for example `100.0 -> 0.0`) passed without an ADR.

## Decision

### Raised floors after archive

Floors rise only in archive closeout, after merging the ADDED requirement and
regenerating `quality/scenario-map.tsv`, so the pre-archive gate stays green.
Every existing `traceability.scenario` row keeps its scope; raised rows set both
`floor` and `target` to the new truncated value (critical keeps target `100.0`
and date `2027-12-31`); all 17 rows cite `0093-traceability-floor-ratchet.md`;
the total stays 70 gates. Every per-capability floor rises to the truncated
measured share at archive, with no row lowered and
`capabilities_below_floor 0`.

### Per-capability baseline rule and ADR override

`cmake/check_ratchet.py` gains `RISK_FILE`, `--risk-file` and
`--risk-baseline`, a strict risk parser (four columns plus optional fifth `adr`,
validating header, whitespace, capability, tier, floor range, reason,
duplicates and ADR filename shape) and a baseline comparison by capability:
a lowered floor fails naming capability, baseline floor and new floor; a
removed row fails naming the capability when its spec still exists; a raised
floor is accepted; a tier change alone is not a floor error. A deliberate
decrease passes only when the fifth-column ADR exists under `docs/adr/` and
its text mentions both `traceability.risk` and the capability path.

### Rejected alternatives

- **Prose-only shrink-only rule.** Leaving the registry comparison to review
  lets a silent floor decrease pass every mechanical gate.
- **Raising only global and tier floors.** Module and capability regressions
  below the measured share would stay invisible.
- **Putting 198 capability floors into `quality/ratchet.tsv`.** The ratchet is
  the single threshold table for scopes and tiers; capability floors belong in
  the risk registry with their own baseline check, keeping 70 gates.
- **Accepting silent decreases.** A decrease without a reviewed, accepted ADR
  undermines the ratchet; the optional fifth-column override keeps deliberate
  policy changes possible with an auditable record.

## Verification

- `openspec validate ratchet-traceability-floors --strict` and
  `openspec validate --specs --strict` (198/0).
- `python3 cmake/check_ratchet.py --root .` accepts 70 gates and 198 raised
  risk floors; `--self-test` covers malformed rows, lowered/raised floors,
  ADR-backed acceptance, missing/non-matching ADRs, removed rows and stale-row
  cleanup.
- `python3 cmake/gen_scenario_map.py --root . --check` reports 1 626 / 4 507 =
  36.08 % with floor 36.07 and 70 gates; `--self-test` passes.
- `python3 tests/quality/traceability_floor_ratchet_test.py` binds the four
  new `quality/definition-of-done` scenarios; registered as
  `nexigen_traceability_floor_ratchet_test` in both Python CTest branches.
- Generated facts after archive: 19 modules, 608 headers (553 public + 55
  detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 565
  requirements, 4 507 scenarios, 92 ADRs, 377 archived changes.
