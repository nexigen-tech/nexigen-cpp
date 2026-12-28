# ADR 0130: Retire low-risk public-surface exceptions

- **Status:** Accepted
- **Date:** 2026-12-28
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0049, ADR 0051, ADR 0053, ADR 0077, ADR 0086, ADR 0098,
  ADR 0122

## Context

`cmake/public-surface.tsv` still listed six structural detail-namespace
exceptions while `quality/build-budget.tsv` carried the 500-header and
0.9578544061302682 ratio ceilings. Three of the six rows were low-risk and
mechanically retireable without touching the hard `com/error_mapping.hpp`,
`core/int128.hpp`, `core/json_field.hpp` rows or the two closure >50 headers:

- `com/event_time_source.hpp` declared three `com::detail` clock/epoch helpers
  over compiled definitions in `src/com/event_time_source.cpp` and was
  included by `event_consumer_set.hpp` and `event_producer.hpp`.
- `com/event_sequence_tracker.hpp` declared `SequenceObservation` and
  `EventSequenceTracker` over compiled definitions in
  `src/com/event_sequence_tracker.cpp` and was included only by
  `event_consumer.hpp`.
- `synchro/sync_faults.hpp` held test fault helpers/no-ops included by
  `synchro/detail/sync_{consumer,generator}_impl.hpp` and three synchro tests.

## Decision

### Fold event-time helpers into the event header

Delete `include/nexigen/com/event_time_source.hpp` and declare `event_now_ns`,
`make_event_epoch` and `next_event_set_id` in `nexigen::com::detail` inside
`include/nexigen/com/event/event_header.hpp`, adding
`<nexigen/com/pubsub/error.hpp>` for `Result`. Definitions remain in
`src/com/event_time_source.cpp`. `event_consumer_set.hpp`,
`event_producer.hpp` and com failure-test support include the existing event
header; `src/com/CMakeLists.txt`, `cmake/com-groups.tsv` and
`cmake/public-surface.tsv` drop the retired path. No new public header, API
signature, source unit or closure budget row is added.

### Fold the sequence tracker into the event consumer

Delete `include/nexigen/com/event_sequence_tracker.hpp` and move
`SequenceObservation`/`EventSequenceTracker` plus their standard, stats,
header and `LossReason` includes into `include/nexigen/com/event/event_consumer.hpp`
inside `nexigen::com::detail`. Definitions remain in
`src/com/event_sequence_tracker.cpp`; com test supports include
`event_consumer.hpp`; CMake, com-groups and public-surface registries drop the
old path. Behavior, signatures and budget rows are unchanged.

### Demote synchro sync_faults to definitions support

Move `include/nexigen/synchro/sync_faults.hpp` unchanged to
`include/nexigen/synchro/detail/sync_faults.hpp`; update
`synchro/detail/sync_{consumer,generator}_impl.hpp` and
`tests/synchro/{consumer,generator,runner}_test.cpp`. Remove the old path from
the public `FILE_SET HEADERS` in `src/synchro/CMakeLists.txt`, add the detail
path to its private detail sources, and register the row
`nexigen/synchro/detail/sync_faults.hpp	com_only	synchro	0130	hybrid sync test fault helpers required by installed synchro impl support headers`
in `cmake/definitions-support.tsv`. The registry becomes 12 rows (4 `both`,
8 `com_only`, four `synchro/detail` support headers).

### Lower shrink-only ceilings and specs

`quality/build-budget.tsv` lowers `public_headers` value and target to 497 and
`header_ratio` value and target to 497/522 = 0.9521072796934866, both citing
this ADR. `cmake/public-surface.tsv` retains exactly three rows
(`com/error_mapping.hpp`, `core/int128.hpp`, `core/json_field.hpp`);
`cmake/com-groups.tsv` drops from 67 to 65 rows. Active
`quality/public-surface`, `app/compile-surface` and `packaging` specs record
the new targets. Facts become 551 headers total (497 public + 54 detail), 19
modules, `source_cpp` 283, CLI 23. JSON reach stays 1.4 % (7/497), direct
carriers 6, header closure over 50 = 2, JSON-free 219, closure budget rows 40
and header-size budget rows 0; no closure or header-size budget is raised.

### Records and verification

Add capability `quality/public-surface-retirement` (5 requirements / 20
scenarios, standard/100.0), `tests/quality/public_surface_retirement_test.py`
and the `nexigen_public_surface_retirement_test` CTest in both Python branches,
ADR 0130 with the index row, traceability/risk/scenario-map records, generated
facts/quality summary, docs/glossaries/CHANGELOG and active quality-test count
updates.

## Rejected alternatives

- **Retire all six rows at once:** `com/error_mapping.hpp`, `core/int128.hpp`
  and `core/json_field.hpp` are hard signature/parser/detail-boundary rows that
  need separate architectural work; bundling them would expand this low-risk
  change.
- **Move the three declarations into new detail headers:** adds public or
  installed files and recreates the public-surface problem; folding them into
  existing headers keeps the surface net-shrinker and self-contained.
- **Keep `synchro/sync_faults.hpp` public:** the installed synchro impl support
  headers are already detail support and their fault helper belongs beside
  them; registering the moved header as `com_only` keeps COM-free installs
  clean.
- **Lower `header_closure_over_50` to 0:** deleting the three headers does not
  move `app/application_events.hpp` or `logging/iceoryx2_logger.hpp` below 50;
  lowering prematurely would fail the measured ceiling.
- **Raise closure budgets for `event_header.hpp`/`event_consumer.hpp`:** no
  budget increase is needed; the existing 40-row closure registry stays valid.

## Verification

- `check_build_budget.py` reports 497 public headers, ratio 0.952 (497/522),
  JSON 1.4 % (7/497), direct 6 and closure >50 = 2; `check_public_surface.py`
  reports 3 rows; `check_definitions_support.py` reports 12 rows (4 `both`,
  8 `com_only`); `check_com_dependencies.py` reports 65 headers and
  `check_json_free.py` 219 header(s).
- `check_header_closure.py` (40 rows), `check_header_size.py` (0 rows),
  `check_layering.py`, `check_detail_privacy.py`, packaging/install-surface
  COM and COM-free smoke tests pass without raising budgets.
- Targeted com/synchro suites, the new capability test, strict OpenSpec
  validation, `scripts/validate.sh --tier ci`, both coverage tiers
  (`--tier coverage`, `--tier coverage-com`) and the sequential eight-cell
  Debug/Release/TSan/ASan x COM/COM-free `scripts/run-test-matrix.sh -j 64`
  matrix pass.
- Post-archive expected facts are 19 modules, 551 headers (497 public + 54
  detail), `source_cpp` 283, CLI 23, 248 capabilities, 1 932 requirements,
  5 918 scenarios, 129 ADRs and 421 archived changes; the archive-fact ledger
  appends one snapshot per unresolved archive via
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor retire-low-risk-public-surface --date 2026-12-28` with no
  duplicate `(archive, successor, date)` rows and unchanged archive bytes.

## Migration

No production API, behavior, schema, contract or hot-path migration is
required. Installed consumers including the two retired com headers switch to
`<nexigen/com/event/event_header.hpp>` or
`<nexigen/com/event/event_consumer.hpp>`; synchro detail support includes use
`<nexigen/synchro/detail/sync_faults.hpp>`. Rollback is a revert of this
change and its registry/spec updates.
