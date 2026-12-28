# Tasks

Retire three low-risk public-surface exceptions (`event_time_source`,
`event_sequence_tracker`, `sync_faults`), lower public ceilings from 500/553
to 497/551 and header_ratio to 497/522, update specs/docs/tests/facts and add
capability/ADR 0130. No production behavior/API/schema/contract change; no
work on remaining hard rows `com/error_mapping.hpp`, `core/int128.hpp`,
`core/json_field.hpp` or closure >50 headers. Heavy runs sequential `-j 64`;
full matrix only final wave.

## 0. Baseline and inventory

- [x] 0.1 Confirm clean baseline `HEAD a98c665d`: facts 19 modules, 553
  headers (500 public + 53 detail), 283 `source_cpp`, 23 CLI, 247
  capabilities, 1 927 requirements, 5 898 scenarios, 128 ADRs, 420 archived;
  build budget 500/0.9578544061302682 (500/522)/1.4 % (7/500)/6/2; public
  surface 6 rows; definitions-support 11 (4 both/7 com_only); com-groups 67;
  JSON-free 219; header closure 40; matrix 188/338 PASS, wall 1 190 s; verify
  `expected-facts.tsv` before matches via `check_architecture_docs.py
  --root . --check-change-facts openspec/changes/retire-low-risk-public-surface`.
- [x] 0.2 Record exact target include users/definitions: event_time_source
  declarations in `src/com/event_time_source.cpp`, users
  `event_consumer_set.hpp`/`event_producer.hpp`/tests; event_sequence_tracker
  definition in `src/com/event_sequence_tracker.cpp`, user `event_consumer.hpp`;
  sync_faults users `synchro/detail/sync_{consumer,generator}_impl.hpp` and 3
  tests; save baseline gate outputs and hardcoded 500/553/53/6/0.958/219/67/11
  references in active tests/docs.

## 1. Merge com event helpers and sequence tracker

- [x] 1.1 Delete `include/nexigen/com/event_time_source.hpp`: move its three
  `com::detail` declarations (`event_now_ns`, `make_event_epoch`,
  `next_event_set_id`) into `include/nexigen/com/event/event_header.hpp`
  (add `<nexigen/com/pubsub/error.hpp>` for `Result`), keep definitions in
  `src/com/event_time_source.cpp`, update its include and
  `event_consumer_set.hpp`/`event_producer.hpp` to remove old include; update
  com failure/test support includes; remove old header from
  `src/com/CMakeLists.txt`, `cmake/com-groups.tsv`, `cmake/public-surface.tsv`.
- [x] 1.2 Delete `include/nexigen/com/event_sequence_tracker.hpp`: move
  `SequenceObservation`/`EventSequenceTracker` and needed includes
  (`array`, `cstddef`, `event_consumer_stats.hpp`, `event_header.hpp`,
  `pubsub/loss_reason.hpp`) into `include/nexigen/com/event/event_consumer.hpp`;
  update `src/com/event_sequence_tracker.cpp` and test supports
  (`com_test_support.hpp`, `event_system_test_support.hpp`) to include
  `event_consumer.hpp`; remove old header from `src/com/CMakeLists.txt`,
  `cmake/com-groups.tsv`, `cmake/public-surface.tsv`.
- [x] 1.3 Verify `check_com_dependencies`, `check_json_free`,
  `check_header_closure`, `check_header_size`, `check_layering`,
  `check_detail_privacy`; run targeted com tests (`nexigen_com_tests`,
  `nexigen_com_*` event suites); ensure no closure budget increase and no new
  public header.

## 2. Demote synchro fault helpers to definitions support

- [x] 2.1 Move `include/nexigen/synchro/sync_faults.hpp` to
  `include/nexigen/synchro/detail/sync_faults.hpp` unchanged; update includes
  in `synchro/detail/sync_consumer_impl.hpp`,
  `sync_generator_impl.hpp`, and `tests/synchro/{consumer,generator,runner}_test.cpp`.
- [x] 2.2 Update `src/synchro/CMakeLists.txt`: remove old path from public
  `FILE_SET HEADERS`, add new detail path to PRIVATE detail sources; add row
  `nexigen/synchro/detail/sync_faults.hpp\tcom_only\tsynchro\t0130\thybrid sync test fault helpers required by installed synchro impl support headers`
  to `cmake/definitions-support.tsv`; remove old row from
  `cmake/public-surface.tsv`; update packaging test comment/count to 12 rows
  (4 both, 8 com_only) and verify `check_definitions_support`,
  `install_surface_test`, packaging smoke, COM-free/COM builds.
- [x] 2.3 Run targeted synchro suites (`nexigen_synchro_tests`,
  generator/consumer/runner/COM support tests) and header gates; verify
  fault-test behavior and no production behavior change.

## 3. Lower ceilings, update specs and active docs/tests

- [x] 3.1 Update `quality/build-budget.tsv`: `public_headers 497 497 ... 0130-retire-low-risk-public-surface.md`;
  `header_ratio 0.9521072796934866` value/target; keep JSON rows
  (1.4/6) and closure >50=2; verify `check_build_budget` reports 497 public
  headers, ratio 0.952 (497/522), json reach 1.4 % (7/497), direct 6, closure
  2; `public-surface.tsv` 3 rows; `com-groups.tsv` 65 rows; definitions-support
  12 rows; JSON-free 219; closure budget 40; header-size 0.
- [x] 3.2 Modify specs: `quality/public-surface` scenario at most 497 (at least
  80 removals/consolidations); `app/compile-surface` scenario ceiling 497;
  `packaging` 12 rows/4 both/8 com_only/4 synchro detail; update active docs
  `docs/agents/quality-gates.md`, `architecture-rules.md`, `AGENTS.md`,
  `README.md`, `docs/architecture.md`, project brief/overview/Russian `.doc`,
  config-api/JSON-schema docs, glossaries and CHANGELOG; sweep all active
  tests/docs for stale current 500/553/53/6 rows/0.958/67/11 values (exclude
  historical ADRs/archives). Update hardcoded tests:
  `public_surface_compression_test.py` (497/551/54/0.952/7 of 497/3 rows/65
  com-groups), `config_api_gate_test.py` (497), `json_contract_generated_gate_test.py`
  (facts 551/497/54), `json_schema_runtime_test.py`,
  `json_schema_compiled_data_*`, `quick_architecture_hygiene_test.py`,
  `test_suite_retirement_test.py`, `archive_fact_corrections_test.py`,
  `critical_scenario_traceability_test.py`, `definitions_support_test.py`
  (12 rows/4/8), `quality_gates_docs_gate_test.py`.
- [x] 3.3 Add ADR 0130 `docs/adr/0130-retire-low-risk-public-surface.md`
  (Accepted, 2026-12-28) recording three retired rows, declaration moves,
  support demotion, exact ceilings 497/497 and 0.9521072796934866, facts
  551/497/54, definitions-support 12 (4/8), com-groups 65, public-surface
  rows 3, unchanged closure/JSON/header-size budgets, rejected alternatives
  and verification; add `docs/adr/README.md` row and CHANGELOG entry.

## 4. Capability, test, traceability and records

- [x] 4.1 Add capability `quality/public-surface-retirement` (5 req/20
  scenarios, standard/100.0) and
  `tests/quality/public_surface_retirement_test.py` (<=500 lines, exactly 20
  `@scenario quality/public-surface-retirement#...` annotations) covering
  merged event helpers/tracker, sync_faults detail/registry/install, lowered
  ceilings/counts, specs/docs/ADR/tests, traceability and final verification;
  register `nexigen_public_surface_retirement_test` in both Python branches of
  `tests/CMakeLists.txt` (`quality`, timeout 120, skip-77).
- [x] 4.2 Update `quality/traceability.tsv` and
  `quality/traceability-risk.tsv` (`quality/public-surface-retirement`,
  standard 100.0, measured 20/20); refresh stale risk reasons mentioning 500
  public headers/six rows/public-surface counts; update
  `quality/ratchet.tsv`/`quality/scenario-map.tsv` via
  `gen_scenario_map.py --update-floors` after archive (never lower); update
  generated quality summary via `check_quality_gates_docs.py --write`.
- [x] 4.3 Run `check_architecture_docs.py --root . --write` facts update:
  headers_total 551, headers_public 497, headers_detail 54, capabilities 248,
  requirements 1 932, scenarios 5 918, ADRs 129, archived 421; modules 19,
  `source_cpp` 283, CLI 23 unchanged. Verify `check_traceability`,
  `check_ratchet`, `gen_scenario_map --check`, `check_quality_gates_docs`,
  `check_docs_links`, `spec_consistency_test`.

## 5. Verification and closeout

- [x] 5.1 Fast loop: targeted com/synchro tests; public/surface/definitions/
  packaging/install/com-dependencies/header/closure/json-free/build-budget/
  layering/detail-privacy gates; new capability test; architecture docs/gate
  self-tests; CMake COM and COM-free configure/build smoke including
  `nexigen_public_headers` packaging; confirm no production behavior/API/schema/
  contract change and no closure/JSON/header-size budget raised.
- [x] 5.2 Validate active change: `openspec validate
  retire-low-risk-public-surface --strict`, `openspec validate --specs
  --strict`, `openspec status --change retire-low-risk-public-surface --json`,
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/retire-low-risk-public-surface`; confirm new capability 5
  req/20 scenarios and modified spec requirement/scenario counts preserved.
- [x] 5.3 Sequential heavy verification: `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier ci --j 64`, both coverage tiers with unchanged
  floors, final-wave canonical eight-cell `scripts/run-test-matrix.sh -j 64`;
  all PASS zero failures only existing named skips; test count +1 CTest per
  config from new test.
- [x] 5.4 Archive closeout: archive change, run once after final facts
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor retire-low-risk-public-surface --date 2026-12-28`; verify ledger
  gains one snapshot per unresolved archive and no new duplicate
  `(archive,successor,date)` rows, predecessor archive files byte-identical;
  run `gen_scenario_map.py --update-floors --root .`,
  `check_architecture_docs.py --root . --write`,
  `check_quality_gates_docs.py --root . --write`; verify facts and strict
  active/specs/archived validations; run `graphify update .` after code changes
  and confirm clean final tree/commit.

## Workflow follow-up

- Keep remaining hard rows `com/error_mapping.hpp`, `core/int128.hpp`,
  `core/json_field.hpp` and closure >50 headers out of this low-risk change;
  optional later follow-ups: medium-hard error_mapping/int128 retirement,
  closure reduction for application_events/iceoryx2_logger, closeout helper
  duplicate guard.
