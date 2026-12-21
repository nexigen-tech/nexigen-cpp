# Tasks

Run builds/tests/coverage/matrix sequentially with `-j 64`; never run two heavy
jobs concurrently (AGENTS.md). Tooling, spec, tests, ADR and docs only: no
production/header/source/tool/CMake/coverage-exclusion/compile-budget/
test-cycle-budget changes. Keep gate behavior deterministic and fail-closed.
Remember the active change's `expected-facts.tsv` `before` must match computed
facts while working; adding ADR 0071 changes `adrs` 69 → 70, so archive the
change in the same staged commit as the ADR and `--write` refresh.

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD b976b2e`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 525 requirements, 4 351 scenarios, 69 ADRs, 353 archived changes; no active
  changes. Confirm all 22 archived changes with `expected-facts.tsv` pass
  `--check-change-facts` and `openspec validate --archived --strict` is 353/0.
  Record current `check_architecture_docs.py` self-test and quality-gates test
  baseline.

## 1. Implement archived-facts enforcement in the architecture-docs gate

- [x] 1.1 Add `check_archived_changes(root, facts)` to
  `cmake/check_architecture_docs.py` per design D1/D2: scan directories directly
  under `openspec/changes/archive/`; skip archives without `expected-facts.tsv`
  (legacy accepted); parse present files with `parse_expected_facts` using the
  archive-relative source path; compare `after` with computed facts; on
  mismatch delegate to `validate_amendment(change_dir, mismatches)`; return
  deterministic errors naming archive path, `expected after <want>, actual
  <actual>` and `amendment.md: <reason>` when invalid; pass matching records and
  valid amendments.
- [x] 1.2 Call `check_archived_changes` from `run()` alongside
  `check_active_changes`: append both error lists in check mode; in `--write`
  refuse to rewrite any facts region while active or archived change errors
  exist, printing all errors and `architecture-facts: N mismatch(es)` before
  returning 1; keep the existing success summary and leave
  `--check-change-facts <dir>` behavior unchanged. Update the module docstring
  and CLI help to mention archived expected-facts enforcement.
- [x] 1.3 Update the `scripts/run-quality-gates.sh` header comment to state
  that the architecture-docs gate checks active and archived change facts
  (no new gate step needed; hooks, CTest and `scripts/validate.sh` already call
  the default gate).

## 2. Spec delta, ADR and documentation

- [x] 2.1 Create
  `openspec/changes/enforce-archived-facts/specs/quality/architecture-facts/spec.md`
  with `# Spec Delta`, `## ADDED Requirements` and the requirement
  `Archived changes with expected-facts are verified in static gates` plus the
  five scenarios from design D5. Do not modify existing requirements/scenarios;
  verify `openspec validate enforce-archived-facts --strict`.
- [x] 2.2 Add `docs/adr/0071-archive-facts-static-gate.md` (Accepted,
  2026-12-21): context (21 archives stale after `mutation-wave1`; fast ladder
  did not check archived facts), decision (normal gate enforces archived
  `expected-facts.tsv` via reused amendment validation; legacy archives
  accepted; `--write` fail-closed; selected helper unchanged), rejected
  alternatives and consequences. Ensure the ADR names the gates and the
  `quality/architecture-facts` capability.
- [x] 2.3 Update `docs/agents/quality-gates.md`: Architecture documentation
  parity bullet mentions archived `expected-facts.tsv` validation; Archive
  facts verification paragraph and items 2/3/7 reflect that the normal static
  gate now enforces archived after/amendment records, legacy archives without
  the file remain accepted, `--write` refuses active or archived drift, and
  `--check-change-facts <dir>` remains the selected-change comparator; remove
  the stale sentence that the fast ladder deliberately does not check archived
  facts and state that successor amendments are caught by the normal gate in
  the same commit. Update `quality/traceability.tsv`
  `quality/architecture-facts` note/tests and add an Unreleased
  `enforce-archived-facts` section to `CHANGELOG.md`.

## 3. Tests

- [x] 3.1 Extend `cmake/check_architecture_docs.py --self-test` with direct
  archived-change scenarios: legacy archive accepted; matching `after`
  accepted; stale archive without amendment rejected (archive path, fact
  expected/actual, `amendment.md: file not found`); valid amendment accepted;
  malformed archived `expected-facts.tsv` rejected naming path/row; keep all
  existing self-test cases passing.
- [x] 3.2 Extend `tests/quality/architecture_docs_gate_test.py`:
  - stale archived change without amendment fails `run_gate()` naming archive
    path, expected/actual and amendment reason;
  - valid archived amendment passes `run_gate()`;
  - malformed archived `expected-facts.tsv` fails naming archive path/row;
  - `run_gate(write=True)` refuses and leaves generated docs regions
    unchanged while an archived change is stale;
  - legacy archive without `expected-facts.tsv` still passes (existing test).
- [x] 3.3 Extend `tests/quality/architecture_facts_integration_test.py` with
  an entrypoint scenario on a temporary copy of the tree: a stale archived
  change makes `scripts/run-quality-gates.sh` and the CTest
  `nexigen_architecture_docs_gate` command fail on the same archive
  path/fact; adding a valid amendment and reference makes both pass. Keep
  existing active-change, stale-document and pre-commit hook scenarios green.
- [x] 3.4 Run the gate test suites:
  `python3 tests/quality/architecture_docs_gate_test.py`,
  `python3 tests/quality/architecture_facts_integration_test.py`, and
  `python3 cmake/check_architecture_docs.py --self-test`; confirm no test
  writes to the repository.

## 4. Verification and archive

- [x] 4.1 Run static gates sequentially: `openspec validate
  enforce-archived-facts --strict`; `python3 cmake/check_architecture_docs.py
  --root .`; `python3 cmake/check_architecture_docs.py --root .
  --check-change-facts` on all 22 archived changes with `expected-facts.tsv`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `python3 cmake/report_test_cycle.py
  --self-test`; `openspec validate --archived --strict` (353 passed / 0 failed
  before archive).
- [x] 4.2 Verify the normal gate catches an intentional temporary stale
  archive in a scratch copy/temporary fixture (not the repository) and passes
  after a valid amendment; restore any temporary files and confirm the
  repository tree is clean of scratch artifacts.
- [x] 4.3 Run `scripts/validate.sh --tier ci --j 64` (or documented canonical
  sequential tiers with `-j 64`) to confirm `architecture_docs` runs the
  extended gate in the full local validation path; run affected quality
  CTest entries and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures, existing named
  skips only; no budget/exclusion changes.
- [x] 4.4 Inspect `git diff --name-status` for planned files only:
  `cmake/check_architecture_docs.py`, `scripts/run-quality-gates.sh`,
  `tests/quality/architecture_docs_gate_test.py`,
  `tests/quality/architecture_facts_integration_test.py`,
  `openspec/changes/enforce-archived-facts/**`,
  `openspec/specs/quality/architecture-facts/spec.md` (after archive),
  `docs/adr/0071-archive-facts-static-gate.md`,
  `docs/agents/quality-gates.md`, `quality/traceability.tsv`,
  `CHANGELOG.md`, and generated facts regions/README after `--write`. Run
  `graphify update .`, archive the change, run
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, headers 620 (567+53), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1525 → 1526, scenarios
  4351 → 4356, ADRs 69 → 70, archived changes 353 → 354. Run
  `--check-change-facts` on the archived change and on all affected
  predecessor archives per quality-gates item 7; add append-only amendments
  for the new `requirements`/`scenarios`/`adrs`/`archived_changes` values in
  the same commit, then confirm `scripts/run-quality-gates.sh` passes with the
  new gate and `openspec list` is empty, `git status` clean.

Archive evidence: archived as `2026-12-21-enforce-archived-facts` with the
main spec updated (requirements 1 526, scenarios 4 356) and facts written twice
(second clean: modules 19, headers 620 = 567+53, `source_cpp` 249, CLI tools
20, capabilities 198, requirements 1 526, scenarios 4 356, ADRs 70, archived
changes 354). Append-only successor amendments were added to all 22 predecessor
archives (`requirements` 1 526, `scenarios` 4 356, `adrs` 70,
`archived_changes` 354) and every archived `--check-change-facts` passes.
Because the five new `quality/architecture-facts` scenarios lower the global
scenario-binding share below the locked 17.72 floor, `cmake/gen_scenario_map.py`
now accepts `# @scenario` annotations in Python tests and the five scenarios
are bound to the new gate tests (776 / 4 356 = 17.81 %, no threshold change).
Quality gate suites, shared `scripts/run-quality-gates.sh`, affected quality
CTest entries, and all eight sequential matrix cells pass with only the named
skips (`can_vcan_smoke`, `nexigen_install_surface_test`); `validate.sh --tier
ci` debug build/ctest passed while the pre-existing build-release/asan/tsan
tree checks were absent locally and are covered by the full matrix.
