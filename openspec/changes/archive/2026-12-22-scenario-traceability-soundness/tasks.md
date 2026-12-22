# Tasks

Tooling, quality tests, spec/docs and generated traceability artifacts only: no
production `include/`/`src/`/`tools/`/`examples/`/`benchmarks/` behavior changes,
no new compiled CMake target, no test removal/relaxation, no threshold/floor
lowering, no coverage-exclusion or budget changes, and no scanner-root
expansion. Heavy builds/tests/coverage/matrix must run sequentially with
`-j 64`; never run heavy jobs concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD 78fa19f0`: 19 modules, 603 headers
  (549 public + 54 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 532 requirements, 4 374 scenarios, 85 ADRs, 369 archived changes;
  `quality/scenario-map.tsv` 1 465 / 4 374 = 33.49 % (floor 33.49, residual
  2 909), 67 ratchet gates; no other active changes; report dirty files if any
  and stop if they overlap this change.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/scenario-traceability-soundness`
  passes. Record the annotation inventory (111 source files / 1 465 rows),
  the 190 rows naming non-existent tests, 491 rows disagreeing with
  `quality/traceability.tsv`, and prototype owner-resolution counts before
  editing.

## 1. Static ownership index and validated CI evidence

- [x] 1.1 Implement the static CMake ownership index in
  `cmake/gen_scenario_map.py` per design D1: balanced command scanning of
  `tests/CMakeLists.txt`, `tools/CMakeLists.txt`, `tools/*/CMakeLists.txt` and
  `benchmarks/**/CMakeLists.txt`; `${CMAKE_CURRENT_SOURCE_DIR}` /
  `${CMAKE_CURRENT_LIST_DIR}` / `${PROJECT_SOURCE_DIR}` /
  `${CMAKE_SOURCE_DIR}` expansion; repository-relative path matching;
  `add_executable` + test `COMMAND` target ownership; union of all `add_test`
  definitions per name across `if/else` branches; command-argument path
  ownership for scripts, nested `bash -c` paths and negative-compile path
  arguments; quoted-include closure ownership for shared `.hpp` test support
  files; ambiguity/resolution errors naming source and line. Do not add an
  override registry. Re-measure exact owner counts and record them for ADR
  0087.
- [x] 1.2 Add `cmake/ci_evidence.py` per design D2: parse
  `quality/ci-evidence.tsv` with header `# id\tworkflow\tjob\tpath`, validate
  workflow file existence, top-level job key and step `run` text (inline and
  `|` blocks) invoking the path as a command token, reject malformed/duplicate/
  empty rows, unknown workflows/jobs/paths and non-annotation-root paths, and
  return `id -> source paths` plus deterministic errors naming id, workflow and
  job. No PyYAML or GitHub Actions dependency.
- [x] 1.3 Create `quality/ci-evidence.tsv` with the two validated rows for
  `packaging-smoke` (`ci.yml`, jobs `clang` and `com`, path
  `tests/packaging/smoke_test.sh`). Keep `tests/packaging/smoke_test.sh`
  unregistered in CTest; its 9 annotations resolve to `ci:packaging-smoke`,
  while `tests/packaging/packaging_contract_test.py` keeps its CTest owner
  `nexigen_packaging_tests`.
- [x] 1.4 Wire owner resolution and `ci:` evidence into
  `cmake/gen_scenario_map.py` per design D3: every annotation resolves to
  exactly one CTest or `ci:` owner; fail unresolved, ambiguous, duplicate
  `(capability, scenario)` annotations (naming both sources), and owners absent
  from the capability's `quality/traceability.tsv` row for counted bindings.
  Keep active-change provisional annotations recognized and owner-resolved but
  uncounted/not row-checked until archive.
- [x] 1.5 Make `--check` read-only per design D3: serialize expected map rows,
  compare with committed `quality/scenario-map.tsv`, fail naming the changed
  row count on drift/missing output and never write. In default write mode
  refuse to write while validation errors exist. Keep five-column schema and
  deterministic ordering; pre-commit/quality-gate runner invokes `--check`.
- [x] 1.6 Update `cmake/check_traceability.py` to accept validated `ci:<id>`
  identifiers from `cmake/ci_evidence.py` alongside CMake/CTest test names,
  reject absent/invalid registry ids with identifier/workflow/job diagnostics,
  and keep dangling-test and unmapped-capability failures unchanged.

## 2. Tests, reconciliation and spec scenarios

- [x] 2.1 Extend `cmake/gen_scenario_map.py --self-test` with fixtures for
  static executable/script/negative-compile/nested path ownership, duplicate
  `if/else` `add_test` branch union, shared-header include ownership,
  unresolved/ambiguous source, duplicate annotation, unlisted owner, stale
  read-only `--check` failure, no-write on validation errors, and valid/invalid
  `ci:` evidence. Update existing fixtures to register their annotated sources
  through fixture CMake files.
- [x] 2.2 Extend `cmake/check_traceability.py --self-test` with a valid
  `ci:` identifier accepted through the registry/workflow fixture, a missing
  `ci:` id rejected, and a mismatched workflow job/path rejected; keep
  existing missing/dangling/unknown/empty cases passing.
- [x] 2.3 Regenerate `quality/scenario-map.tsv` in write mode and reconcile
  `quality/traceability.tsv` per design D4: keep all 1 465 existing
  `(capability, scenario)` pairs, re-own 647 `test` cells (9 to
  `ci:packaging-smoke`), append missing resolved owners to existing capability
  rows (44 ids across 17 capabilities; include
  `ci:packaging-smoke` for `packaging`), preserving existing row order, notes
  and ids. Verify `python3 cmake/check_traceability.py --root .` and
  `python3 cmake/gen_scenario_map.py --root . --check` pass with share still
  33.49 % (1 465 / 4 374, 67 gates).
- [x] 2.4 Add `tests/quality/scenario_map_soundness_test.py` and register CTest
  `nexigen_scenario_map_soundness_test` in both the Python-present and
  Python-absent branches of `tests/CMakeLists.txt` (Python-absent branch
  existing skip-return-77 pattern; no compiled target). Cover the 7 spec
  scenarios with temporary fixture trees invoking the gate scripts, never
  mutating the repository: unresolved source, ambiguous owner, duplicate
  annotation, stale map read-only/no rewrite, owner omitted from traceability
  row, valid `ci:` evidence accepted by both gates, and missing/unvalidated
  `ci:` evidence rejected naming id/workflow/job. Add one
  `# @scenario quality/definition-of-done#<heading>` annotation beside each
  assertion, add `nexigen_scenario_map_soundness_test` to the
  `quality/definition-of-done` traceability row, and confirm pre-archive
  annotations are provisional (map stays 1 465 rows).
- [x] 2.5 Verify the spec delta:
  `openspec validate scenario-traceability-soundness --strict` (body 483
  characters, 7 scenarios, existing headings untouched) and
  `openspec validate --specs --strict` (198 passed / 0 failed, counts still
  1 532 / 4 374 before archive).

## 3. ADR, documentation and ratchet

- [x] 3.1 Add `docs/adr/0087-scenario-traceability-soundness.md` (Accepted,
  2026-12-22, after ADR 0086) recording baseline, static CMake owner index,
  `ci:` evidence model, gate fail-closed/read-only behavior, rejected
  alternatives (synthetic module test ids, silent duplicate first-wins,
  write-on-check, override registry without a current ambiguity, unvalidated CI
  paths, scanner-root expansion), measured owner/traceability counts, final map
  and floor, and verification. Add its row to `docs/adr/README.md` (area map and
  ADR index). If added before archive, rebase `expected-facts.tsv` `before`
  `adrs` 85 → 86 (after stays 86).
- [x] 3.2 Update `docs/agents/quality-gates.md` Scenario binding section:
  `--check` is read-only, owner resolution through CMake/CTest and validated
  `ci:` evidence, failure modes (unresolved, ambiguous, duplicate, unlisted
  owner, stale map, invalid CI row), current state after archive **1 472 /
  4 381 = 33.60 %** (floor **33.59**, residual 2 909, 67 gates, 12 module
  floors unchanged), and `nexigen_scenario_map_soundness_test` registration.
  Update `quality/traceability.tsv` notes where needed, sync active current
  counts in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` + regenerate
  `docs/project-overview-rus.doc`, and add an Unreleased `CHANGELOG.md` entry.
- [x] 3.3 In archive closeout update only the global `traceability.scenario`
  row in `quality/ratchet.tsv` from floor **33.49** to **33.59** with ADR
  reference `0087-scenario-traceability-soundness.md`; keep the other 66 gate
  rows byte-identical and do not change the 12 existing module floors. Verify
  `python3 cmake/check_ratchet.py --root .` reports 67 gates.

## 4. Verification, full matrix and archive

- [x] 4.1 Run pre-archive static checks sequentially:
  `openspec validate scenario-traceability-soundness --strict`;
  `openspec validate --specs --strict` (198/0);
  `openspec validate --archived --strict`;
  `python3 cmake/gen_scenario_map.py --self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` (1 465 / 4 374 =
  33.49 %, 67 gates, read-only);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 tests/quality/scenario_map_soundness_test.py`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `python3 cmake/report_test_cycle.py --self-test`;
  `scripts/run-quality-gates.sh`. In a temporary copy verify a stale map fails
  `--check` without being rewritten and an invalid `ci:` row fails both gates;
  leave the repository clean of scratch files.
- [x] 4.2 Because `tests/CMakeLists.txt` adds a Python CTest, run
  `scripts/validate.sh --tier ci --j 64` (or documented canonical tiers with
  `-j 64`), targeted quality CTests including
  `nexigen_scenario_map_selftest`, `nexigen_scenario_map_soundness_test`,
  `nexigen_packaging_tests`, then both coverage tiers with `-j 64` and the
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all
  cells PASS with zero failures and only existing named skips; do not commit
  generated logs.
- [x] 4.3 Archive closeout: run `graphify update .`; archive the change merging
  the `quality/definition-of-done` delta; regenerate `quality/scenario-map.tsv`
  in write mode to **1 472 rows / 4 381 scenarios = 33.60 %** (floor 33.59,
  residual 2 909, 67 gates) and update the global ratchet row; run
  `python3 cmake/gen_scenario_map.py --root . --check` and verify read-only
  pass; refresh generated facts regions with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean); verify facts: 19 modules, 603 headers (549 public + 54 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532 →
  1 533, scenarios 4 374 → 4 381, ADRs 85 → 86, archived changes 369 → 370;
  regenerate `docs/project-overview-rus.doc`; verify
  `docs/adr/README.md` lists all 86 ADRs and `openspec list` is empty.
- [x] 4.4 Run `--check-change-facts` on the new archive and every predecessor
  archive carrying `expected-facts.tsv`; append same-commit `amendment.md`
  entries for changed actual facts (`requirements: 1533`, `scenarios: 4381`,
  `adrs: 86`, `archived_changes: 370`, plus any earlier corrections still
  required) with exact `amendment.md` references where missing; re-verify.
  Run final `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`, `scripts/run-quality-gates.sh`, and
  confirm clean `git status` after commit (or report uncommitted if no commit
  was requested).
