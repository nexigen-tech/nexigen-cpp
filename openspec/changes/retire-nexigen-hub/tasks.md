# Tasks

## 0. Baseline and preflight

- [ ] 0.1 Confirm baseline facts and budgets before editing:
  `python3 cmake/check_architecture_docs.py --root . --show-facts` reports 19
  modules, 548 headers (494 public + 54 detail), 283 `source_cpp`, 23 CLI, 250
  capabilities, 1 942 requirements, 5 956 scenarios, 131 ADRs, 423 archived
  changes; `check_build_budget.py` reports 494 public headers, ratio 0.946
  (494/522), JSON 1.4 % (7/494), direct 6, closure 0; verify expected-facts
  before matches and note existing uncommitted `TODO.md`/`CHANGELOG.md` roadmap
  refresh from the previous task (commit it separately or keep it clearly
  separated) and that historical ADRs/archives/dated snapshots are frozen.
  Verify with `check_architecture_docs.py --root .
  --check-change-facts openspec/changes/retire-nexigen-hub` once artifacts are
  complete.
- [ ] 0.2 Inventory every hub/http_parse reference in production, build,
  specs, active docs and tests (`grep -RInE 'nexigen-hub|nexigen_hub|
  nexigen::hub|include/nexigen/hub|src/hub|http_parse|hub/'` excluding
  historical `docs/adr`, `openspec/changes/archive`, `docs/platform-ideas`,
  dated analysis and build/graph dirs) and record which active files are
  updated; verify no production file outside the declared deletion list needs
  a code edit.

## 1. Production, build and packaging removal

- [ ] 1.1 Delete `include/nexigen/hub/**`, `src/hub/**`, `tools/nexigen-hub/**`
  and `tests/hub/**`; remove `add_subdirectory(src/hub)` from root
  `CMakeLists.txt`, `nexigen_hub` from `NEXIGEN_EXPORT_TARGETS`/export
  properties, `nexigen-hub` target/help-test/install from
  `tools/CMakeLists.txt`, and hub test/PCH/scheduling entries from
  `tests/CMakeLists.txt`. Verify: CMake configures COM and COM-free with tools
  on/off; `cmake --build <dir> --target help` has no `nexigen_hub`/`nexigen-hub`;
  `check_link_graph.py` reports 18 modules with no hub target/edge.
- [ ] 1.2 Delete `include/nexigen/core/http_parse.hpp`, its
  `src/core/CMakeLists.txt` FILE_SET row, `tests/fuzz/http_parse_fuzz.cpp`,
  `tests/fuzz/corpus/http_parse/`; remove `nexigen_http_parse_fuzz` from
  `cmake/Fuzzers.cmake`, `http_parse` from `scripts/run-fuzz-matrix.sh`,
  `.github/workflows/ci.yml`, `cmake/check_fuzz_status.py` (`TARGETS` and
  docstring example) and `tests/fuzz/README.md`; retain the five remaining
  targets and corpora. Verify: `check_fuzz_status.py --self-test` passes with
  five targets, `grep -RIn 'http_parse' include src tools tests cmake scripts
  .github` shows only historical/allowlisted records, and no
  `nexigen_http_parse_fuzz` target remains in a fuzz configure/help check.
- [ ] 1.3 Remove hub from build/quality metadata: delete the `hub` row from
  `cmake/layering.tsv` and `nexigen_hub` row from `cmake/link-targets.tsv`;
  update `cmake/check_layering.py` `TOOL_MODULES` (remove `nexigen-hub`);
  update `cmake/check_layering_review_rules.py` `DAEMON_MODULES` (remove
  `nexigen-hub`, map `nexigen-observe` to a non-module owner such as
  `"observe"`, refresh count comments) and its self-test; remove hub entries
  from `cmake/Coverage.cmake` scopes/regex/dependency, `cmake/coverage_report.py`
  preferred list, `cmake/tidy-baseline.tsv` (two `tests/hub` rows → 78/242),
  `quality/shim-budget.tsv` hub row, `cmake/json-free-headers.txt` (10 hub
  rows → 209), `cmake/header-cost-sample.txt` and `quality/header-cost.tsv`
  (`hub/hub_tree.hpp` row → 48 rows), and replace
  `src/hub/discovery.cpp` in `cmake/measure_build_budget.py` `SAMPLE` with
  `src/exec/instance/instance_lifecycle.cpp` (keep exactly five paths).
  Verify: `check_layering.py`, `check_layering_review_rules.py`,
  `check_tidy.py`/baseline tests, `check_json_free.py` (209),
  `check_header_cost`/measurement-calibration, and `measure_build_budget.py
  --self-test` pass; link graph has 31 targets in 18 modules.
- [ ] 1.4 Update packaging and consumer probes: delete
  `tests/packaging/consumer/hub_json.cpp`; remove `nexigen_hub_json_consumer`
  from `tests/packaging/consumer/CMakeLists.txt` and the hub target/build/run
  lines from `tests/packaging/smoke_test.sh`; switch smoke checks to require
  `nexigen-export` under tools ON, `nexigen-exec` only with COM, require no
  `hub` headers/archive/binary and required modules without `hub`;
  update `tests/packaging/packaging_contract_test.py` `TOOL_TARGETS` to
  `("nexigen-export",)` and its docstring/output while keeping COM-free
  infrastructure checks. Update the main `openspec/specs/packaging/spec.md`
  from the delta. Verify `nexigen_packaging_tests` and packaging
  configure/contract checks pass; no `nexigen::hub` consumer remains.
- [ ] 1.5 Refresh configure-equivalence fixtures
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` for the removed
  `src/hub` target/sources/headers (regenerate with the repository fixture
  workflow or remove the hub rows deterministically) and remove hub sample
  references in active docs/tests. Verify `check_configure_equivalence` /
  `tests/quality/configure` gate and `tests/quality/measurement_calibration_test.py`
  pass; both fixtures contain no `nexigen_hub`/`src/hub` entries.

## 2. Specs, ADR, budgets and ratchet retirement

- [ ] 2.1 Apply all spec changes in the main spec tree: delete
  `openspec/specs/hub/{discovery,http-api,streaming,web-ui}`; create
  `openspec/specs/quality/retire-nexigen-hub/spec.md` from the new-capability
  delta; apply the MODIFIED/REMOVED/ADDED blocks from
  `specs/{packaging,contracts/shared-contracts,app/compile-surface,quality/coverage,quality/definition-of-done,quality/module-layering,quality/public-surface,quality/quick-architecture-hygiene,quality/quality-gates-doc-parity,quality/target-ownership,tools/nexigen-observe}/spec.md`
  (coverage replaces the old requirement with "ExecutionManager coverage gate";
  `docs/specs` is a symlink and needs no separate edit). Verify:
  `openspec validate retire-nexigen-hub --strict`, `openspec validate --specs
  --strict`, and capability/requirement/scenario totals match 247/1 903/5 840
  after the new capability (before archive, hub dirs already delete 4/44/135
  and coverage removes 1 scenario).
- [ ] 2.2 Update `quality/build-budget.tsv`: `public_headers 480 480 - -
  0133-retire-nexigen-hub.md`, `header_ratio 0.9375 0.9375 ... 0133`, and
  `json_reach_share 1.5 1.5 ... 0133`; keep `json_direct_carriers 6`,
  `header_closure_over_50 0`, `incremental_p95_ms` report-only. Add
  `docs/adr/0133-retire-nexigen-hub.md` (Accepted, 2026-12-29) recording the
  complete removal, accepted lost hub behavior, 480/0.9375/1.5 calculations,
  ADR-backed ratchet-row retirement, five-target fuzz contract, rejected
  alternatives and verification; add its row to `docs/adr/README.md` and the
  refinement log in `docs/agents/architecture-rules.md`, update
  `openspec/config.yaml`/`AGENTS.md` current ceilings 494→480 and the
  `CHANGELOG.md` entry. Verify `check_build_budget.py --root .` reports
  `public_headers` 480, ratio 0.9375 (480/512), JSON 1.5 % (7/480), direct 6,
  closure 0, `check_build_budget.py --self-test`, and `check_adr_index`/docs
  gates pass; ADR 0133 names ADR-mentioned `json_reach_share` and `1.5`.
- [ ] 2.3 Extend `cmake/check_ratchet.py` with fail-closed ADR-backed removed
  row handling: a missing `gate/scope` row is accepted only if an Accepted
  `docs/adr/*.md` record contains the exact literal pair `<gate> <scope>`;
  otherwise keep the existing removal failure. Add self-test fixtures for
  accepted-with-exact-ADR, missing-ADR and non-accepted/partial-ADR cases and
  document the rule in `docs/agents/quality-gates.md`. Remove
  `coverage.module hub` and `traceability.scenario hub` from
  `quality/ratchet.tsv` (70 → 68 rows, citing ADR 0133 where needed); remove
  the four `hub/*` rows from `quality/traceability-risk.tsv` and
  `quality/traceability.tsv`, add `quality/retire-nexigen-hub` (standard
  100.0, 20/20) to both; regenerate `quality/scenario-map.tsv` and run
  `gen_scenario_map.py --update-floors --root .` to raise stale global/tier
  floors without lowering any floor. Verify `check_ratchet.py --root .`,
  `check_ratchet.py --self-test`, `check_traceability.py`,
  `gen_scenario_map.py --check`, and expected counts: risk 247
  (critical=103;standard=94;low=50), ratchet 68, map 4 045 rows, global share
  recomputed with no below-floor capability.

## 3. Capability test, active tests and documentation

- [ ] 3.1 Add `tests/quality/retire_nexigen_hub_test.py` (≤500 lines, standard
  library only, exactly 20 `@scenario quality/retire-nexigen-hub#...`
  annotations covering all five delta requirements, temp fixtures for
  packaging/ratchet negatives, absence assertions for deleted paths/targets/
  specs/docs, budget/facts/traceability/scenario checks) and register
  `nexigen_retire_nexigen_hub_test` in both Python branches of
  `tests/CMakeLists.txt` with `quality` label, timeout 120 and
  `SKIP_RETURN_CODE 77`. Verify the test passes and CTest enumerates exactly
  one new test per configuration branch; keep the file ≤500 lines and check
  the 20 annotations.
- [ ] 3.2 Mechanically refresh active tests/fixtures that hardcode current
  facts or hub sample paths without weakening assertions:
  `tests/quality/{public_surface_compression,public_surface_retirement,
  public_surface_exception_closure,wide_header_closure,quick_architecture_hygiene,
  test_suite_retirement,quality_gates_docs_gate,spec_consistency,
  measurement_calibration,archive_fact_corrections,
  critical_scenario_traceability,config_api_gate,json_contract_generated_gate,
  json_schema_compiled_data,json_schema_compiled_data_ownership,
  json_schema_runtime}_test.py`, `tests/contracts/payload_golden_test.cpp`
  (remove hub header/consumer checks), and any other active test found by the
  inventory. Special cases: `quick_architecture_hygiene_test.py` accepts the
  removed hub TODO item under its updated scenario; `test_suite_retirement_test.py`
  removes `("coverage.module", "hub")` from its floor map and updates facts to
  18/534/480/54/274/22/247/1903/5840/132/424; `wide_header_closure_test.py`
  updates 49→48 header-cost rows and current facts; `payload_golden_test.cpp`
  keeps `hub` out of forbidden consumers and `contracts` consumer ranks.
  Verify targeted Python/CTest quality tests and payload compile/pass.
- [ ] 3.3 Update active documentation and generated records: delete
  `docs/nexigen-hub.md` and `docs/articles/hub.md`; remove hub from
  `mkdocs.yml`, `README.md` (core components/API/install/tool sections),
  `docs/architecture.md` (module rank table, Mermaid component/telemetry/
  input/observation diagrams, process tables, observe section wording),
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (and regenerate the tracked
  `docs/project-overview-rus.doc` if that workflow requires it), `GLOSSARY.md`
  / `GLOSSARY_RUS.md` (remove hub/module-specific terms, keep time-base hub
  scale entries), `docs/observe.md`, `docs/agents/{quality-gates,architecture-rules}.md`,
  `docs/articles/{platform,logging}.md`, `TODO.md` (remove the hub dashboard
  item, keep historical notes and residual section), and `openspec/config.yaml`.
  Run `check_architecture_docs.py --root . --write` and
  `check_quality_gates_docs.py --root . --write` for generated facts/summary;
  confirm no remaining include/ header needs Doxygen edits (deleted headers only;
  if any remaining header comment is touched update `/// @brief/@param/@return/@tparam`).
  Verify `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_quality_gates_docs.py`, `spec_consistency_test.py`, and a grep audit
  showing hub/http_parse mentions only in historical allowlisted records,
  CHANGELOG/ADR 0133, or explicit negative regression assertions.

## 4. Verification and closeout preparation

- [ ] 4.1 Run all fast static/quality gates sequentially:
  `scripts/run-quality-gates.sh` (including `check_layering`,
  `check_layering_review_rules`, `check_link_graph`, `check_public_surface`,
  `check_build_budget`, `check_json_free`, `check_header_closure`,
  `check_config_api`, `check_contract_compatibility`, schema/host-fact gates,
  docs/quality-summary gates and scenario map), `openspec validate
  retire-nexigen-hub --strict`, `openspec validate --specs --strict`,
  `tests/quality/spec_consistency_test.py`, fuzz self-test and packaging
  contract test. Verify all exit zero and facts are 18/534/480/54/274/22/247/1903/5840/132/423
  before archive.
- [ ] 4.2 Compile and pass 100 % of tests sequentially with `-j 64` in Debug,
  Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and
  COM-free configurations via `scripts/validate.sh --tier ci` and the canonical
  eight-cell `scripts/run-test-matrix.sh -j 64` (never parallel heavy builds):
  all cells pass with zero failures and only pre-existing named skips; no new
  hub/http parser, fuzz, packaging or target is built; verify the test-count
  delta reflects removal of hub CTests and addition of the new quality test.
- [ ] 4.3 Run both coverage tiers sequentially (`scripts/validate.sh --tier
  coverage` and `--tier coverage-com`) and targeted quality/packaging tests;
  verify all remaining coverage module/branch/total floors pass (no floor
  lowered), `quality.module`/`coverage.total` verdicts remain green, and no
  stale `hub` coverage scope/file remains. Run `cmake --build ... --target
  measure_header_cost` or compile/calibration checks as applicable; verify
  `quality/header-cost.tsv`/sample alignment, hard-bound/spread policy
  unchanged and measurement sample calibration passes.
- [ ] 4.4 Run `graphify update .`, verify the final tracked change set contains
  only intended active files/ADR 0133/new capability/test and no generated
  build artifacts; inspect `git diff --stat`/historical-file diff to confirm
  historical ADRs/archives/dated analysis/platform-ideas are byte-identical
  (except ledger closeout done in the workflow follow-up).

## Workflow follow-up

- After review and implementation verification pass, archive the change with
  `openspec archive retire-nexigen-hub` (or project archive workflow) and
  confirm the archived delta leaves specs at 247 capabilities / 1 903
  requirements / 5 840 scenarios.
- Run the single-pass archive-fact closeout:
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor retire-nexigen-hub --date 2026-12-29`; verify one snapshot per
  unresolved archive, no duplicate `(archive, successor, date)` keys, and
  predecessor archives byte-identical.
- Run post-archive strict validations and gates:
  `openspec validate --specs --strict`, `openspec validate --archived
  --strict`, `check_architecture_docs.py --root .
  --check-change-facts openspec/changes/archive/2026-12-29-retire-nexigen-hub`,
  `check_ratchet.py`, `gen_scenario_map.py --check`,
  `check_quality_gates_docs.py --root .`, `check_docs_links.py`, and confirm
  final facts 18/534/480/54/274/22/247/1903/5840/132/424; run
  `graphify update .` again if archive/docs changed the graph and commit the
  clean final worktree.
