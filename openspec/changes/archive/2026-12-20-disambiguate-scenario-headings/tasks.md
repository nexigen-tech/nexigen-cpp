# Tasks

Spec-cleanup and test annotations only: no production edits, no behavior/API
changes, no new compiled targets, no lowering of any ratchet row.

## 0. Baseline

- [x] 0.1 Confirm current facts and map baseline: 431 bound / 4 348 = 9.91 %,
  floors global 9.91, `app` 40.82, `com` 36.54, `exec` 20.04, `core` 8.63,
  `canopen` 8.10, `hw` 7.29, `synchro` 100.0; duplicate headings in
  `com/publish-subscribe` and `exec/process-supervision`; ADRs 65, archived
  changes 345.

## 1. Disambiguate headings and bind the two distinct scenarios

- [x] 1.1 Rename the duplicate announcer heading in
  `openspec/specs/com/publish-subscribe/spec.md` and the RT-capability heading
  in `openspec/specs/exec/process-supervision/spec.md` to
  `a late consumer learns the schema from an announcer` and
  `A failed capability drop starts nothing`; keep requirement prose and all
  other scenarios unchanged.
- [x] 1.2 Add the two canonical `@scenario` annotations beside existing checks
  in `tests/com/com_vocabulary_test.cpp` (`test_schema_announcer`) and
  `tests/exec/execution_manager_test.cpp` (`test_rt_capability`); format C++.
- [x] 1.3 Regenerate `quality/scenario-map.tsv` and verify **433 data rows**
  (com 73, exec 78), 433 unique annotations, no duplicates/unknown headings,
  global 9.96 %, residual 3 915.

## 2. Ratchet, ADR and documentation

- [x] 2.1 Raise `quality/ratchet.tsv` `traceability.scenario` rows only:
  global `-` `9.91 → 9.95`, `com` `36.54 → 37.05`, `exec` `20.04 → 20.26`
  (adr `0067-disambiguate-scenario-headings.md`, target 100.0 dated
  2027-03-31); keep `app` 40.82 and `core`/`canopen`/`hw`/`synchro` rows
  byte-identical. Run `check_ratchet.py` and `gen_scenario_map.py --check`.
- [x] 2.2 Add `docs/adr/0067-disambiguate-scenario-headings.md` and a
  follow-up cross-reference in ADR 0066; update `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerate `.doc`),
  `quality/traceability.tsv` and `CHANGELOG.md` to 433 / 9.96 % / floors
  9.95, 37.05, 20.26 / residual 3 915.
- [x] 2.3 Ensure the archived `scenario-traceability-wave2` amendment records
  the historical 431 closure and annotates stale expected counts; keep
  `--check-change-facts` valid after this follow-up archives.

## 3. Verification and archive

- [x] 3.1 Run static gates sequentially and `openspec validate
  disambiguate-scenario-headings --strict`; run affected `nexigen_com_tests`
  and `nexigen_exec_tests` in COM and COM-free builds.
- [x] 3.2 Archive the change, update architecture facts twice (second clean),
  run `--check-change-facts` on this change and the amended wave-2 change,
  confirm `openspec validate --archived --strict` and `git status` clean after
  commit.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
