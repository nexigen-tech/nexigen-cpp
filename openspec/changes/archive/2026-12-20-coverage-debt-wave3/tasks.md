# Tasks

Build, run coverage and matrix sequentially with `-j 64`; never run heavy
builds/tests in parallel (AGENTS.md). Do not lower floors/targets, add
exclusions for executable code, remove assertions, or add production changes.
New tests belong in existing suites; keep test functions within CCN ≤12 target
(≤15 hard).

## 0. Baseline and fresh uncovered inventory

- [x] 0.1 Confirm current baseline facts (including any just-archived active
  change): 19 modules, 620 headers (567 + 53), 249 `src/` `.cpp`, 20 CLI tools,
  198 capabilities, 1 524 requirements, 4 348 scenarios, 61 ADRs, 341 archived
  changes; `quality/ratchet.tsv` dated coverage rows as listed in
  `proposal.md`; `quality/coverage-exclusions.tsv` unchanged. Stop if a
  concurrent change modifies coverage/test files or active baseline differs.
- [x] 0.2 Record baseline coverage for the four mandatory targets from a fresh
  sequential canonical run (or current green logs if newer than HEAD):
  `coverage.module.com app` (floor 94.8, target 96.7), file floors
  `phm/claim_publisher.hpp` 82.8/99.0, `phm/supervised_entity.hpp` 94.4/99.0,
  `chrono/time_sync_monitor.cpp` 98.2/99.0; plus current product-only viewer/
  tool levels (`canview` ≤89.2+, `logview` 88+, `videoview` 88+, `tools` 94+).
  Capture per-file uncovered line lists for app COM and the three target files
  with gcov (do not commit logs); record in ADR 0063 draft.

## 1. App COM coverage → ≥ 96.7 %

- [x] 1.1 Extend existing `tests/app/` suites (and COM-gated app test files
  already registered under `nexigen_app_*` CTest names) for the lowest
  uncovered production branches in the fresh app COM gcov: built-in COM
  application/policy creation and rollback failures, telemetry-core signal/
  watcher/worker init failure paths, supervision settings/readiness/report
  error arms, settings/bootstrap diagnostic formatting, input/output
  store/drain/loss failure arms and policy hook errors. Preserve existing test
  names/assertions; add deterministic assertions (no sleeps; inject clocks/
  faults only through existing hooks).
- [x] 1.2 Re-run COM coverage sequentially and verify `coverage.module.com app`
  reaches ≥ 96.7 % line (record covered/total and branch). If short, cover the
  next-lowest uncovered app files; never edit an exclusion or lower the floor.
  Check the non-COM app floor remains green.

## 2. File coverage targets → ≥ 99.0 %

- [x] 2.1 `include/nexigen/phm/claim_publisher.hpp`: extend existing
  `tests/phm/phm_test.cpp` (and existing PHM/COM test binaries) for every
  uncovered claim publish/lease/health/abort/error/identity/transport branch in
  the fresh file gcov; verify the file gate reports ≥ 99.0 %.
- [x] 2.2 `include/nexigen/phm/supervised_entity.hpp`: extend existing PHM/exec
  tests for uncovered checkpoint/health/report/recovery/expiry/guard/error
  branches; verify the file gate reports ≥ 99.0 %.
- [x] 2.3 `src/chrono/time_sync_monitor.cpp`: extend existing chrono time-base/
  time-sync tests for uncovered monitor state/timeout/clock-fault/error
  branches using deterministic clock hooks; verify file gate ≥ 99.0 %.
- [x] 2.4 If any of 2.1–2.3 remains short because a branch is genuinely
  unreachable/platform-only, do not add an exclusion or claim success: record
  exact file/line/reason and measured floor in ADR 0063, continue other tasks,
  and report the honest miss.

## 3. `com` residual audit

- [x] 3.1 Re-enumerate the 78 uncovered `com` lines from ADR 0058 in a fresh
  COM coverage run; extend existing `tests/com/` suites for all reachable
  failure/error arms (event time source, raw subscriber, consumer/set/waitset,
  field writer, publisher/transport and schema paths). Do not add new compiled
  targets; keep tests deterministic and assertions preserved.
- [x] 3.2 For each remaining line proven defensive/unreachable/platform-only,
  record `path:line` and reason in ADR 0063 residual section; do not add
  `cmake/coverage-exclusions.tsv` rows and do not change the `com` floor unless
  measured coverage rises (then raise floor to measured minimum, target=floor,
  date `-`, ADR 0063). Ensure `coverage.branch com` stays green.

## 4. Ratchet finalization, ADR and documentation

- [x] 4.1 Once measured met, update `quality/ratchet.tsv`:
  - `coverage.module.com app`: floor=target=measured ≥96.7, date `-`, adr
    `0063-coverage-debt-wave3.md`;
  - three `coverage.file` rows: floor=target=measured ≥99.0, date `-`, adr
    `0063-coverage-debt-wave3.md`;
  - optionally raise `coverage.module canview/logview/videoview`,
    `coverage.module tools` and `coverage.module.com tools` to measured
    product-only minima from both enforcing trees (floor=target=measured, date
    `-`, adr 0063); leave all other rows untouched. Verify
    `python3 cmake/check_ratchet.py --root .` accepts every row and no row was
    lowered.
- [x] 4.2 Finalize `docs/adr/0063-coverage-debt-wave3.md` (Accepted,
  2026-12-20): baseline, fresh gcov inventory, tests/file map, exact before/
  after covered/total/branch for app/files/com/viewers/tools, residual `com`
  line classification, final ratchet table, rejected alternatives
  (exclusions/floor lowering/denominator tricks), evidence commands/times and
  test verdicts. Keep `.openspec.yaml` `skip_specs: true`.
- [x] 4.3 Update `docs/agents/quality-gates.md` coverage section (dated
  targets closed, new floors, com residual classification, viewer/tools
  ratchets), `docs/architecture.md`, `docs/project-brief.md`, both project
  overviews current quality stats/residual, `quality/traceability.tsv`
  `quality/coverage` note/tests, and `CHANGELOG.md`. If Russian overview
  changed, run `python3 scripts/regenerate-rus-docs.py` for paired `.doc`.
  Run `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_traceability.py`, `check_vocabulary.py`.

## 5. Verification and archive

- [x] 5.1 Run targeted test suites (`nexigen_app_*`, COM app/policies,
  `nexigen_phm_tests`, `nexigen_chrono_tests`, `nexigen_com_*`,
  `nexigen_validate_script_test`), all new tests with CCN ≤15, and
  `scripts/run-quality-gates.sh`; confirm no production/header/source/test
  exclusion changes.
- [x] 5.2 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage` and `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` for COM), verify every old/new floor and exact
  file targets; record numbers/wall times in ADR 0063 and CHANGELOG. Then run
  full sequential `scripts/run-test-matrix.sh -j 64`: all 8 cells PASS, zero
  failures, only existing named skips; record per-cell results. Do not commit
  generated logs.
- [x] 5.3 Inspect `git diff --name-status` for planned files only; run
  `graphify update .`, `openspec validate coverage-debt-wave3 --strict`,
  archive the change, run
  `python3 cmake/check_architecture_docs.py --root . --write` and verify a
  clean second `--write`. Confirm facts after archive relative current baseline:
  requirements 1 524, scenarios 4 348, modules 19, headers 620 (567 + 53),
  `source_cpp` 249, CLI tools 20, capabilities 198 unchanged; ADRs 61 → 62,
  archived changes 341 → 342 (refresh baseline if another active change
  archives first). Run `--check-change-facts` on the archived change.

## Workflow follow-up

- Remaining quality debt after this change is owned by separate changes:
  scenario traceability wave 1, mutation/tidy baselines, compile-surface wave 4
  residual floors and product backlog. Do not mix them into coverage wave 3.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
