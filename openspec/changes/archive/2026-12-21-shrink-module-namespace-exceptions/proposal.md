# Proposal

## Why

The module layering gates are green (`check_layering`, `check_link_graph`,
`check_detail_privacy` all have zero baseline rows), but
`cmake/module-namespace-exceptions.tsv` still carries **25 shrink-only rows**:
public headers that open another module's namespace solely to forward-declare
types named in pointers, references or template signatures. They are
intentional and reviewed, but they are the main residual marker that module
boundaries still rely on special-case exceptions.

Many of those forward declarations can be replaced by including the owning
module's existing lightweight header without adding a public header, changing
a public signature or exceeding a closure budget:

- `app/application.hpp` already has closure 23/50; including
  `metrics/meter.hpp` and `tracing/tracer.hpp` reaches 38/50 (the direct
  headers plus their transitive headers; still within 50) and removes the
  `nexigen::metrics` and `nexigen::tracing` rows (the `nexigen::com` block
  remains because the full com producer/consumer headers would exceed 50);
- `app/application_ports.hpp` can include
  `com/event/i_event_consumer.hpp` (closure 0 → 10, no budget row);
- `app/telemetry_layout.hpp` can include `metrics/metrics_settings.hpp` and
  `tracing/tracing_settings.hpp` (closure 6 → 19, no budget row);
- `canopen/observability/detail/runtime_metrics.hpp` can include
  `metrics/meter.hpp` (closure 31 → 33);
- `synchro/sync_consumer.hpp`, `sync_generator.hpp` and `sync_runner.hpp` can
  include `com/pubsub/node.hpp` and `metrics/meter.hpp` (closures 34/28/36 →
  42/38/44, all within their 50 budgets), removing six rows; the owning
  `com/pubsub/node.hpp` gains the module-local forward declaration of
  `com::EventConsumerSet` (no include, no closure change) so `sync_runner.hpp`
  can drop its `nexigen::com` block;
- `hw/can/com/can_receiver.hpp` and `can_transmitter.hpp` can include
  `com/event/event_producer.hpp` (closures 48/40 → 55/53; no closure budget
  row), removing two rows.
- The changed public headers raise the closures of six dependent headers that
  include them; their existing `cmake/header-closure-budget.tsv` rows are
  updated to the new measured values (`app/detail/application_impl.hpp` 39,
  `app/detail/application_impl_definitions.hpp` 102,
  `app/detail/application_impl_state.hpp` 55,
  `synchro/detail/sync_generator_impl.hpp` 88,
  `synchro/detail/sync_consumer_impl.hpp` 77,
  `synchro/detail/sync_runner_impl.hpp` 86). No public facade budget is raised
  and no new budget row is added.

Target: **25 → 11 rows** (14 removed, −56 %). The 11 remaining rows are
deliberately left because removing them would require a new public header
(blocked by `public_headers` 567 and `header_ratio` 1.422 ceilings), a public
API/ABI change, or pulling a heavy settings tree into a header that ADR 0036
deliberately keeps opaque:

- `app/application.hpp` `nexigen::com` (1);
- `app/app_settings.hpp` `nexigen::tracing` (1);
- `app/telemetry_core.hpp` `nexigen::chrono` / `logging` / `metrics` /
  `tracing` (4; closure budget 15, current 7);
- `app/telemetry_identity.hpp` `nexigen::logging` / `metrics` / `tracing`
  (3; shared forward declarations for policy headers);
- `core/serialization_mandate.hpp` `nexigen` (1; generic `nexigen::to_string`
  enclosing-scope lookup);
- `metrics/metric_provider.hpp` `nexigen::runtime` (1; including
  `runtime/thread_management.hpp` would make closure 21 over the 20 budget).

Baseline on the current tree (after `canview-default-timebase`, facts 73 ADRs
/ 357 archived changes): 19 modules, 620 headers (567 public + 53 detail),
249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 526 requirements,
4 356 scenarios, 73 ADRs, 357 archived changes; no active changes. All 26
archived changes with `expected-facts.tsv` pass `--check-change-facts`; 64
ratchet gates; scenario map 1 042 / 4 356 = 23.92 %.

## What Changes

- **Replace 14 cross-module namespace blocks with existing owning-module
  headers** (no new headers, no public API change, no public facade closure
  budget change):
  - `app/application.hpp`: include `<nexigen/metrics/meter.hpp>` and
    `<nexigen/tracing/tracer.hpp>`; remove `nexigen::metrics` and
    `nexigen::tracing` forward-declaration blocks; keep the `nexigen::com`
    block (closure 23 → 38, budget 50);
  - `app/application_ports.hpp`: include
    `<nexigen/com/event/i_event_consumer.hpp>`; remove `nexigen::com` block
    (closure 0 → 10);
  - `app/telemetry_layout.hpp`: include
    `<nexigen/metrics/metrics_settings.hpp>` and
    `<nexigen/tracing/tracing_settings.hpp>`; remove both blocks (closure
    6 → 19);
  - `canopen/observability/detail/runtime_metrics.hpp`: include
    `<nexigen/metrics/meter.hpp>`; remove `nexigen::metrics` block (closure
    31 → 33);
  - `synchro/sync_consumer.hpp`, `sync_generator.hpp`, `sync_runner.hpp`:
    include `<nexigen/com/pubsub/node.hpp>` and `<nexigen/metrics/meter.hpp>`;
    remove the `nexigen::com` and `nexigen::metrics` blocks in each (6 rows;
    closures 34/28/36 → 42/38/44, budget 50); add the module-local
    `com::EventConsumerSet` forward declaration to
    `include/nexigen/com/pubsub/node.hpp` so `sync_runner.hpp` no longer opens
    `nexigen::com`;
  - `hw/can/com/can_receiver.hpp`, `can_transmitter.hpp`: include
    `<nexigen/com/event/event_producer.hpp>`; remove the `nexigen::com`
    blocks (2 rows; closures 48/40 → 55/53).
- **Update the six dependent closure-budget rows** in
  `cmake/header-closure-budget.tsv` to the new measured closures
  (`app/detail/application_impl.hpp` 39,
  `app/detail/application_impl_definitions.hpp` 102,
  `app/detail/application_impl_state.hpp` 55,
  `synchro/detail/sync_generator_impl.hpp` 88,
  `synchro/detail/sync_consumer_impl.hpp` 77,
  `synchro/detail/sync_runner_impl.hpp` 86); no new rows and no public facade
  budget increase.
- **Update `quality/build-budget.tsv` `header_closure_over_50` from 2 to 4**
  with ADR 0075 as its decision reference: the two `hw/can/com` headers now
  reach 55/53 and join the two pre-existing headers over 50
  (`app/application_events.hpp` 70 and `logging/iceoryx2_logger.hpp` 64); all
  other build-budget rows stay unchanged.
- **Shrink `cmake/module-namespace-exceptions.tsv` to 11 rows** (14 deleted,
  no new rows, no reason changes for the remaining rows). The file stays
  shrink-only; `cmake/check_module_namespace.py` remains unchanged and must
  report `ok (11 exception(s))`.
- **Record the decision** in
  `docs/adr/0075-shrink-module-namespace-exceptions.md` (Accepted,
  2026-12-21): the 14 removed rows, the `com/pubsub/node.hpp` forward
  declaration, the six dependent closure-budget updates, the
  `header_closure_over_50` 2 → 4 build-budget update, the 11 intentionally
  retained rows with reasons, why new `fwd.hpp` headers were rejected
  (public_headers 567 and header_ratio 1.422 ceilings), why ADR 0036 opaque
  settings and the generic `nexigen::to_string` stay, closure-budget impact and
  verification.
- **Documentation:** update `docs/agents/architecture-rules.md` Refinement log
  and `docs/agents/quality-gates.md` module-namespace section with the 25 → 11
  shrink, the six dependent closure-budget row updates and the
  `header_closure_over_50` 2 → 4 build-budget update; add an Unreleased
  `shrink-module-namespace-exceptions` section to `CHANGELOG.md`. No spec
  delta: the existing `quality/module-layering` namespace requirement already
  describes the shrink-only exception mechanism (`.openspec.yaml`
  `skip_specs: true`).

## Capabilities

### Modified Capabilities

None. The change removes reviewed exception rows and replaces forward
declarations with existing headers while preserving public APIs and all
existing requirements/scenarios (`skip_specs: true`).

## Impact

- **Headers (no new files):** `include/nexigen/app/application.hpp`,
  `application_ports.hpp`, `telemetry_layout.hpp`;
  `include/nexigen/canopen/observability/detail/runtime_metrics.hpp`;
  `include/nexigen/com/pubsub/node.hpp`;
  `include/nexigen/hw/can/com/can_receiver.hpp`, `can_transmitter.hpp`;
  `include/nexigen/synchro/sync_consumer.hpp`, `sync_generator.hpp`,
  `sync_runner.hpp`.
- **Quality metadata:** `cmake/module-namespace-exceptions.tsv` (25 → 11
  rows); `cmake/header-closure-budget.tsv` (six existing dependent rows updated
  to measured values: 39/102/55/88/77/86; no new rows, public facade budgets
  unchanged); `quality/build-budget.tsv` (`header_closure_over_50` 2 → 4,
  ADR 0075). No `cmake/layering.tsv`, `cmake/link-targets.tsv`,
  `cmake/public-surface.tsv`, `cmake/definitions-support.tsv`,
  `quality/ratchet.tsv`, `quality/scenario-map.tsv` or coverage-exclusion
  change.
- **Docs/records:** `docs/adr/0075-shrink-module-namespace-exceptions.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
  `CHANGELOG.md`, generated facts regions after archive.
- **Gates:** `openspec validate shrink-module-namespace-exceptions --strict`;
  `python3 cmake/check_module_namespace.py --root .` (11 exceptions);
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_header_closure.py --root .` (with the six dependent rows
  updated); `python3 cmake/check_json_free.py --root .`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_build_budget.py --root .` (ADR 0075-backed
  `header_closure_over_50` 2 → 4);
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; affected header/smoke tests; canonical
  coverage tiers sequentially with `-j 64`; full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19, headers 620 (567 public + 53
  detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 526, scenarios 4 356 unchanged; ADRs **73 → 74**, archived changes
  **357 → 358**.
