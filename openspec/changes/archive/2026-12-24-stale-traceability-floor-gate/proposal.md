# Proposal

## Why

The repository already records the rule "every change that raises measured
coverage SHALL raise the traceability floors at archive" (ADR 0093, requirement
`Scenario-binding floors are mechanically ratcheted`), and `check_ratchet.py`
protects against lowering floors. But the rising half is not mechanically
enforced, so floors have drifted stale repeatedly — most recently after
`platform-status-snapshots`:

- measured scenario coverage is **1 897 / 4 769 = 39.78 %** while the global
  floor is **36.16** (a regression gap of 3.62 percentage points);
- `tier:critical` measures **57.33** against floor **51.50**, `tier:standard`
  **30.43** against **29.99**, `tier:low` **17.19** against **17.18**;
- stale module floors remain: `app` 66.99 vs 62.63, `recorder` 62.32 vs 56.45,
  `tracing` 26.66 vs 26.14, `com` 72.6 vs 68.02, `exec` 68.37 vs 63.80,
  `metrics` 28.81 vs 28.40, `logging` 46.02 vs 45.63, `chrono` 26.05 vs 24.46;
- **17 of 206** per-capability floors in `quality/traceability-risk.tsv` are
  below their truncated measured share.

`gen_scenario_map.py --check` fails when measured share is below a floor, but
does not fail when a floor is below the truncated measured share. Unlike the
build-budget gate, which rejects a stale ceiling (`value < ceiling` fails),
the traceability gate accepts stale floors, so every platform wave silently
leaves a regression window.

This change makes the floor ratchet symmetric and mechanical: `--check` fails
on stale global/module/tier/per-capability floors, and `--update-floors` raises
them deterministically to the truncated measured share (floor-only rows get
`target = floor`, the critical target stays `100.0` dated `2027-12-31`). It
also raises the currently stale floors. Tooling/spec/docs only: no production
behavior, API, header, target or threshold lowering.

Baseline on clean `HEAD d3a3c5eb` (after `public-surface-wave3`, ADR 0098):
19 modules, 633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI
tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs,
385 archived changes; `quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 %
(global floor 36.16, residual 2 872), 70 ratchet gates + 206 risk floors.

## What Changes

- **Fail the scenario-map gate on stale floors.** Extend
  `cmake/gen_scenario_map.py` check/evaluate mode: for the global scope `-`,
  every existing module scope in `quality/ratchet.tsv`, the three tier scopes,
  and every capability row in `quality/traceability-risk.tsv`, compute the
  truncated measured share (two decimal places, integer arithmetic) and fail
  naming scope/capability, recorded floor and truncated measured share when the
  recorded floor is lower. Existing below-floor errors remain; floors are
  effectively required to equal the truncated measured share, so the
  regression floor always tracks the last accepted measurement. Global/module
  checks stay read-only and never write under `--check`.
- **Add deterministic `--update-floors`.** `gen_scenario_map.py
  --root . --update-floors` validates the map and writes only floor fields
  when there are no validation errors: sets every `traceability.scenario` row
  floor to the truncated measured share; floor-only rows (global, modules,
  `tier:standard`, `tier:low`) get `target = floor`, date `-`, preserving
  ADR references; `tier:critical` keeps target `100.0` and date `2027-12-31`;
  sets every `quality/traceability-risk.tsv` floor to the truncated measured
  share without changing tier/reason/optional ADR column. It never writes
  when validation fails, never lowers a floor, and prints updated row counts.
  `--self-test` covers stale-floor rejection, update raising both registries,
  refusal on invalid input and no lowering.
- **Raise currently stale floors in archive closeout.** After archive run
  `gen_scenario_map.py --root . --update-floors`: global 36.16 -> **39.77**
  (measured 39.7777), module floors `app` 66.99, `recorder` 62.32, `hub` 40.0,
  `tracing` 26.66, `com` 72.6, `core` 8.63, `canopen` 50.45, `exec` 68.37,
  `metrics` 28.81, `logging` 46.02, `chrono` 26.05, `hw` 45.13, `synchro`
  100.0; tiers `tier:critical` 57.33 (target 100 / `2027-12-31`),
  `tier:standard` 30.43, `tier:low` 17.18; all 206 risk floors at their
  truncated measured shares. Scenario map stays 1 897 / 4 769 = 39.78 %
  (residual 2 872), 70 gates and 206 risk floors unchanged.
- **Spec delta.** MODIFY the existing `quality/definition-of-done`
  requirement `Scenario-binding floors are mechanically ratcheted`: stale
  floor fails at `--check` and is raised by `--update-floors`; keep all 4
  existing scenario headings, updating `Measured growth raises the floor` and
  adding stale-floor wording (requirement/scenario counts unchanged).
- **Tests and fixtures.** Extend
  `tests/quality/traceability_floor_ratchet_test.py` (the 4 existing
  `@scenario` bindings stay) and `gen_scenario_map.py --self-test` for stale
  global/module/tier/capability floors, `--update-floors` raising
  floor-only/risk rows, preserving critical target/date, no-write on errors
  and no-lower invariant. No new test file/CTest target is needed; regenerate
  `quality/scenario-map.tsv` only if source line shifts occur (annotations
  unchanged).
- **Record and document.** Add ADR **0099** (Accepted, 2026-12-24) recording
  the stale-floor inventory, `--check`/`--update-floors` contract, raised
  values, rejected alternatives (document-only reminder, manual raise, making
  `check_ratchet.py` scan metrics, auto-lowering floors, updating floors
  outside archive). Update `docs/agents/quality-gates.md` scenario-binding
  section/current floors, `docs/architecture.md` current facts, `CHANGELOG.md`,
  generated facts and Russian overview `.doc`, and append-only archive fact
  amendments. No floor lowering, no threshold change, no production code,
  header, target or test removal.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `quality/definition-of-done`: MODIFIED requirement
  `Scenario-binding floors are mechanically ratcheted` — stale floor fails
  `--check`; `--update-floors` raises floors and per-capability floors;
  existing 4 scenarios retained/updated, counts unchanged.

## Impact

- **Performance, latency, memory:** tooling-only; zero runtime effect (0 ns,
  0 bytes), no production binary/header change; pure Python/TSV check and
  update needing no compiler or build tree.
- **Tooling/tests:** `cmake/gen_scenario_map.py`
  (`--update-floors`, stale-floor validation, self-test),
  `tests/quality/traceability_floor_ratchet_test.py` fixture updates,
  `quality/ratchet.tsv` and `quality/traceability-risk.tsv` floor raises,
  `quality/scenario-map.tsv` regenerated only for line shifts.
- **Specs/docs/records:** `quality/definition-of-done` delta;
  `docs/adr/0099-stale-traceability-floor-gate.md` + `docs/adr/README.md`;
  `docs/agents/quality-gates.md`; `docs/architecture.md`; `CHANGELOG.md`;
  generated facts regions and Russian overview `.doc`; append-only
  `amendment.md` entries.
- **Gates:** `openspec validate stale-traceability-floor-gate --strict`;
  `openspec validate --specs --strict` (206/0);
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (stale floors fail before update; after update 1 897 / 4 769 = 39.78 %,
  floors 39.77 etc, 70 gates + 206 risk floors);
  `python3 tests/quality/traceability_floor_ratchet_test.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `scripts/run-quality-gates.sh`; targeted quality tests; canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage
  tiers with `-j 64`.
- **Expected facts after archive:** modules 19; headers 633 (575 public + 58
  detail); `source_cpp` 272; CLI tools 20; capabilities 206; requirements
  **1 634 (unchanged)**; scenarios **4 769 (unchanged)**; ADRs **97 -> 98**;
  archived changes **385 -> 386**.
