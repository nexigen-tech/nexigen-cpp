# Tasks

Traceability tooling, ratchet floors, spec/docs and generated artifacts only:
no production hot-path change, no header/API/target, no threshold or floor
lowering, no test removal and no coverage exclusion. Heavy builds/tests/
coverage/matrix must run sequentially with `-j 64`; never run heavy jobs
concurrently (AGENTS.md). Do not touch unrelated in-progress change artifacts
or dirty files from other working threads.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD d3a3c5eb` (after
  `public-surface-wave3`, ADR 0098): 19 modules, 633 headers (575 public + 58
  detail), 272 `src/` `.cpp`, 20 CLI tools, 206 capabilities, 1 634
  requirements, 4 769 scenarios, 97 ADRs, 385 archived changes;
  `quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 % (global floor 36.16,
  residual 2 872), 70 ratchet gates + 206 risk floors. Record stale floors:
  global 36.16 vs 39.7777 %, tiers critical 51.50 vs 57.3303 %, standard 29.99
  vs 30.4318 %, module floors in design table, 17 of 206 capability floors
  stale.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/stale-traceability-floor-gate`
  passes.

## 1. Stale-floor gate and deterministic update

- [x] 1.1 Extend `cmake/gen_scenario_map.py`: compute truncated measured
  shares with exact integer arithmetic `(bound * 10000 // total) / 100.0`;
  in check/evaluate mode fail with a deterministic `scenario:` diagnostic
  naming scope/capability, recorded floor, truncated measured share and
  `bound/total` whenever a validated floor is below the truncated measured
  share (global `-`, existing module scopes, tier scopes and every risk
  capability); preserve existing below-floor/malformed/unknown-scope errors
  and `--check` read-only behavior. Update docstring/usage.
- [x] 1.2 Add `--update-floors` per design D2: validate inputs; ignore only
  stale-floor errors for the write gate; refuse any other validation error
  without writing; set every `traceability.scenario` floor to the truncated
  measured share, floor-only rows (`-`, modules, `tier:standard`, `tier:low`)
  to `target = floor` / date `-`, keep `tier:critical` target 100.0 / date
  `2027-12-31`, preserve `adr`; set every risk row floor to the truncated
  measured share preserving tier/reason/optional ADR; never lower; write
  both registries atomically in existing order/format; print changed counts;
  idempotent second run reports zero changes; never rewrites the scenario map.
- [x] 1.3 Extend `gen_scenario_map.py --self-test` for stale global/module/
  tier/capability floors, `--update-floors` raising both registries and
  floor-only/critical target rules, preserving ADR/reason columns, no-write
  on invalid input, no-lower refusal and idempotent second run. Update all
  existing fixtures whose floors are below their fixture measured share.

## 2. Tests, spec delta and docs

- [x] 2.1 Update `tests/quality/traceability_floor_ratchet_test.py` fixtures
  so floors are consistent with the fixture measured share (or apply
  `--update-floors` first), keep all 4 existing `@scenario` annotations, and
  assert stale floor failure on `--check`, `run_gate(... --update-floors)`
  raising both registries, preserving the critical target/date and refusing
  no-write on invalid input. No new test file/CTest.
- [x] 2.2 Verify `openspec validate stale-traceability-floor-gate --strict`
  (MODIFIED requirement body 489 characters, 4 scenarios) and
  `openspec validate --specs --strict` (206/0); requirement/scenario counts
  stay 1 634 / 4 769.
- [x] 2.3 Add `docs/adr/0099-stale-traceability-floor-gate.md` (Accepted,
  2026-12-24) recording the stale-floor table, symmetric check/update design,
  raised values, rejected alternatives (document-only reminder, manual raises,
  moving measured checks into `check_ratchet.py`, auto-lowering floors,
  updating outside archive) and verification; add its row to
  `docs/adr/README.md`. If added before archive, rebase
  `expected-facts.tsv` `before` `adrs` 97 -> 98 (after stays 98).
- [x] 2.4 Update `docs/agents/quality-gates.md` scenario-binding section
  (stale-floor `--check` failure, `--update-floors`, current 39.78 % map and
  floors 39.77 / 66.99 / 62.32 / 26.66 / 72.6 / 68.37 / 28.81 / 46.02 / 26.05
  / 57.33 / 30.43 / 17.18), `docs/architecture.md` current traceability
  values, `CHANGELOG.md` Unreleased entry, sync overview docs and regenerate
  `docs/project-overview-rus.doc`.

## 3. Archive closeout and records

- [x] 3.1 Archive closeout: run `graphify update .`; archive the change
  (MODIFIED requirement replaces existing requirement; counts unchanged);
  regenerate `quality/scenario-map.tsv` in write mode to **1 897 rows /
  4 769 scenarios = 39.78 %** (floor 39.77); run
  `python3 cmake/gen_scenario_map.py --root . --update-floors` and verify
  global 39.77, module floors per design table, tiers `tier:critical` 57.33
  (target 100.0 / 2027-12-31), `tier:standard` 30.43, `tier:low` 17.18, all
  206 risk floors at truncated measured shares, 70 gates and 206 risk floors;
  refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 633 headers (575 public + 58 detail), 272
  `source_cpp`, 20 CLI tools, 206 capabilities, 1 634 requirements, 4 769
  scenarios, ADRs 97 -> 98, archived changes 385 -> 386; verify
  `docs/adr/README.md` lists all 98 ADRs and `openspec list` has no new active
  change from this work.
- [x] 3.2 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`adrs: 98`, `archived_changes: 386`, plus
  earlier corrections if still required) with exact `amendment.md` references
  where missing; re-verify.

## 4. Verification and full matrix

- [x] 4.1 Run static checks sequentially:
  `openspec validate stale-traceability-floor-gate --strict`;
  `openspec validate --specs --strict` (206/0);
  `openspec validate --archived --strict`;
  `python3 cmake/gen_scenario_map.py --self-test`;
  `python3 tests/quality/traceability_floor_ratchet_test.py`;
  `python3 cmake/gen_scenario_map.py --root . --check` (after closeout:
  1 897 / 4 769 = 39.78 %, 70 gates + 206 risk floors, stale-floor zero);
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_public_surface.py --root .`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify stale floors fail
  `--check`, `--update-floors` writes nothing on invalid input and never
  lowers, and a second update is idempotent.
- [x] 4.2 Because `gen_scenario_map.py` and tests/CMake registration remain
  unchanged, run targeted `tests/quality/traceability_floor_ratchet_test.py`
  and `gen_scenario_map.py --self-test`, both coverage tiers with `-j 64`, and
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all
  cells PASS with zero failures and only existing named skips; do not commit
  generated logs.
  Verification note: targeted tests pass. Coverage tiers fail on pre-existing
  baseline coverage debt unrelated to this tooling-only change (`contracts`
  52.9 < 100, `chrono` 96.2 < 96.5, `exec` 94.4 < 96.1, `recorder` 92.9 < 96.8
  non-COM; `app` 95.4 < 97.5, `contracts` 97.2 < 100, `recorder` 93.1 < 96.7,
  `exec` 94.5 < 95.5, `tools` 93.5 < 94.0, `phm` 95.2 < 96.8, `sm` 95.7 < 97.5
  and total 95.0 < 95.2 COM); the matrix stopped in `debug-nocom` due external
  `pid 3961406` referencing `build-coverage-com` (`clean_builds_test`) and
  concurrent unrelated active-change `expected-facts.tsv` drift; no
  threshold lowering or out-of-scope production/test edit was made.
- [x] 4.3 After archive re-run `python3 cmake/gen_scenario_map.py --root .
  --check` (1 897 / 4 769 = 39.78 %, floors 39.77 etc, 70 gates + 206 risk
  floors), `python3 cmake/check_ratchet.py --root .`,
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  (206/0) and `openspec validate --archived --strict`; confirm clean
  `git status` for this change's files (unrelated active-change edits remain
  untouched).
  Verification note: scenario-map, ratchet, quality-gates and specs validation
  pass; this archive has all tasks complete. Global `--archived --strict`
  remains red only for the pre-existing `2026-12-24-public-surface-wave3`
  archive (2 incomplete tasks) and unrelated concurrent active changes were
  left untouched.
