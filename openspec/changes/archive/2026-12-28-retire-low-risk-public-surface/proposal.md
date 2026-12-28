# Proposal

## Why

The public-surface criterion is still at 9.95 because `cmake/public-surface.tsv`
carries six structural detail-namespace exceptions and `quality/build-budget.tsv`
keeps the old 500-header/0.958-ratio ceilings. Three of those six rows are
low-risk, mechanically retireable without touching the hard core JSON-schema
or template/hot-path floors:

- `com/event_time_source.hpp` is a 25-line declaration-only header included by
  `event_consumer_set.hpp` and `event_producer.hpp`; its definitions already
  live in `src/com/event_time_source.cpp`. Its three declarations can live in
  existing `com/event/event_header.hpp` (which both users already include
  transitively/directly) with no new public header.
- `com/event_sequence_tracker.hpp` (86 lines) is included only by
  `com/event/event_consumer.hpp`; its out-of-line definition already lives in
  `src/com/event_sequence_tracker.cpp`. Moving the class/includes into
  `event_consumer.hpp` removes one public header with no new dependency.
- `synchro/sync_faults.hpp` (287 lines) is included only by
  `synchro/detail/sync_{consumer,generator}_impl.hpp` and three synchro tests;
  moving it to `include/nexigen/synchro/detail/sync_faults.hpp` and listing it
  as a COM-only definitions-support header removes the public path without
  exposing an incomplete install.

This is a low-risk surface-retirement change: three rows leave
`public-surface.tsv` (6 → 3), `public_headers` lowers 500 → 497,
`header_ratio` lowers from 500/522 (0.957854…) to 497/522 (0.952107…),
`headers_total` 553 → 551 and detail 53 → 54. The three hard exceptions
(`com/error_mapping.hpp`, `core/int128.hpp`, `core/json_field.hpp`) and both
closure >50 headers remain for later architectural work.

## What Changes

- **Merge event-time helpers into the event header.** Delete
  `include/nexigen/com/event_time_source.hpp`; move its three
  `com::detail` declarations into `include/nexigen/com/event/event_header.hpp`
  (adding the error vocabulary include needed for `Result`); update
  `src/com/event_time_source.cpp` and com test/support includes to the new
  path; remove the old header from `src/com/CMakeLists.txt`, `com-groups.tsv`
  and `public-surface.tsv`.
- **Merge sequence tracker into the event consumer.** Delete
  `include/nexigen/com/event_sequence_tracker.hpp`; move
  `SequenceObservation`/`EventSequenceTracker` and required standard/loss
  includes into `include/nexigen/com/event/event_consumer.hpp`; update
  `src/com/event_sequence_tracker.cpp` and com test/support includes to
  `event_consumer.hpp`; remove the old header from `src/com/CMakeLists.txt`,
  `com-groups.tsv` and `public-surface.tsv`.
- **Demote sync-faults to synchro definitions support.** Move
  `include/nexigen/synchro/sync_faults.hpp` to
  `include/nexigen/synchro/detail/sync_faults.hpp`; update the two synchro
  detail-impl headers and three synchro tests; move it from the public
  `FILE_SET` to the private detail source list in `src/synchro/CMakeLists.txt`
  and add `nexigen/synchro/detail/sync_faults.hpp` as a `com_only` row in
  `cmake/definitions-support.tsv` (definitions-support rows 11 → 12: 4 `both`,
  8 `com_only`). Remove its `public-surface.tsv` row.
- **Lower shrink-only public ceilings and specs.** `quality/build-budget.tsv`
  lowers `public_headers` to `497` and `header_ratio` to
  `497/522 = 0.9521072796934866` with ADR 0130; update
  `quality/public-surface` scenario to at most 497 (at least 80
  removals/consolidations), `app/compile-surface` ceiling to 497 and `packaging`
  definitions-support counts to twelve/four/eight. `public-surface.tsv` keeps
  exactly three structural rows; `com-groups.tsv` drops to 65 rows; JSON reach
  stays 1.4 % (7/497), direct carriers 6, closure budget 40 and closure >50 = 2
  unchanged.
- **Tests, docs and records.** Add capability
  `quality/public-surface-retirement` (5 requirements / 20 scenarios) and
  `tests/quality/public_surface_retirement_test.py` (<=500 lines, 20 scenario
  annotations, both Python CTest branches); add ADR 0130 and update AGENTS/
  config/architecture-rules/quality-gates/JSON-schema/config docs, glossaries,
  CHANGELOG, generated facts/quality summary, active quality tests hardcoding
  500/553/53/6 rows/0.958 and traceability/risk/scenario-map records. Expected
  facts after archive: `headers_total 553 -> 551`,
  `headers_public 500 -> 497`, `headers_detail 53 -> 54`,
  `capabilities 247 -> 248`, `requirements 1927 -> 1932`,
  `scenarios 5898 -> 5918`, `adrs 128 -> 129`,
  `archived_changes 420 -> 421`; modules 19, `source_cpp` 283 and CLI 23
  unchanged.

## Capabilities

### New Capabilities

- `quality/public-surface-retirement`: low-risk retirement of three public
  surface exceptions via event-header/event-consumer consolidation and synchro
  details-support demotion, lowered ceilings/specs/docs and verification
  (5 requirements, 20 scenarios).

### Modified Capabilities

- `quality/public-surface`: the reviewed installed surface target is at most
  497 public headers (at least 80 removals/consolidations), with shrink-only
  ceilings and ratio lowered to the new measured values.
- `app/compile-surface`: the built-in policy/library-unit scenario records the
  public header ceiling as 497 instead of 500.
- `packaging`: installed detail support is exactly twelve rows (`4 both`,
  `8 com_only`, including the COM-only synchro sync_faults support).

## Impact

- **Performance/latency/memory:** no hot-path or runtime behavior change;
  `event_header.hpp` gains three inline-compatible declarations over existing
  out-of-line definitions; event consumer gains tracker declarations already
  used; `sync_faults` code is unchanged and test-only/no-op in production.
  Header closures do not exceed any recorded budget; no new source `.cpp`
  (`source_cpp` stays 283).
- **Public API/contracts:** removes three installed public headers and lowers
  public header count 500 → 497; public signatures/semantics, schemas,
  examples, platform contracts, config API and events remain functionally
  unchanged. `public-surface.tsv` goes 6 → 3 rows; `definitions-support.tsv`
  goes 11 → 12 rows (`4 both`, `8 com_only`); `com-groups.tsv` goes 67 → 65
  rows.
- **Budgets/facts:** `public_headers` 497 and `header_ratio`
  0.9521072796934866; headers 551 (497 public + 54 detail), modules 19,
  `source_cpp` 283, CLI 23; JSON reach 1.4 % (7/497), direct 6, closure >50 2,
  JSON-free 219, header closure budget 40, header-size budget 0.
- **Code/docs/tests:** deletions/moves and include/CMake updates under
  `include/nexigen/{com,synchro}`, `src/{com,synchro}`, definitions/public/
  com-group/closure/build-budget registries, quality tests/fixtures and active
  docs; new ADR 0130 and capability test; no changes to the three remaining
  hard public-surface rows or closure >50 headers.
- **Verification:** strict OpenSpec, architecture docs/facts/quality summary,
  public-surface/definitions/install/packaging/header/closure/build-budget/
  JSON-free gates; targeted com/synchro/quality tests; sequential CI tier,
  both coverage tiers and final eight-cell matrix; closeout ledger append once
  with no archived amendment changes.
