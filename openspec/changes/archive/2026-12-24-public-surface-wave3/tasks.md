# Tasks

Public-surface consolidation, build-budget gate tightening, rules/docs and
generated artifacts only: no production behavior change, no new compiled
target, no test removal, no floor/scenario-count change. Heavy builds/tests/
coverage/matrix must run sequentially with `-j 64`; never run heavy jobs
concurrently (AGENTS.md). Do not touch in-flight `nexigen-observe` /
`nexigen-probe` / `platform-daemon-observability` artifacts or their working
tree edits.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline at `HEAD c4ac024d` (after
  `platform-status-snapshots`): 19 modules, 637 headers (581 public + 56
  detail), 272 `src/` `.cpp`, 20 CLI tools, 206 capabilities, 1 634
  requirements, 4 769 scenarios, 96 ADRs, 384 archived changes;
  `quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 % (70 gates, 206 risk
  floors); `quality/build-budget.tsv` public_headers 581 / header_ratio 1.377
  (ADR 0092). Record all include sites of the six target headers and app/detail
  closure budgets for ADR 0098; report unrelated dirty files and do not stage
  them.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/public-surface-wave3` passes.

## 1. Remove contract alias headers and demote internal exec headers

- [x] 1.1 Delete `include/nexigen/app/application_phase.hpp`,
  `include/nexigen/app/application_lifecycle_event.hpp`,
  `include/nexigen/sm/sm_group_status.hpp`,
  `include/nexigen/sm/sm_status_snapshot.hpp`; replace every include with the
  canonical `nexigen/contracts/...` header (`contracts/application_phase.hpp`,
  `contracts/application_lifecycle_event.hpp`, `contracts/sm_group_status.hpp`,
  `contracts/sm_status_snapshot.hpp`) across headers, `src/`, `tools/` and
  `tests/`; remove their entries from `src/app/CMakeLists.txt` and
  `src/sm/CMakeLists.txt` public header lists. No compatibility shim.
- [x] 1.2 Move `include/nexigen/exec/resource/cgroup_accounting.hpp` to
  `include/nexigen/exec/detail/cgroup_accounting.hpp`, move its types into
  `nexigen::exec::detail`, update `src/exec/resource/cgroup_accounting.cpp`,
  tests and `src/exec/CMakeLists.txt` (PRIVATE source, remove from public
  `FILE_SET HEADERS`). Update all includes and namespace qualifications.
- [x] 1.3 Move `include/nexigen/exec/suite/suite_telemetry_profile.hpp` to
  `include/nexigen/exec/detail/suite_telemetry_profile.hpp`, update
  `src/exec/suite/*.cpp`, `src/exec/CMakeLists.txt` (PRIVATE) and
  `tools/nexigen-exec/main.cpp`; update tests. Keep
  `exec/suite/recorder_config.hpp`, `SessionTail*` and
  `logging/concepts/suspendable_logger_concept.hpp` public.
- [x] 1.4 Verify headers counts: `headers_public` 581 -> **575**,
  `headers_detail` 56 -> **58**, `headers_total` 637 -> **633**; run
  `clang-format -i` on changed C++ files; run
  `check_layering.py`, `check_detail_privacy.py`, `check_link_graph.py`,
  `check_definitions_support.py`, `check_public_surface.py`.

## 2. Lower ceilings and tighten the build-budget gate

- [x] 2.1 Update `quality/build-budget.tsv`: `public_headers` 575,
  `header_ratio` 1.363 (575 / 422), ADR `0098-public-surface-wave3.md`;
  re-measure `json_reach_share` / `json_direct_carriers` /
  `header_closure_over_50` and app/detail closure budgets; lower any decreased
  closure entries in `cmake/header-closure-budget.tsv` and update the
  corresponding `app/compile-surface` scenario/body values (keep
  `tests/quality/spec_consistency_test.py` green).
- [x] 2.2 Modify `cmake/check_build_budget.py` per design D3: a value increase
  for an enforced metric requires the row ADR to exist, mention the metric,
  and contain the new value as a number-bounded token; fail naming metric,
  old/new value and ADR. Extend `--self-test` (metric-only ADR rejected for a
  raise; metric+value ADR accepted; update existing fixture ADR to include its
  new value) and keep all existing budget tests passing.
- [x] 2.3 Update `openspec/specs/quality/public-surface/spec.md` scenario
  `The reviewed ratio target is met` to `at most 575` and
  `openspec/specs/app/compile-surface/spec.md` scenario wording to
  `ceiling (575)` (delta files already in the change); adjust app/detail
  closure numbers in the `app/compile-surface` delta/budget if re-measurement
  lowers them.

## 3. Rule, tests, docs and archive closeout

- [x] 3.1 Add rule **7.8** to `docs/agents/architecture-rules.md` (section 7,
  status `[now]` `check_build_budget.py`, `check_public_surface.py`,
  `check_layering.py`) and the Architecture pointer in `AGENTS.md`; add the
  dated refinement-log entry for `public-surface-wave3` / ADR 0098.
- [x] 3.2 Add `docs/adr/0098-public-surface-wave3.md` (Accepted, 2026-12-24)
  recording surface history 549 -> 553 -> 563 -> 581 -> 575, alias removals,
  detail demotions, gate tightening, rule 7.8, rejected alternatives (keep
  aliases, move all snapshot types to detail, allow ceiling raise with
  metric-only ADR, delete tests) and verification; add its row to
  `docs/adr/README.md`. If added before archive, rebase `expected-facts.tsv`
  `before` `adrs` 96 -> 97 (after stays 97).
- [x] 3.3 Update `docs/agents/quality-gates.md` public-surface/build-budget
  current state (it still states 549), `docs/architecture.md` current counts,
  `CHANGELOG.md` Unreleased entry, `docs/project-brief.md`/overview docs and
  regenerate `docs/project-overview-rus.doc`; refresh generated facts with
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean). Regenerate `quality/scenario-map.tsv` for shifted source lines only;
  verify 1 897 / 4 769 = 39.78 %, 70 gates, 206 risk floors unchanged.
- [x] 3.4 Verify spec deltas `openspec validate public-surface-wave3 --strict`
  and `openspec validate --specs --strict` (206/0), then archive the change.
  Verify facts after archive: 19 modules, 633 headers (575 public + 58
  detail), 272 `source_cpp`, 20 CLI tools, 206 capabilities, 1 634
  requirements, 4 769 scenarios, ADRs 96 -> 97, archived changes 384 -> 385;
  run `--check-change-facts` on the new archive and every predecessor archive
  carrying `expected-facts.tsv`; append same-commit `amendment.md` entries for
  `adrs: 97`, `archived_changes: 385` (plus earlier corrections if required);
  verify `docs/adr/README.md` lists all 97 ADRs and `openspec list` has no new
  active change from this work.

## 4. Verification

- [x] 4.1 Run pre-archive static checks sequentially:
  `openspec validate public-surface-wave3 --strict`;
  `openspec validate --specs --strict` (206/0);
  `openspec validate --archived --strict`;
  `python3 cmake/check_build_budget.py --root .` and `--self-test`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_layering.py`;
  `python3 cmake/check_detail_privacy.py`;
  `python3 cmake/check_link_graph.py`;
  `python3 cmake/check_definitions_support.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`;
  `python3 cmake/check_test_size.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 tests/quality/spec_consistency_test.py`;
  `scripts/run-quality-gates.sh`.
- [x] 4.2 Because headers/sources/tests change, run
  `scripts/validate.sh --tier ci --j 64`, targeted app/sm/exec suites
  (`nexigen_app_tests`, `nexigen_app_runtime_com_tests`, `nexigen_sm_tests`,
  `nexigen_exec_tests`, `nexigen_app_suite_tests`), `nexigen_install_surface_test`,
  packaging smoke, both coverage tiers with `-j 64`, and canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; all cells PASS with zero
  failures and only existing named skips; do not commit generated logs.
  Closed at the `retire-prometheus-exposition` closeout: targeted suites,
  static gates, and the canonical eight-cell matrix pass (coverage tiers carry
  the separately documented pre-existing module-floor debt outside the
  public-surface change).
- [x] 4.3 After archive re-run `python3 cmake/check_build_budget.py --root .`
  (public_headers 575, header_ratio 1.363), `python3 cmake/check_public_surface.py
  --root .`, `python3 cmake/check_ratchet.py --root .` (70 gates + 206 risk
  floors), `python3 cmake/gen_scenario_map.py --root . --check` (39.78 %),
  `scripts/run-quality-gates.sh`, final `openspec validate --specs --strict`
  (206/0) and `openspec validate --archived --strict`; confirm clean
  `git status` for this change's files (unrelated active-change edits remain
  untouched). Closed at the `retire-prometheus-exposition` closeout:
  public-surface, build-budget, ratchet, scenario-map and quality gates pass;
  `header_ratio` later moved to 1.366 with `public_headers` 575 unchanged by
  ADR 0100.
