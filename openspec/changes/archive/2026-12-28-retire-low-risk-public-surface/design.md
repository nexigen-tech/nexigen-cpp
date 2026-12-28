# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD a98c665d`:

- facts: 19 modules, 553 headers (500 public + 53 detail), 283 `source_cpp`,
  23 CLI, 247 capabilities, 1 927 requirements, 5 898 scenarios, 128 ADRs,
  420 archived changes; 70 ratchet rows / 247 risk rows (critical 103,
  standard 93, low 51); scenario map 4 019 / 5 898 = 68.14 %, critical 100 %,
  standard 53.57 %, low 18.58 %; 14 contracts; 28 schemas; generated outputs
  390/5426/5816; build budget `public_headers 500`, `header_ratio 0.9578544061302682`
  (500/522), `json_reach_share 1.4`, `json_direct_carriers 6`,
  `header_closure_over_50 2`; `public-surface.tsv` 6 rows; `definitions-support.tsv`
  11 rows (4 both, 7 com_only); `com-groups.tsv` 67 rows; matrix 188/338 PASS,
  wall sum 1 190 s;
- `com/event_time_source.hpp` is 25 lines declaring `event_now_ns`,
  `make_event_epoch`, `next_event_set_id` in `nexigen::com::detail`, defined in
  `src/com/event_time_source.cpp`; included by `event_consumer_set.hpp` and
  `event_producer.hpp` (both already include `event_header.hpp` directly or via
  `event.hpp`; both include `pubsub/error.hpp` for `Result`);
- `com/event_sequence_tracker.hpp` is 86 lines declaring
  `SequenceObservation`/`EventSequenceTracker`, defined in
  `src/com/event_sequence_tracker.cpp`; included only by `event_consumer.hpp`;
- `synchro/sync_faults.hpp` is 287 lines of `nexigen::synchro::detail` test
  fault helpers/no-ops; included only by `synchro/detail/sync_consumer_impl.hpp`,
  `sync_generator_impl.hpp` and tests `consumer_test.cpp`, `generator_test.cpp`,
  `runner_test.cpp`; the three `sync_*_impl.hpp` headers are COM-only installed
  definitions support;
- remaining public-surface rows `com/error_mapping.hpp`, `core/int128.hpp`,
  `core/json_field.hpp` and both closure >50 headers (`app/application_events.hpp`
  66, `logging/iceoryx2_logger.hpp` 62) are out of this low-risk scope.

## Goals / Non-Goals

**Goals:**

- Delete the two low-risk com public headers by folding declarations into
  existing public headers (`event_header.hpp`, `event_consumer.hpp`) with no
  new public header, signature or runtime behavior.
- Move `synchro/sync_faults.hpp` to `synchro/detail/sync_faults.hpp` and register
  it as a COM-only definitions-support row so installed synchro impl headers
  remain self-contained.
- Retire 3 of 6 public-surface rows (6 → 3), lower public_headers 500 → 497
  and header_ratio to 497/522 = 0.9521072796934866, update active specs/docs/
  tests/facts and keep JSON/closure/header-size budgets unchanged.
- Add `quality/public-surface-retirement` (5 req/20 scenarios), ADR 0130, test/
  CTest, traceability/risk/scenario-map/facts and final verification.

**Non-Goals:**

- No work on `com/error_mapping.hpp`, `core/int128.hpp`, `core/json_field.hpp`
  or closure >50 headers (`app/application_events.hpp`,
  `logging/iceoryx2_logger.hpp`); no attempt to raise or lower closure budgets.
- No production behavior/API signature/schema/example/platform-contract/config-
  API change; no new source `.cpp`; no change to `source_cpp`, modules, CLI,
  JSON reach/direct/closure metrics (1.4 %/6/2), JSON-free count 219 or header
  closure budget row count 40.
- No removal of the remaining three public-surface rows; no relaxation of
  shrink-only public_headers/header_ratio/closure/header-size gates.

## Decisions

### D1 — Fold event-time helpers into `com/event/event_header.hpp`

Delete `include/nexigen/com/event_time_source.hpp`. Append its three
`nexigen::com::detail` declarations (`event_now_ns`, `make_event_epoch`,
`next_event_set_id`) to `include/nexigen/com/event/event_header.hpp` and add
`#include <nexigen/com/pubsub/error.hpp>` there (only needed for `Result`;
error.hpp uses `nlohmann/json_fwd.hpp`, not the parser, so event_header stays
in the vocabulary group; check_com_dependencies must stay green). Keep
definitions in `src/com/event_time_source.cpp` and change its include to
`event_header.hpp` (source file name may remain to preserve `source_cpp`
283). Update `event_consumer_set.hpp`/`event_producer.hpp` to remove the old
include (event_header already included); update test support includes
(`tests/com/com_failures_test_support.hpp`, etc.) to `event_header.hpp`. Remove
the old header from `src/com/CMakeLists.txt`, `cmake/com-groups.tsv` and
`cmake/public-surface.tsv`. Expected affected closure changes: one fewer graph
node; no budget increase; header-size remains below 1 000 lines.

### D2 — Fold sequence tracker into `com/event/event_consumer.hpp`

Delete `include/nexigen/com/event_sequence_tracker.hpp`. Move
`SequenceObservation` and `EventSequenceTracker` (with their includes
`<array>`, `<cstddef>`, `<nexigen/com/event/event_consumer_stats.hpp>`,
`<nexigen/com/event/event_header.hpp>`, `<nexigen/com/pubsub/loss_reason.hpp>`)
into `include/nexigen/com/event/event_consumer.hpp` inside
`namespace nexigen::com::detail`; remove the old include from
`event_consumer.hpp`. Update `src/com/event_sequence_tracker.cpp` and test
supports (`com_test_support.hpp`, `event_system_test_support.hpp`) to include
`event_consumer.hpp` (or existing transitive include if explicit self-contained
test source); remove the old header from `src/com/CMakeLists.txt`,
`cmake/com-groups.tsv` and `cmake/public-surface.tsv`. Keep out-of-line
definitions and all class behavior identical; header-size remains <1000 lines.

### D3 — Move `sync_faults.hpp` into synchro detail definitions support

Move `include/nexigen/synchro/sync_faults.hpp` to
`include/nexigen/synchro/detail/sync_faults.hpp`; content/namespace unchanged.
Update includes in `synchro/detail/sync_consumer_impl.hpp`,
`sync_generator_impl.hpp` and `tests/synchro/{consumer,generator,runner}_test.cpp`
to `<nexigen/synchro/detail/sync_faults.hpp>`. In `src/synchro/CMakeLists.txt`
remove the old path from the public `FILE_SET HEADERS` and add the new detail
path to the PRIVATE detail source block. Add row to
`cmake/definitions-support.tsv`:
`nexigen/synchro/detail/sync_faults.hpp\tcom_only\tsynchro\t0130\thybrid sync test fault helpers required by installed synchro impl support headers`
(syntax fields exact; ADR 0130 exists). Registry becomes 12 rows (4 both,
8 com_only); update `tests/packaging/public_headers/CMakeLists.txt` comment and
all active docs/tests referencing 11/ten support rows. Remove old public row
from `cmake/public-surface.tsv`; `source_cpp` and module count unchanged.

### D4 — Lower public ceilings and update authoritative specs/docs

- `cmake/public-surface.tsv`: delete rows for `event_sequence_tracker.hpp`,
  `event_time_source.hpp` and `sync_faults.hpp`; retain exactly
  `com/error_mapping.hpp`, `core/int128.hpp`, `core/json_field.hpp` (3 rows).
- `quality/build-budget.tsv`: `public_headers` value/target `497`, ADR
  `0130-retire-low-risk-public-surface.md`; `header_ratio` value/target
  `0.9521072796934866` (497/522), ADR 0130; JSON rows unchanged; ADR 0130
  names both metrics and new values. `check_build_budget` reports 497 public
  headers, ratio 0.952 (497/522), JSON 1.4 % (7/497), direct 6, closure 2.
- `cmake/com-groups.tsv`: delete two rows (count 67 → 65); JSON-free list
  remains 219 (none of the retired headers were listed; verify);
  header-closure-budget remains 40 and closure >50 remains 2 (recheck affected
  closures still ≤50/2).
- Active specs: modify `quality/public-surface` scenario to at most 497 (at
  least 80 removals/consolidations); modify `app/compile-surface` scenario
  `Built-in policies and library units stay linked` ceiling 500 → 497; modify
  `packaging` requirement/scenario to twelve rows, four `both`, eight
  `com_only`, four synchro/detail headers; add new capability spec. Keep all
  existing requirement/scenario titles (modified deltas copy full blocks).
- Docs/facts: regenerate facts regions via `check_architecture_docs --write`;
  update active prose in `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md`, `AGENTS.md`, `README.md`,
  `docs/architecture.md`, `docs/project-brief.md`, project overview/Russian
  `.doc`, config-api/JSON-schema docs, glossaries and CHANGELOG; sweep active
  docs/tests for old current values 500/553/53/0.958/five hundred six rows;
  do not rewrite historical ADRs/archives except append-only ADR 0130 link.

### D5 — Capability, tests, records and verification

Add `quality/public-surface-retirement` (5 requirements / 20 scenarios,
standard/100.0) and `tests/quality/public_surface_retirement_test.py`
(<=500 lines, exactly 20 `@scenario` annotations, both Python CTest branches
`nexigen_public_surface_retirement_test`, labels quality, timeout 120,
skip-77). Test covers: old com headers absent and declarations/definitions
reachable via event_header/event_consumer; sources/tests include updates;
sync_faults moved and registry row/CMake install support; public-surface 3 rows,
com-groups 65, definitions-support 12 (4/8), build-budget 497/497 and
0.952107..., facts 19/551/497/54/283/23; negative fixtures for stale
public-surface/definitions/com-group entries; docs/ADR correction; traceability/
final verification. Update hardcoded active test expectations (especially
`public_surface_compression_test.py`, `config_api_gate_test.py`,
`json_contract_generated_gate_test.py`, `json_schema_runtime_test.py`,
`json_schema_compiled_data_*`, `quick_architecture_hygiene_test.py`,
`test_suite_retirement_test.py`, `archive_fact_corrections_test.py`,
`critical_scenario_traceability_test.py`, `definitions_support_test.py`,
`quality_gates_docs_gate_test.py`). Add ADR 0130 and README row; add
traceability/risk row (standard 100.0 20/20); run `gen_scenario_map.py
--update-floors` after archive. Expected facts after archive: headers_total
553 → 551, headers_public 500 → 497, headers_detail 53 → 54, capabilities
247 → 248, requirements 1927 → 1932, scenarios 5898 → 5918, ADRs 128 → 129,
archived_changes 420 → 421; modules 19, `source_cpp` 283, CLI 23 unchanged.

## Risks / Trade-offs

- **Include closure growth** — moving event-time declarations into
  `event_header.hpp` adds `pubsub/error.hpp` there; verify
  `check_com_dependencies`, `check_json_free`, `check_header_closure`,
  `check_header_size`, build budget; if closure increases near a budget, place
  declarations in an already-included existing header (`event_producer.hpp`/
  `event_consumer_set.hpp` already include error.hpp) or adjust placement
  without adding new files; never increase closure budget.
- **Definitions-support installation** — installed COM `sync_*_impl.hpp` must
  find `synchro/detail/sync_faults.hpp`; add registry row + CMake PRIVATE detail
  source; run `check_definitions_support`, `install_surface_test`, packaging
  smoke in COM and COM-free; keep row `com_only`.
- **Hardcoded current counts** — many active quality tests assert 500/553/53/
  0.958/6 rows; sweep all of them and regenerate facts/docs; verify no stale
  current claims remain while historical ADR/archive statements stay frozen.
- **Shrink-only gate** — if `public_headers`/`header_ratio` are lowered but not
  exactly matched, `check_build_budget` fails; verify exact 497/522 and update
  only lowering, never relax any ceiling/floor.
- **Closure >50 remains** — deleting three headers does not make
  `application_events.hpp`/`iceoryx2_logger.hpp` fall below 50; do not lower
  `header_closure_over_50` prematurely.

## Migration and verification

1. Apply D1–D3 moves/merges, update CMake/source/tests/registries; run targeted
   com/synchro tests and headers gates.
2. Apply D4 budget/spec/docs/facts/test updates; run `check_public_surface`,
   `check_definitions_support`, `check_com_dependencies`, `check_build_budget`,
   `check_header_closure`, `check_header_size`, `check_json_free`,
   `check_layering`, `check_detail_privacy`, packaging/install tests and
   `spec_consistency_test`.
3. Add capability test/CTest, ADR 0130, traceability/risk records; run strict
   OpenSpec validation and `check_architecture_docs --check-change-facts`; run
   `scripts/validate.sh --tier ci --j 64`, both coverage tiers, archive change,
   append one ledger snapshot via `record_archive_fact_corrections.py --write
   --successor retire-low-risk-public-surface --date 2026-12-28`, regenerate
   scenario-map/floors/facts/quality-summary and run final eight-cell matrix.
   No public API behavior, schema, contract or production hot path changes.
