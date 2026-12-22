# Tasks

Tooling, quality tests, spec/docs and generated traceability artifacts only: no
production `include/`/`src/`/`tools/`/`examples/`/`benchmarks/` behavior
changes, no new compiled CMake target, no test removal/relaxation, no existing
floor lowering, no coverage-exclusion or budget change, and no scanner-root
expansion. Heavy builds/tests/coverage/matrix must run sequentially with
`-j 64`; never run heavy jobs concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD ab99ec58` (after
  `zero-header-size-budget`, ADR 0090): 19 modules, 604 headers (549 public +
  55 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 534
  requirements, 4 387 scenarios, 89 ADRs, 373 archived changes;
  `quality/scenario-map.tsv` 1 478 / 4 387 = 33.69 % (floor 33.69, residual
  2 909), 67 ratchet gates; no other active changes; report dirty files if any
  and stop if they overlap this change.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/risk-based-traceability` passes.
  Record per-capability bound/total shares (198 rows; 28 at 100 %, 166 at
  0 %, 32 with any binding), per-module shares and the 14 existing
  `traceability.scenario` ratchet rows for ADR 0091.

## 1. Risk registry and classification

- [x] 1.1 Create `quality/traceability-risk.tsv` with header
  `# capability<TAB>tier<TAB>floor<TAB>reason` and exactly 198 rows, one per
  capability under `openspec/specs/**/spec.md` (design D1/D2). Assign each
  capability `critical`, `standard` or `low` against the D2 criteria with a
  concise non-empty reason; set `floor` to the truncated measured share on the
  baseline (0 for the 166 unbound capabilities, 100 for the 28 fully bound
  ones, truncated share for partially bound ones). Record tier counts and
  floor distribution for ADR 0091.
- [x] 1.2 Validate the registry with a deterministic parser (can be in
  `cmake/gen_scenario_map.py` or a small shared helper): exact header, 4
  tab-separated columns, no surrounding/trailing whitespace, known tier,
  percentage floor in `[0, 100]`, non-empty reason, no duplicate capability,
  every capability covered, no stale row naming an absent capability. Errors
  name the row/line, capability and tier or floor as applicable.

## 2. Gate, ratchet and fixtures

- [x] 2.1 Extend `cmake/gen_scenario_map.py` per design D3: load and validate
  `quality/traceability-risk.tsv`; compute per-capability shares and tier
  shares (`tier:critical`, `tier:standard`, `tier:low`); enforce
  per-capability floors; recognize tier scopes alongside module scopes;
  remove the hard-coded `target == 100` rule for global/module scopes; keep
  general ratchet rules (`target >= floor`, target above floor needs an ISO
  target date, expired target date fails when measured < target); require
  `tier:critical` target 100, reject `tier:standard`/`tier:low` target 100;
  fail critical capabilities below 100 % once the critical target date has
  passed; add `--today YYYY-MM-DD` for deterministic expiry checks. Keep
  `--check` read-only, five-column map schema and deterministic diagnostics;
  update the module docstring and summary output (global, tier shares,
  capabilities below floor).
- [x] 2.2 Update `quality/ratchet.tsv` per design D4: keep all existing 14
  `traceability.scenario` floors byte-identical; convert the global and 13
  module rows to floor-only (`target = floor`, `target_date = -`) with ADR
  `0091-risk-based-traceability.md`; add the three tier rows
  (`tier:critical` floor measured, target 100, date `2027-12-31`;
  `tier:standard` floor measured, target = floor, date `-`;
  `tier:low` floor measured, target = floor, date `-`) with the same ADR.
  Do not change any non-traceability ratchet row; total rows 67 -> 70.
  Pre-archive keep the global floor 33.69; raise it to 33.79 only in the
  archive closeout.
- [x] 2.3 Extend `cmake/gen_scenario_map.py --self-test` fixtures to create a
  valid risk registry and tier rows; add cases for missing/unknown/stale/
  duplicate risk rows, malformed floor, per-capability floor failure, critical
  target requirement, standard/low target-100 rejection, expired dated target
  with `--today`, and global/module target below 100 accepted with date `-`.
  Update existing fixture ratchet rows to the new grammar and ensure no
  fixture depends on the current wall-clock date.
- [x] 2.4 Update `tests/quality/scenario_map_soundness_test.py` fixture roots
  to write a valid `quality/traceability-risk.tsv` for their capabilities and
  adjust the base ratchet fixture if needed so all existing soundness
  scenarios pass unchanged in intent.

## 3. Tests, spec scenarios and wiring

- [x] 3.1 Add `tests/quality/traceability_risk_test.py` (fixture trees only,
  never mutating the repository) with one exact
  `# @scenario quality/definition-of-done#<heading>` annotation beside each
  of the 7 new spec scenarios: critical capability misses a scenario, missing
  risk tier, unknown risk tier, stale risk row, per-capability floor falls,
  dated target missed, and standard/low target 100 rejected. Include positive
  pass fixtures (valid registry, floor met, critical target met before/at
  date, standard/low floor-only) and deterministic diagnostics assertions.
- [x] 3.2 Register `nexigen_traceability_risk_test` (runs
  `tests/quality/traceability_risk_test.py`) in both the Python-present and
  Python-absent branches of `tests/CMakeLists.txt` (absent branch uses the
  existing skip-return-77 pattern); no compiled target. Confirm the new
  annotations remain provisional before archive (map stays 1 478 / 4 387 =
  33.69 %).
- [x] 3.3 Verify the spec delta:
  `openspec validate risk-based-traceability --strict` (requirement body 498
  characters, 13 scenarios in the modified requirement, net +7 after archive)
  and `openspec validate --specs --strict` (198/0; counts still 1 534 / 4 387
  before archive).

## 4. ADR, documentation and closeout

- [x] 4.1 Add `docs/adr/0091-risk-based-traceability.md` (Accepted,
  2026-12-22, after ADR 0090) recording baseline distribution, tier criteria,
  initial tier counts and floors, target revision (`2027-12-31` critical;
  floor-only standard/low), per-capability floor semantics, rejected
  alternatives (flat 100 % target, module-only tiers, prose-only policy,
  immediate 100 % with no transition, removing module/global floors, automatic
  path-based inference), measured final share/floor and verification. Add its
  row to `docs/adr/README.md` (area map and ADR index). If added before
  archive, rebase `expected-facts.tsv` `before` `adrs` 89 -> 90 (after stays
  90).
- [x] 4.2 Update `docs/agents/quality-gates.md` Scenario binding section for
  the risk registry, tier scopes, per-capability floors, dated targets and
  current state after archive **1 485 / 4 394 = 33.80 %** (floor 33.79,
  residual 2 909, 70 ratchet gates, existing module floors unchanged) and
  `nexigen_traceability_risk_test` registration. Update
  `quality/traceability.tsv` note for `quality/definition-of-done`, sync
  active current counts in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` + regenerate
  `docs/project-overview-rus.doc`, and add an Unreleased `CHANGELOG.md`
  entry.
- [x] 4.3 In archive closeout regenerate `quality/scenario-map.tsv` in write
  mode (7 new bound scenarios -> 1 485 rows / 4 394 scenarios = 33.80 %) and
  raise only the global `traceability.scenario` floor 33.69 -> 33.79; keep
  all module/tier floors as set at implementation and all non-traceability
  ratchet rows byte-identical. Verify `python3 cmake/check_ratchet.py --root .`
  reports 70 gates and `python3 cmake/gen_scenario_map.py --root . --check`
  passes read-only.

## 5. Verification, full matrix and archive

- [x] 5.1 Run pre-archive static checks sequentially:
  `openspec validate risk-based-traceability --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/gen_scenario_map.py --self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` (1 478 / 4 387 =
  33.69 %, 70 gates, read-only);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 tests/quality/traceability_risk_test.py`;
  `python3 tests/quality/scenario_map_soundness_test.py`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify a missing/unknown
  risk row fails, a standard/low target 100 fails, an expired critical target
  fails, and `--check` never rewrites the map; leave the repository clean of
  scratch files.
- [x] 5.2 Because `tests/CMakeLists.txt` adds a Python CTest, run
  `scripts/validate.sh --tier ci --j 64` (or documented canonical tiers with
  `-j 64`), targeted quality CTests including
  `nexigen_scenario_map_selftest`, `nexigen_scenario_map_soundness_test`,
  `nexigen_traceability_risk_test`, `nexigen_packaging_tests`, then both
  coverage tiers with `-j 64` and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [x] 5.3 Archive closeout: run `graphify update .`; archive the change merging
  the modified `quality/definition-of-done` requirement; regenerate
  `quality/scenario-map.tsv` in write mode to **1 485 rows / 4 394 scenarios =
  33.80 %** (floor 33.79, residual 2 909, 70 gates) and raise the global
  ratchet floor; run `python3 cmake/gen_scenario_map.py --root . --check` and
  verify read-only pass; refresh generated facts regions with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 604 headers (549 public + 55 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 534,
  scenarios 4 387 -> 4 394, ADRs 89 -> 90, archived changes 373 -> 374;
  regenerate `docs/project-overview-rus.doc`; verify `docs/adr/README.md`
  lists all 90 ADRs and `openspec list` is empty.
- [x] 5.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`scenarios: 4394`, `adrs: 90`,
  `archived_changes: 374`, plus any earlier corrections still required) with
  exact `amendment.md` references where missing; re-verify. Run final
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`, `scripts/run-quality-gates.sh`, and
  confirm clean `git status` after commit (or report uncommitted if no commit
  was requested).
