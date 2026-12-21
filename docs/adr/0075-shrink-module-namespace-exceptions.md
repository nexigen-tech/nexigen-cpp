# ADR 0075: Shrink module namespace exceptions with owning-module headers

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `shrink-module-namespace-exceptions`
- **Decision:** Replace 14 cross-module namespace forward-declaration rows in
  `cmake/module-namespace-exceptions.tsv` with includes of existing
  owning-module headers, add a module-local `com::EventConsumerSet` forward
  declaration to `com/pubsub/node.hpp`, and update the six affected dependent
  closure budgets plus the ADR-backed `header_closure_over_50` build-budget row
  (2 → 4). Eleven deliberate exception rows remain.
- **Spec:** None (`skip_specs: true`); the existing `quality/module-layering`
  namespace rule and its shrink-only exception mechanism already describe the
  contract.
- **Gates:** `openspec validate shrink-module-namespace-exceptions --strict`;
  `python3 cmake/check_module_namespace.py --root .` (11 exceptions);
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_json_free.py --root .`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; affected header/compile-surface probes and
  suites; canonical coverage tiers and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Context

The mechanical layering gates are green: `check_layering.py` reports zero
baseline rows, zero `core/detail` includes and zero shims;
`check_link_graph.py` reports 32 targets in 19 modules and zero baseline rows;
`check_detail_privacy.py` reports zero baseline rows. The remaining reviewed
layering debt is `cmake/module-namespace-exceptions.tsv` with 25 shrink-only
rows for public headers that open another module's namespace to forward-declare
types named only in pointers, references or template signatures. Baseline
facts after `canview-default-timebase`: 19 modules, 620 headers (567 public +
53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 526
requirements, 4 356 scenarios, 73 ADRs, 357 archived changes.

Most of those declarations can be supplied by existing owning-module headers
without adding public headers, changing public signatures, or raising any
public facade closure budget. The affected headers and their closure changes
are:

| Header | Before | After | Budget / note |
|---|---:|---:|---|
| `app/application.hpp` | 23 | 38 | 50; includes `metrics/meter.hpp`, `tracing/tracer.hpp` |
| `app/application_ports.hpp` | 0 | 10 | no row; includes `com/event/i_event_consumer.hpp` |
| `app/telemetry_layout.hpp` | 6 | 19 | no row; includes metrics/tracing settings |
| `canopen/observability/detail/runtime_metrics.hpp` | 31 | 33 | no row; includes `metrics/meter.hpp` |
| `synchro/sync_consumer.hpp` | 34 | 42 | 50 |
| `synchro/sync_generator.hpp` | 28 | 38 | 50 |
| `synchro/sync_runner.hpp` | 36 | 44 | 50 |
| `hw/can/com/can_receiver.hpp` | 48 | 55 | no row |
| `hw/can/com/can_transmitter.hpp` | 40 | 53 | no row |

All affected headers are free of JSON-parser chains. The two `hw/can/com`
headers exceed the 50-header concentration threshold, so the public
`header_closure_over_50` count rises from 2 to 4. The changed public headers
also raise six dependent budgeted headers that include them:
`app/detail/application_impl.hpp` 24 → 39 (budget 26),
`app/detail/application_impl_definitions.hpp` 98 → 102 (budget 98),
`app/detail/application_impl_state.hpp` 36 → 55 (budget 36),
`synchro/detail/sync_generator_impl.hpp` 87 → 88 (budget 87),
`synchro/detail/sync_consumer_impl.hpp` 76 → 77 (budget 76) and
`synchro/detail/sync_runner_impl.hpp` 85 → 86 (budget 85).

## Decision

### D1. Remove 14 rows using existing owning-module headers

Delete exactly these rows from `cmake/module-namespace-exceptions.tsv` and add
the corresponding existing-header includes:

| Header | Removed namespace row(s) | Added include(s) |
|---|---|---|
| `app/application.hpp` | `nexigen::metrics`, `nexigen::tracing` (2) | `nexigen/metrics/meter.hpp`, `nexigen/tracing/tracer.hpp` |
| `app/application_ports.hpp` | `nexigen::com` (1) | `nexigen/com/event/i_event_consumer.hpp` |
| `app/telemetry_layout.hpp` | `nexigen::metrics`, `nexigen::tracing` (2) | `nexigen/metrics/metrics_settings.hpp`, `nexigen/tracing/tracing_settings.hpp` |
| `canopen/observability/detail/runtime_metrics.hpp` | `nexigen::metrics` (1) | `nexigen/metrics/meter.hpp` |
| `synchro/sync_consumer.hpp` | `nexigen::com`, `nexigen::metrics` (2) | `nexigen/com/pubsub/node.hpp`, `nexigen/metrics/meter.hpp` |
| `synchro/sync_generator.hpp` | `nexigen::com`, `nexigen::metrics` (2) | `nexigen/com/pubsub/node.hpp`, `nexigen/metrics/meter.hpp` |
| `synchro/sync_runner.hpp` | `nexigen::com`, `nexigen::metrics` (2) | `nexigen/com/pubsub/node.hpp`, `nexigen/metrics/meter.hpp` |
| `hw/can/com/can_receiver.hpp` | `nexigen::com` (1) | `nexigen/com/event/event_producer.hpp` |
| `hw/can/com/can_transmitter.hpp` | `nexigen::com` (1) | `nexigen/com/event/event_producer.hpp` |

`app/application.hpp` keeps its `nexigen::com` block because the full com
producer/consumer headers would exceed its 50 closure budget. All public
declarations and Doxygen comments outside the removed forward-declaration
blocks stay unchanged.

`sync_runner.hpp` names `com::EventConsumerSet<max_consumers>` in its
`wait_set()` signatures. Neither `com/pubsub/node.hpp` nor
`metrics/meter.hpp` declared that template, and including
`com/event/event_consumer_set.hpp` is rejected by the synchro declaration
probe (`tests/synchro/compile_surface/synchro_declaration_only.cpp` forbids
`event_consumer_set` in the declaration header and it would raise closure to
50). Add the module-local forward declaration
`template <std::size_t MaxConsumers> class EventConsumerSet;` to
`include/nexigen/com/pubsub/node.hpp`; that owning-module header is already
included by all three synchro declaration surfaces, so no include or closure
is added and the namespace rule is satisfied.

### D2. Update dependent closure budgets and build budget

Update six existing `cmake/header-closure-budget.tsv` rows to the measured
closures (`app/detail/application_impl.hpp` 39,
`app/detail/application_impl_definitions.hpp` 102,
`app/detail/application_impl_state.hpp` 55,
`synchro/detail/sync_generator_impl.hpp` 88,
`synchro/detail/sync_consumer_impl.hpp` 77,
`synchro/detail/sync_runner_impl.hpp` 86) and record the measurement in their
notes. No budget row is added and no public facade budget is raised.

Update `quality/build-budget.tsv` `header_closure_over_50` from 2 to 4 with
`0075-shrink-module-namespace-exceptions.md` as its ADR cell. The four public
headers over 50 after this change are `app/application_events.hpp` (70),
`logging/iceoryx2_logger.hpp` (64), `hw/can/com/can_receiver.hpp` (55) and
`hw/can/com/can_transmitter.hpp` (53). All other build-budget rows stay
unchanged.

### D3. Keep 11 deliberate exceptions

Retain these rows byte-identically with unchanged reasons:

- `app/application.hpp` `nexigen::com` (1) — full com headers would exceed the
  50 closure budget;
- `app/telemetry_identity.hpp` `nexigen::logging`, `metrics`, `tracing` (3) —
  shared policy forward declarations; concrete logger/sink/tracer headers
  would add heavy closures (for example console logger closure 45);
- `app/app_settings.hpp` `nexigen::tracing` (1) — ADR 0036 opaque storage
  deliberately keeps the tracing settings tree out of the aggregate;
- `app/telemetry_core.hpp` `nexigen::chrono`, `logging`, `metrics`, `tracing`
  (4) — declaration-surface closure budget 15 (current 7); the settings/client
  headers would exceed it;
- `core/serialization_mandate.hpp` `nexigen` (1) — generic `nexigen::to_string`
  relies on enclosing-namespace ordinary lookup;
- `metrics/metric_provider.hpp` `nexigen::runtime` (1) — including
  `runtime/thread_management.hpp` would make closure 21 against budget 20.

`cmake/check_module_namespace.py` is unchanged and reports
`ok (11 exception(s))`.

### Rejected alternatives

- **Add new `fwd.hpp` forwarding headers:** rejected; raises `public_headers`
  above 567 and `header_ratio` above the 1.422 ceiling.
- **Move cross-module types to `contracts` or lower modules:** rejected; public
  API/ABI and module-rank changes outside this cleanup.
- **Include `com/event/event_consumer_set.hpp` in `sync_runner.hpp`:** rejected;
  the synchro declaration probe forbids it and closure would reach 50 instead
  of the expected 44.
- **Pull settings trees into `app/app_settings.hpp` or `telemetry_core.hpp`:**
  rejected; would undo ADR 0036 opacity and exceed closure budgets.
- **Change the generic `nexigen::to_string` contract:** rejected; the existing
  enclosing-scope lookup is intentional mandate 9 behavior.
- **Force remaining rows to zero by moving types:** rejected; changes public
  API/ABI for no functional gain.

## Consequences

- `cmake/module-namespace-exceptions.tsv` shrinks 25 → 11 rows (−56 %); the
  file stays shrink-only and `check_module_namespace.py` reports 11 exceptions.
- No public header is added: headers stay 620 (567 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 526,
  scenarios 4 356; public APIs, module ranks and link targets are unchanged.
- `include/nexigen/com/pubsub/node.hpp` gains the module-local
  `com::EventConsumerSet` forward declaration (no closure change).
- Six dependent `cmake/header-closure-budget.tsv` rows rise to the measured
  closures (39/102/55/88/77/86); `quality/build-budget.tsv`
  `header_closure_over_50` rises 2 → 4 by this ADR-backed decision. No new
  budget rows and no public facade budget increases.
- After archive, facts are 73 → 74 ADRs and 357 → 358 archived changes;
  all other facts stay unchanged.

## Verification

- Static gates listed above were run sequentially; `check_module_namespace`
  reports exactly 11 exceptions, `check_header_closure` is green with all 42
  budgeted rows (including the six updated dependent rows), and
  `check_build_budget` is green with the ADR-backed `header_closure_over_50`
  4/4 row.
- Affected compile-surface/header probes and suites passed in the COM-free
  (`build-verify`) and COM (`build-release-com`) trees: app compile-surface and
  policy probes, synchro declaration/support/negative-link probes, hw CAN and
  canopen observability suites, packaging/install-surface test; canview tests
  passed in the COM coverage tree. Canonical coverage tiers ran sequentially
  with `-j 64`: `coverage` 220 s (tests 179.70 s; 96.7 % lines, 86.7 %
  branches; 50/50 tests), `coverage-com` 365 s (tests 283.42 s; 95.5 % lines,
  84.3 % branches; 156/156 tests including `nexigen_canview_tests`). The full
  sequential eight-cell test matrix passed with zero failures: each COM-free
  cell ran 133 passed / 2 named skipped of 135 total and each COM cell ran 241
  passed / 1 named skipped of 242 total, with only existing named skips and no
  coverage floor, exclusion or test-cycle budget changes; report-only
  `report_test_cycle.py --root .` warned on cell wall times without tightening
  budgets.
- Archive facts verified with `expected-facts.tsv`: modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 526, scenarios 4 356, ADRs 74, archived changes 358. All 27
  archives pass `--check-change-facts` with append-only predecessor
  `amendment.md` corrections, and `openspec validate --archived --strict`
  passes 358 / 0.
