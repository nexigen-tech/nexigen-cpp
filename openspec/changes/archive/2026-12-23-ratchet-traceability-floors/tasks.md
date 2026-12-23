# Tasks

Tooling, quality tests, spec/docs and generated traceability artifacts only: no
production `include/`/`src/`/`tools/`/`examples/`/`benchmarks/` behavior
changes, no new compiled CMake target, no test removal/relaxation, no floor
lowering, no coverage-exclusion or budget change, and no scanner-root
expansion. Heavy builds/tests/coverage/matrix must run sequentially with
`-j 64`; never run heavy jobs concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 9082697f` (after
  `suite-platform-orchestration`, ADR 0092): 19 modules, 608 headers (553
  public + 55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 564 requirements, 4 503 scenarios, 91 ADRs, 376 archived changes;
  `quality/scenario-map.tsv` 1 622 / 4 503 = 36.02 % (floor 33.79, residual
  2 881), 70 ratchet gates; no other active changes; report dirty files if any
  and stop if they overlap this change.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/ratchet-traceability-floors` passes.
  Record the measured-vs-floor table from design.md (global, 13 module scopes,
  3 tier scopes, 198 per-capability rows) for ADR 0093.

## 1. Risk registry baseline ratchet

- [x] 1.1 Extend `cmake/check_ratchet.py` per design D2: add `RISK_FILE`,
  `--risk-file`/`--risk-baseline`, risk parser (4 columns plus optional fifth
  `adr` column; validate header, whitespace, tier, floor range, reason,
  duplicates, optional ADR filename), baseline loading via `git show
  <git-ref>:quality/traceability-risk.tsv` or explicit baseline file, and
  comparison by capability (removed row for an existing capability fails;
  lowered floor fails naming capability, baseline floor and new floor unless
  the fifth-column ADR exists and mentions `traceability.risk` and the
  capability; raised floor accepted; removed capability allows row cleanup).
  Preserve exit codes and ratchet output; update module docstring/usage.
- [x] 1.2 Extend `cmake/check_ratchet.py --self-test` with risk fixtures:
  malformed header/row/floor/tier/duplicate, lowered floor rejected, raised
  floor accepted, ADR-backed decrease accepted (valid ADR mentioning
  `traceability.risk` and capability), ADR missing/not mentioning gate or
  capability rejected, removed row for existing capability rejected, removed
  capability accepted. Keep existing ratchet self-tests passing.

## 2. Tests, spec scenarios and wiring

- [x] 2.1 Add `tests/quality/traceability_floor_ratchet_test.py` (fixture trees
  only, never mutating the repository) with one exact
  `# @scenario quality/definition-of-done#<heading>` annotation beside each
  of the 4 new spec scenarios: `Measured growth raises the floor`,
  `Per-capability floor decrease is rejected`,
  `ADR-backed floor decrease is accepted`, `Removed risk row is rejected`.
  Use temporary `--baseline`/`--risk-baseline` files and temporary ADR/spec
  trees; assert deterministic diagnostics naming capability, baseline and new
  floor.
- [x] 2.2 Register `nexigen_traceability_floor_ratchet_test` (runs
  `tests/quality/traceability_floor_ratchet_test.py`) in both the
  Python-present and Python-absent branches of `tests/CMakeLists.txt` (absent
  branch uses the existing skip-return-77 pattern); no compiled target.
  Confirm the new annotations remain provisional before archive (map stays
  1 622 / 4 503 = 36.02 %).
- [x] 2.3 Verify the spec delta:
  `openspec validate ratchet-traceability-floors --strict` (requirement body
  456 characters, 4 scenarios) and `openspec validate --specs --strict`
  (198/0; counts still 1 564 / 4 503 before archive). If
  `gen_scenario_map.py` needs to accept the optional fifth risk column, update
  `load_risk` and its self-test without changing the four-column real registry.

## 3. ADR, documentation and closeout

- [x] 3.1 Add `docs/adr/0093-traceability-floor-ratchet.md` (Accepted,
  2026-12-23, after ADR 0092) recording the baseline table, after-archive
  floors (global 36.07; module values per design; tier critical 51.50, standard
  29.99, low 16.74), per-capability baseline rule and optional ADR override,
  rejected alternatives (prose-only shrink-only rule, raising only global/tier
  floors, putting 198 floors into `ratchet.tsv`, accepting silent decreases),
  and verification. Add its row to `docs/adr/README.md` (area map and ADR
  index). If added before archive, rebase `expected-facts.tsv` `before` `adrs`
  91 -> 92 (after stays 92).
- [x] 3.2 Update `docs/agents/quality-gates.md` Scenario binding section for
  the post-archive state **1 626 / 4 507 = 36.08 %** (floor **36.07**, residual
  **2 881**, 70 gates), raised module/tier floors, the risk baseline
  comparison and optional ADR override, and
  `nexigen_traceability_floor_ratchet_test` registration. Update
  `docs/architecture.md` traceability row, sync active current counts in
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` + regenerate `docs/project-overview-rus.doc`,
  and add an Unreleased `CHANGELOG.md` entry.
- [x] 3.3 Archive closeout: run `graphify update .`; archive the change merging
  the ADDED requirement; regenerate `quality/scenario-map.tsv` in write mode to
  **1 626 rows / 4 507 scenarios = 36.08 %** (measured 36.0772 %, floor 36.07,
  residual 2 881); raise all 17 `traceability.scenario` floors in
  `quality/ratchet.tsv` to the truncated measured shares (global 36.07; module
  `app` 62.63, `recorder` 56.45, `hub` 40.0, `tracing` 26.14, `com` 68.02,
  `core` 8.63, `canopen` 50.45, `exec` 63.80, `metrics` 28.40, `logging` 45.63,
  `chrono` 24.46, `hw` 45.13, `synchro` 100.0; tiers `critical` 51.50 target
  100.0/2027-12-31, `standard` 29.99, `low` 16.74), setting floor-only
  target = floor and date `-`, ADR `0093-traceability-floor-ratchet.md`, 70
  gates; raise all 198 per-capability floors in
  `quality/traceability-risk.tsv` to the truncated measured share (never lower
  a row; verify `capabilities_below_floor 0`). Refresh generated facts regions
  with `python3 cmake/check_architecture_docs.py --root . --write` twice
  (second clean); verify facts: 19 modules, 608 headers (553 public + 55
  detail), `source_cpp` 253, CLI tools 20, capabilities 198, requirements
  1 564 -> 1 565, scenarios 4 503 -> 4 507, ADRs 91 -> 92, archived changes
  376 -> 377; verify `docs/adr/README.md` lists all 92 ADRs and `openspec list`
  is empty.
- [x] 3.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`requirements: 1565`, `scenarios: 4507`,
  `adrs: 92`, `archived_changes: 377`, plus any earlier corrections still
  required) with exact `amendment.md` references where missing; re-verify.

## 4. Verification and full matrix

- [x] 4.1 Run pre-archive static checks sequentially:
  `openspec validate ratchet-traceability-floors --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test` (70 gates and
  198 risk floors accepted);
  `python3 cmake/gen_scenario_map.py --self-test` and
  `--root . --check` (1 622 / 4 503 = 36.02 %, 70 gates, read-only);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 tests/quality/traceability_floor_ratchet_test.py`;
  `python3 tests/quality/traceability_risk_test.py`;
  `python3 tests/quality/scenario_map_soundness_test.py`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify a lowered
  per-capability floor fails without ADR, ADR-backed decrease passes, removed
  row fails, and `--check` never rewrites the map; leave the repository clean
  of scratch files.
- [ ] 4.2 Because `tests/CMakeLists.txt` adds a Python CTest, run
  `scripts/validate.sh --tier ci --j 64` (or documented canonical tiers with
  `-j 64`), targeted quality CTests including
  `nexigen_scenario_map_selftest`, `nexigen_scenario_map_soundness_test`,
  `nexigen_traceability_risk_test`,
  `nexigen_traceability_floor_ratchet_test`, `nexigen_packaging_tests`, then
  both coverage tiers with `-j 64` and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero failures and
  only existing named skips; do not commit generated logs.
- [ ] 4.3 After archive closeout re-run
  `python3 cmake/check_ratchet.py --root .` (70 gates and 198 raised risk
  floors accepted), `python3 cmake/gen_scenario_map.py --root . --check`
  (1 626 / 4 507 = 36.08 %, floor 36.07, 70 gates, read-only pass),
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  (198/0) and `openspec validate --archived --strict`; confirm clean
  `git status` after commit (or report uncommitted if no commit was requested).
