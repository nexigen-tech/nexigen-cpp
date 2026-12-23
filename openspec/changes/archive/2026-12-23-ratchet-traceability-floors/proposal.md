# Proposal

## Why

The risk-tiered traceability policy (ADR 0091) is in place, but its two
ratchets are not closed:

- **Measured growth is not locked into `quality/ratchet.tsv`.** After the
  suite-platform-orchestration wave, `quality/scenario-map.tsv` measures
  **1 622 / 4 503 scenarios = 36.02 %** (global floor 33.79, residual 2 881,
  70 ratchet gates), but the committed floors still describe the previous
  baseline: global **33.79** vs measured **36.02**, `tier:critical` **50.05**
  vs **51.50**, `tier:standard` **25.34** vs **29.99**, `tier:low` **15.91**
  vs **16.44**; several module floors are stale as well (`app` 59.17 vs
  62.63, `tracing` 19.55 vs 26.14, `exec` 61.43 vs 63.80, `metrics` 23.68 vs
  28.40, `logging` 42.06 vs 45.63, `recorder` 55.49 vs 56.45). A regression
  from 36.02 % back to 33.79 % passes the gate.
- **Per-capability floors are not mechanically shrink-only.** `quality/traceability-risk.tsv`
  declares a shrink-only `floor` for every capability, but `gen_scenario_map.py`
  only compares the measured share with the *current* registry value and
  `check_ratchet.py` reads only `quality/ratchet.tsv`. Lowering a capability
  floor (for example `100.0 -> 0.0`) passes without an ADR; there is no
  baseline comparison against `HEAD`.
- `docs/agents/quality-gates.md` and `docs/architecture.md` still state the
  old 33.80 % / 33.79-floor / 13-module-floor numbers.

This is a tooling, spec and ratchet closeout change: no production code, API,
header, target, test removal or floor lowering.

Baseline on clean `HEAD 9082697f` (after `suite-platform-orchestration`,
ADR 0092): 19 modules, 608 headers (553 public + 55 detail), 253 `src/` `.cpp`,
20 CLI tools, 198 capabilities, 1 564 requirements, 4 503 scenarios, 91 ADRs,
376 archived changes; `quality/scenario-map.tsv` 1 622 / 4 503 = 36.02 %
(global floor 33.79, residual 2 881), 70 ratchet gates, 198 risk rows.

## What Changes

- **Mechanical baseline comparison for per-capability floors.** Extend
  `cmake/check_ratchet.py` to load and validate
  `quality/traceability-risk.tsv` and compare its floors with the baseline at
  `HEAD` (`git show`, or an explicit `--risk-baseline` fixture file). A
  lowered floor or a removed row for a capability whose spec still exists
  fails naming the capability, baseline floor and new floor; a floor increase
  is accepted. A deliberate decrease requires an optional fifth
  `adr` column naming an accepted ADR that mentions `traceability.risk` and
  the capability. Extend `check_ratchet.py --self-test` with these fixtures.
- **Raise every traceability floor to the truncated measured share after
  archive.** Update `quality/ratchet.tsv` only in the archive closeout:
  - global `-` floor 33.79 -> **36.07** (1 626 / 4 507 = 36.08 %, residual
    2 881);
  - module floors: `app` 62.63, `recorder` 56.45, `hub` 40.0, `tracing`
    26.14, `com` 68.02, `core` 8.63, `canopen` 50.45, `exec` 63.80,
    `metrics` 28.40, `logging` 45.63, `chrono` 24.46, `hw` 45.13, `synchro`
    100.0 (all existing 13 rows; no new module rows);
  - tier floors: `tier:critical` 51.50 (target 100.0 dated `2027-12-31`
    unchanged), `tier:standard` 29.99, `tier:low` 16.74;
  - floor-only rows keep `target = floor`, `target_date = -`; ADR reference
    `0093-traceability-floor-ratchet.md`; ratchet gates stay **70**.
  - Raise all 198 per-capability floors in `quality/traceability-risk.tsv` to
    the truncated measured share at archive (never lower any row), so the new
    baseline check locks the full measured gain.
- **Tests and spec delta.** Add one ADDED requirement
  `Scenario-binding floors are mechanically ratcheted` with 4 scenarios to
  `quality/definition-of-done`; add
  `tests/quality/traceability_floor_ratchet_test.py` with one annotation per
  scenario, registered as CTest `nexigen_traceability_floor_ratchet_test` in
  both Python-present and Python-absent branches. Update
  `tests/quality/traceability_risk_test.py` / `scenario_map_soundness_test.py`
  fixtures only if the optional fifth risk column or ratchet validation needs
  it.
- **Record and document.** Add ADR **0093** (Accepted, 2026-12-23) recording
  the measured-vs-floor table, per-capability baseline rule, optional ADR
  override, rejected alternatives (prose-only shrink-only rule, raising only
  global/tier floors, putting 198 floors into `ratchet.tsv`, accepting silent
  decreases) and verification; update `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `CHANGELOG.md`, generated facts and Russian overview
  `.doc`, and append-only archive fact amendments.
- **No production behavior, API, header, target, threshold or floor
  lowering:** no `include/`, `src/`, `tools/`, examples or benchmarks edit; no
  new compiled CMake target; no test removed; no existing floor lowered.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `quality/definition-of-done`: ADDED requirement
  `Scenario-binding floors are mechanically ratcheted` covering measured
  growth being locked at archive, per-capability floor decrease rejection,
  ADR-backed decrease acceptance and removed-row rejection (4 scenarios).
  Existing requirements and scenarios stay unchanged.

## Impact

- **Performance, latency, memory:** tooling-only change. Zero runtime effect
  (0 ns, 0 bytes), no production binary or header change; the baseline check
  is cold Python/TSV work without a compiler or build tree.
- **Tooling/tests:** `cmake/check_ratchet.py` (risk registry parser, baseline
  comparison, optional ADR override, `--risk-file`/`--risk-baseline`, extended
  self-test); new `tests/quality/traceability_floor_ratchet_test.py` and two
  Python CTests in `tests/CMakeLists.txt`; `quality/ratchet.tsv` (17
  traceability rows raised after archive); `quality/traceability-risk.tsv`
  (198 floors raised after archive); regenerated `quality/scenario-map.tsv`.
  No new compiled target.
- **Specs/docs/records:** `quality/definition-of-done` delta;
  `docs/adr/0093-traceability-floor-ratchet.md` + `docs/adr/README.md`;
  `docs/agents/quality-gates.md`; `docs/architecture.md`; `CHANGELOG.md`;
  generated facts regions and Russian overview `.doc`; append-only
  `amendment.md` entries for changed facts.
- **Gates:** `openspec validate ratchet-traceability-floors --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_ratchet.py --root .` and `--self-test` (70 gates and
  198 risk floors accepted);
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 tests/quality/traceability_floor_ratchet_test.py`;
  `python3 tests/quality/traceability_risk_test.py`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`; targeted quality tests; canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage tiers with
  `-j 64` because `tests/CMakeLists.txt` and the spec/test flow change.
- **Expected facts after archive:** modules 19; headers 608 (553 public + 55
  detail); `source_cpp` 253; CLI tools 20; capabilities 198; requirements
  **1 564 -> 1 565**; scenarios **4 503 -> 4 507**; ADRs **91 -> 92**;
  archived changes **376 -> 377**.
