# Design

## Context

Baseline on the current tree (after `canview-default-timebase`, facts 73 ADRs
/ 357 archived changes): 19 modules, 620 headers (567 public + 53 detail),
249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 526 requirements,
4 356 scenarios, 73 ADRs, 357 archived changes; no active changes. All 26
archived changes with `expected-facts.tsv` pass `--check-change-facts`; 64
ratchet gates; scenario map 1 042 / 4 356 = 23.92 %.

Mechanical layering gates are clean: `check_layering.py` reports 0 baseline
rows, 0 `core/detail` includes and 0 shims; `check_link_graph.py` reports 32
targets / 19 modules and 0 baseline rows; `check_detail_privacy.py` reports 0
baseline rows. The remaining layering debt is `cmake/module-namespace-exceptions.tsv`
with **25 shrink-only rows**: public headers opening another module's
namespace for forward declarations (or, in `core/serialization_mandate.hpp`,
the generic `nexigen::to_string`).

Current affected closures (from `check_header_closure.py --report` and the
shared header graph):

| Header | Current closure | Budget | Candidate include(s) | New closure |
|---|---:|---:|---|---:|
| `app/application.hpp` | 23 | 50 | `metrics/meter.hpp`, `tracing/tracer.hpp` | 38 |
| `app/application_ports.hpp` | 0 | — | `com/event/i_event_consumer.hpp` | 10 |
| `app/telemetry_layout.hpp` | 6 | — | `metrics/metrics_settings.hpp`, `tracing/tracing_settings.hpp` | 19 |
| `canopen/observability/detail/runtime_metrics.hpp` | 31 | — | `metrics/meter.hpp` | 33 |
| `synchro/sync_consumer.hpp` | 34 | 50 | `com/pubsub/node.hpp`, `metrics/meter.hpp` | 42 |
| `synchro/sync_generator.hpp` | 28 | 50 | `com/pubsub/node.hpp`, `metrics/meter.hpp` | 38 |
| `synchro/sync_runner.hpp` | 36 | 50 | `com/pubsub/node.hpp`, `metrics/meter.hpp` | 44 |
| `hw/can/com/can_receiver.hpp` | 48 | — | `com/event/event_producer.hpp` | 55 |
| `hw/can/com/can_transmitter.hpp` | 40 | — | `com/event/event_producer.hpp` | 53 |

No affected header is on `cmake/json-free-headers.txt`; the candidate headers
have no JSON-parser chain. No new public headers are added: `public_headers`
stays 567 and `header_ratio` stays 1.422.

The changed headers raise the closures of six dependent headers that include
them: `app/detail/application_impl.hpp` 24 → 39 (budget 26),
`app/detail/application_impl_definitions.hpp` 98 → 102 (budget 98),
`app/detail/application_impl_state.hpp` 36 → 55 (budget 36),
`synchro/detail/sync_generator_impl.hpp` 87 → 88 (budget 87),
`synchro/detail/sync_consumer_impl.hpp` 76 → 77 (budget 76), and
`synchro/detail/sync_runner_impl.hpp` 85 → 86 (budget 85). Their existing
budget rows are updated to the new measured values; no new rows are added and
no public facade budget changes. The two `hw/can/com` public headers reach
closures 55 and 53, so the public-header concentration metric
`header_closure_over_50` rises from 2 to 4 (joining the pre-existing
`app/application_events.hpp` 70 and `logging/iceoryx2_logger.hpp` 64); the
single `quality/build-budget.tsv` row is updated with ADR 0075 as its decision
reference.

## Goals / Non-Goals

**Goals:**

- Remove 14 of the 25 `module-namespace-exceptions.tsv` rows by including
  existing owning-module headers instead of reopening their namespaces.
- Keep the 11 unavoidable rows documented with unchanged reasons; keep the
  file shrink-only and `check_module_namespace.py` behavior unchanged.
- Preserve public APIs, module ranks, link graph, header closures within
  existing budgets, JSON-free headers, public surface and all facts except
  ADR/archive counts after archive.
- Record the decision in ADR 0075 and update docs/changelog.

**Non-Goals:**

- No new public/forwarding headers (`public_headers` 567 and `header_ratio`
  1.422 ceilings stay untouched).
- No public API/ABI changes, no module rank/target changes, no new closure
  budget rows, no public facade budget raises, no changes to
  `cmake/layering.tsv`, `link-targets.tsv`, `public-surface.tsv`,
  `definitions-support.tsv`, `quality/ratchet.tsv` or `quality/scenario-map.tsv`.
  The six dependent `cmake/header-closure-budget.tsv` rows are updated to their
  new measured closures because they include the changed public headers, and
  `quality/build-budget.tsv` records the ADR 0075-backed
  `header_closure_over_50` 2 → 4 change for the two `hw` CAN headers.
- No attempt to force the remaining 11 rows to zero by pulling heavy settings
  trees into `app` headers (ADR 0036 opacity), moving types across modules,
  or changing the generic `nexigen::to_string` contract.

## Decisions

### D1. Remove 14 rows using existing owning-module headers

Delete exactly these rows from `cmake/module-namespace-exceptions.tsv` and add
the corresponding existing-header includes:

| Header | Remove namespace row(s) | Add include(s) |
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

Keep the `nexigen::com` block in `app/application.hpp` (the full com
producer/consumer headers would push its closure above the 50 budget) and all
other rows not listed above. Remove now-unused forward declarations only when
the included header already provides the type; keep Doxygen comments and
public declarations unchanged. `synchro` headers are COM-only and their new
closures 42/38/44 remain within the 50 budget; `app/application.hpp` 38 ≤ 50.
`hw/can/com` headers have no closure-budget row, and `application_ports`,
`telemetry_layout`, `runtime_metrics` have no closure-budget row.

`sync_runner.hpp` names `com::EventConsumerSet<max_consumers>` in its
`wait_set()` signatures, but `com/pubsub/node.hpp` does not declare that
template. Add the module-local forward declaration
`template <std::size_t MaxConsumers> class EventConsumerSet;` to
`include/nexigen/com/pubsub/node.hpp` (with its Doxygen note). That header is
already included by all three synchro declaration surfaces; adding the
forward declaration costs no include and no closure, keeps the owning module's
namespace rule satisfied, and avoids including the heavy
`com/event/event_consumer_set.hpp` (forbidden in the synchro declaration
surface probe).

Because the headers above grow, update the six dependent closure-budget rows in
`cmake/header-closure-budget.tsv` to the measured values:
`app/detail/application_impl.hpp` 39, `app/detail/application_impl_definitions.hpp`
102, `app/detail/application_impl_state.hpp` 55,
`synchro/detail/sync_generator_impl.hpp` 88,
`synchro/detail/sync_consumer_impl.hpp` 77, and
`synchro/detail/sync_runner_impl.hpp` 86. Update each row's note to record the
measurement; no new row and no public facade budget change. Update
`quality/build-budget.tsv` `header_closure_over_50` from 2 to 4 with
`0075-shrink-module-namespace-exceptions.md` as its ADR cell; that ADR must
mention `header_closure_over_50` so the gate accepts the ADR-backed ceiling
change.

### D2. Keep 11 deliberate exceptions

Retain these rows byte-identically (same reasons):

- `app/application.hpp` `nexigen::com` (1) — full com headers would exceed
  closure 50;
- `app/app_settings.hpp` `nexigen::tracing` (1) — ADR 0036 opaque storage
  deliberately keeps the tracing settings tree out of the aggregate;
- `app/telemetry_core.hpp` `nexigen::chrono`, `logging`, `metrics`, `tracing`
  (4) — declaration surface closure budget 15 (current 7); the settings/
  client headers would exceed it;
- `app/telemetry_identity.hpp` `nexigen::logging`, `metrics`, `tracing` (3) —
  shared policy forward declarations; including logger/sink/tracer headers
  would add heavy closures (e.g. console logger closure 45);
- `core/serialization_mandate.hpp` `nexigen` (1) — generic `nexigen::to_string`
  relies on enclosing-namespace ordinary lookup;
- `metrics/metric_provider.hpp` `nexigen::runtime` (1) — including
  `runtime/thread_management.hpp` would make closure 21 against budget 20.

Do not add new rows; `check_module_namespace.py` remains unchanged and must
report `ok (11 exception(s))`.

### D3. ADR 0075 and documentation

Add `docs/adr/0075-shrink-module-namespace-exceptions.md` (Accepted,
2026-12-21) recording: baseline 25 rows and zero mechanical layering baseline;
the 14 removed rows/includes, the `com/pubsub/node.hpp` `EventConsumerSet`
forward declaration, and closure impact (including the six dependent
closure-budget updates and the ADR-backed `header_closure_over_50` 2 → 4
build-budget update); the 11 retained rows with
reasons; rejected alternatives (new `fwd.hpp` headers would raise
`public_headers` 567 / `header_ratio` 1.422 ceilings; moving types to
`contracts` would change API/ABI; including settings trees would undo ADR
0036 opacity; force-zero by changing the generic `to_string` contract);
consequences and verification. Update the Refinement log in
`docs/agents/architecture-rules.md` and the module-namespace section in
`docs/agents/quality-gates.md` (25 → 11 rows, remaining categories); add an
Unreleased `shrink-module-namespace-exceptions` section to `CHANGELOG.md`.
No spec delta: the existing `quality/module-layering` requirement already
describes the shrink-only exception mechanism; `.openspec.yaml` sets
`skip_specs: true`.

### D4. Verification and archive

- `openspec validate shrink-module-namespace-exceptions --strict`;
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
  `scripts/run-quality-gates.sh`; `report_test_cycle.py --self-test`.
- Configure/build and run affected compile-surface/header probes and suites
  in COM and COM-free trees (`app` compile-surface probes, `synchro` probes,
  `hw` CAN tests, canopen observability, packaging/install surface); run
  canonical coverage tiers sequentially with `-j 64` and full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; all pass, existing named
  skips only; no floor/exclusion/budget changes.
- Archive: `graphify update .`, archive, `--write` twice clean, verify facts:
  modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 526, scenarios 4 356 unchanged; ADRs
  73 → 74, archived changes 357 → 358. Run `--check-change-facts` on the new
  archive and all 26 predecessor archives with `expected-facts.tsv`; append
  `adrs: 74` / `archived_changes: 358` corrections to their `amendment.md`
  files (exact references where missing) in the same commit; verify
  `scripts/run-quality-gates.sh` green, `openspec list` empty and `git status`
  clean after commit.
