# quality/public-surface-retirement Specification

## Purpose
Retire three low-risk public-surface exceptions without touching the hard
JSON/int128/error-mapping rows or closure >50 headers: merge com event helpers
and sequence tracker into existing public headers, demote synchro sync_faults
to definitions support, and lower public-surface ceilings and facts accordingly
(ADR 0130).

## Requirements

### Requirement: Event-time helpers are folded into the event header

`com/event_time_source.hpp` SHALL be retired by moving its `com::detail`
clock/epoch declarations into existing `com/event/event_header.hpp`; the source
definitions remain in `src/com/event_time_source.cpp`, existing users include
the event header, no new public header/API/source unit is added, and
`public-surface.tsv`/`com-groups.tsv` no longer list it.

#### Scenario: Old header is removed and declarations move into event header

- **WHEN** `include/nexigen/com/event_time_source.hpp` and references to it are inspected
- **THEN** the old header does not exist, `event_header.hpp` declares `event_now_ns`, `make_event_epoch` and `next_event_set_id` in `nexigen::com::detail`, `event_consumer_set.hpp`/`event_producer.hpp`/tests no longer include the old path, and no reference remains in active build/source files

#### Scenario: Definitions and event behavior stay identical

- **WHEN** com event suites and compiled definitions in `src/com/event_time_source.cpp` run
- **THEN** clock/epoch/event-set-id behavior, diagnostics and signatures are unchanged, no new `.cpp` is added (`source_cpp` stays 283), and `src/com/CMakeLists.txt` no longer lists the retired public header

#### Scenario: Event vocabulary and closure budgets stay valid

- **WHEN** `check_com_dependencies.py`, `check_json_free.py`, `check_header_closure.py` and `check_header_size.py` run
- **THEN** `event_header.hpp` remains in the com vocabulary group with no heavy parser include, no closure budget is raised, and no header-size budget row is added

#### Scenario: Registries drop the retired header

- **WHEN** `cmake/public-surface.tsv` and `cmake/com-groups.tsv` are inspected
- **THEN** `com/event_time_source.hpp` has no row in either registry, `com-groups.tsv` drops from 67 to 65 data rows when combined with the sequence-tracker retirement, and `check_public_surface`/`check_com_dependencies` pass

### Requirement: Event sequence tracker is folded into the event consumer

`com/event_sequence_tracker.hpp` SHALL be retired by moving its
`SequenceObservation`/`EventSequenceTracker` declarations into existing
`com/event/event_consumer.hpp`; out-of-line definitions remain in
`src/com/event_sequence_tracker.cpp`, test/support includes use the event
consumer header, and no new public header/API/source unit is added.

#### Scenario: Tracker declarations move into event consumer header

- **WHEN** the retired header and `event_consumer.hpp` are inspected
- **THEN** `include/nexigen/com/event_sequence_tracker.hpp` is absent, `event_consumer.hpp` contains the `SequenceObservation`/`EventSequenceTracker` declarations with required includes, and `src/com/event_sequence_tracker.cpp`/com test supports include `event_consumer.hpp`

#### Scenario: Sequence tracking behavior stays identical

- **WHEN** com event-system tests covering single/multi-publisher gap, duplicate, restart and unexpected-reset branches run
- **THEN** all previously covered sequences, counters, callbacks and diagnostics behave identically, with no signature or source-unit change

#### Scenario: Event consumer header stays within budgets

- **WHEN** header-size/closure/com-dependency gates run after the merge
- **THEN** `event_consumer.hpp` remains under the 1 000-line threshold, its closure does not exceed any recorded budget, and it stays in the transport group without reaching new heavy includes

#### Scenario: Retired tracker disappears from registries

- **WHEN** `cmake/public-surface.tsv` and `cmake/com-groups.tsv` are checked
- **THEN** no `com/event_sequence_tracker.hpp` row remains, `public-surface.tsv` loses both com rows, and `check_public_surface` reports only the three remaining structural rows

### Requirement: Synchro sync_faults moves to COM-only definitions support

`include/nexigen/synchro/sync_faults.hpp` SHALL move to
`include/nexigen/synchro/detail/sync_faults.hpp`, be registered as a `com_only`
row of `cmake/definitions-support.tsv`, move from the public `FILE_SET` to the
private detail source list, and be included by the installed synchro impl
headers and tests via the detail path.

#### Scenario: Header moves and all includes update

- **WHEN** the synchro header tree and include users are inspected
- **THEN** the public-path header is absent, `synchro/detail/sync_faults.hpp` exists with identical content/namespace, `sync_consumer_impl.hpp`/`sync_generator_impl.hpp` and `tests/synchro/{consumer,generator,runner}_test.cpp` include the detail path, and no stale public-path includes remain

#### Scenario: Definitions-support registry and CMake install stay consistent

- **WHEN** `cmake/definitions-support.tsv`, `src/synchro/CMakeLists.txt` and install/packaging checks run
- **THEN** the registry has 12 rows (4 `both`, 8 `com_only`) including the new `com_only` synchro row citing ADR 0130, the public `FILE_SET` no longer lists sync_faults, the private detail source list does, and COM/COM-free install-surface and packaging smoke pass

#### Scenario: Synchro fault behavior remains unchanged

- **WHEN** synchro generator/consumer/runner tests (including `NEXIGEN_SYNCHRO_TESTING` fault branches) run
- **THEN** every fault-injection behavior, latency/no-op production path, assertion and `@scenario` binding is preserved

#### Scenario: Public surface drops the synchro row

- **WHEN** `cmake/public-surface.tsv` and `check_public_surface.py --root .` run
- **THEN** `synchro/sync_faults.hpp` is removed from the list, only three rows remain (`com/error_mapping.hpp`, `core/int128.hpp`, `core/json_field.hpp`), and no stale row or new unbacked header appears

### Requirement: Public ceilings and active specifications are lowered to measurement

`quality/build-budget.tsv` SHALL lower `public_headers` to 497 and
`header_ratio` to `497/522 = 0.9521072796934866` with ADR 0130; active
`quality/public-surface`, `app/compile-surface` and `packaging` specs,
`com-groups.tsv` (65 rows), and facts (553 total, 497 public, 54 detail) SHALL
match, keeping JSON reach 1.4 %, direct 6, closure >50 2, JSON-free 219,
closure budget 40 and header-size 0 unchanged.

#### Scenario: Public counts and ratio ceilings match exact measurements

- **WHEN** `check_build_budget.py`, `check_public_surface.py`, `check_definitions_support.py` and `check_com_dependencies.py` run
- **THEN** report shows 497 public headers, ratio 0.952 (497/522), `public_headers`/`header_ratio` rows equal measured values with ADR 0130 cited, JSON 1.4 % (7/497), direct 6, closure 2, 3 public-surface rows, 12 definitions-support rows and 65 com-groups rows

#### Scenario: Active specs track the new shrink-only targets

- **WHEN** `tests/quality/spec_consistency_test.py` and spec hygiene gates run
- **THEN** `quality/public-surface` states at most 497 (at least 80 removals/consolidations), `app/compile-surface` names ceiling 497, `packaging` names twelve rows (4 both, 8 com_only), requirement bodies remain <=500 characters, and all checks pass

#### Scenario: Facts update only for retired headers and records

- **WHEN** `check_architecture_docs.py --show-facts`/`--write` runs after archive
- **THEN** headers_total is 551, headers_public 497, headers_detail 54, modules 19, `source_cpp` 283, CLI 23, capabilities 248, requirements 1 932, scenarios 5 918, ADRs 129, archived_changes 421; all five covered documents embed the updated facts

#### Scenario: Remaining ceilings and JSON metrics stay within budget

- **WHEN** header closure/size, JSON-free, build-budget, layering, detail-privacy and packaging gates run
- **THEN** all 40 closure-budget rows remain valid, closure >50 remains 2, JSON-free remains 219, header-size remains 0 rows, public headers stay shrink-only at 497, and no budget or floor is raised

### Requirement: Tests records and final verification bind the retirement

Capability `quality/public-surface-retirement` SHALL bind 20 scenarios at
floor 100.0 via `tests/quality/public_surface_retirement_test.py`; ADR 0130,
traceability, scenario map, facts and final sequential verification SHALL
record the change with all hard rows and closure headers left for follow-up.

#### Scenario: New test and CTest register all twenty scenarios

- **WHEN** `tests/quality/public_surface_retirement_test.py` and `tests/CMakeLists.txt` are inspected and run
- **THEN** the test is <=500 lines, contains exactly 20 `@scenario quality/public-surface-retirement#...` annotations, passes, and `nexigen_public_surface_retirement_test` is registered in both Python branches with quality label, timeout 120 and skip-return-77 fallback

#### Scenario: Existing active tests and fixtures match the new counts

- **WHEN** `public_surface_compression_test.py`, `config_api_gate_test.py`, JSON-schema/runtime/compiled-data/quick/tooling/retirement/archive/critical/definitions/docs tests run
- **THEN** hardcoded current 500/553/53/6-row/0.958/67/11 expectations are updated to 497/551/54/3-row/0.952/65/12, no assertion is weakened, and historical ADR/archive facts remain frozen

#### Scenario: Traceability and risk rows bind the capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run after archive
- **THEN** `quality/public-surface-retirement` is bound 20/20 at standard floor 100.0, scenario-map/floors are updated by script without lowering, risk rows are 248, and all 248 capabilities meet floors

#### Scenario: Final sequential verification passes with clean ledger closeout

- **WHEN** static gates, targeted com/synchro/packaging/quality suites, CI tier, both coverage tiers and the canonical eight-cell matrix run sequentially with `-j 64`, followed by single-pass ledger closeout
- **THEN** all steps/cells pass with zero failures and only existing named skips, the ledger appends one snapshot per unresolved archive with no new duplicate `(archive, successor, date)` rows, existing archive files stay byte-identical, `graphify update .` is run and the worktree is clean
