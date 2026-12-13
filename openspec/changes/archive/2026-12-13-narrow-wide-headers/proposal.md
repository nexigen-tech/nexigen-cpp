# Proposal

## Why

`header_closure_over_50` is the last unmet dated target: **22 public headers** carry a
transitive project include closure above 50, against a target of **12** by 2027-06-30. Measured
on 2026-12-13, the top of the list is `app/policies/iceoryx2_policy` (141),
`app/policies/policies` (130), `app/telemetry_core` (125), the other three policies (104–119),
`exec/instance/instance_lifecycle` (108) and the `synchro` chain (91–102).

A graph simulation over candidate include eliminations shows the target needs **two groups**:

- **Group A — mechanical (22 → 16).** Four includes can be dropped without changing an API:
  - `app/telemetry_layout.hpp` and `app/command_line.hpp` include `app/app_settings.hpp` only
    for `Settings&` parameters; a forward declaration suffices.
  - `metrics/metrics_settings.hpp` includes `metrics/metric_provider.hpp`, but the type it
    needs (`MetricProviderConfig`) already lives in its own header.
  - `logging/file_logger.hpp` includes `logging/concepts/logger_concept.hpp` only for its
    header-level `static_assert`; dropping it moves that pin to the logging suite, where
    `tests/logging/null_logger_test.cpp` already asserts two instantiations. The measured
    correction is recorded in ADR 0036.
- **Group B — structural (16 → 12 by simulation; 13 measured).** Four more cuts need a storage
  decision:
  - `hw/can/com/can_receiver.hpp` and `can_transmitter.hpp` hold producer pointers; the
    producer header becomes a forward declaration.
  - `logging/iceoryx2_logger.hpp` **inherits** `detail::LoggerCore<...>`; the simulation removes
    that edge, but composition cannot do it for a header-only class template (the complete core
    type is needed for every instantiation, and type erasure would dispatch on the producer hot
    path). The logger cut is deferred to a redesign programme and recorded in the ADR.
  - `app/app_settings.hpp` holds `tracing::Settings` by value; that member becomes an opaque
    `tracing()` accessor backed by a pointer, so the aggregate header no longer pulls the
    tracing settings tree.

The measured outcome is **13** wide headers: group A 22 → 16, the CAN pair 16 → 14, the settings
accessor 14 → 13. The dated target is re-scoped to the achieved value, and the logger is the one
deferred cut (see `design.md` D3 and the ADR).

The second group changes the shape of `Settings`, which the `app/settings` spec describes
member by member — hence a spec delta. Everything else is header hygiene with no behaviour
change.

## What Changes

- Group A: the four include eliminations above, each verified by the closure count and the
  module's own suite.
- Group B:
  - the two CAN adapters drop the producer header and forward-declare the constrained
    `EventProducer` template;
  - `app::Settings` exposes `tracing` through `const tracing::Settings& tracing() const` over
    `shared_ptr<const tracing::Settings>`, with `set_tracing()` publishing a merged value;
    `logging`, `metrics`, `chrono`, `supervision` and `background_cpus` stay members. The
    aggregate loading and serialization keep their behaviour, with the tracing serialization
    compiled where the type is complete;
  - `Iceoryx2Logger` keeps inheritance: the composition the simulation assumed is not
    implementable for a header-only class template, so the cut is deferred and recorded.
- A MODIFIED `app/settings` requirement that states the accessor and keeps the aggregation,
  worst-status and serialization semantics.
- Lower `header_closure_over_50` to the measured value (13) and set its target to the same
  value.

Not in this change: the logger core redesign (`iceoryx2_logger` stays wide), the policies
(5 headers), `telemetry_core`, the `synchro` chain, `can_client`, `virtual_can_driver` and
`application_events` — they remain above 50 by design of this scope (see `design.md` D3/D5
for why the target is 13).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `app/settings`: "App settings aggregate every subsystem" changes the `tracing` member into an
  accessor over opaque storage; the aggregate contents, the loading delegation, the worst-status
  rule and serialization are unchanged.

## Impact

- **Performance / latency / memory:** cold-path only. The CAN adapters keep pointer members, so
  the change adds no allocation; the settings accessor publishes one shared immutable tracing
  value on load/setup. No producer path changed, so the allocation-trap and latency gates are
  expected to hold (task 4.2 measures them).
- **Compile time:** four headers leave the wide set mechanically, three more structurally; the
  `app` cluster is among the most included in the tree.
- **Observability:** none.
- **APIs:** `settings.tracing` becomes `settings.tracing()` with `set_tracing()` for the
  loading/rewrite sites; `Iceoryx2Logger` is unchanged; the CAN adapters keep their signatures.
  No release exists.
- **Code:** `app/{telemetry_layout,command_line,app_settings}.hpp`, `app/app_settings.cpp` (new
  or extended), `metrics/metrics_settings.hpp`, `logging/{file_logger,iceoryx2_logger}.hpp`,
  `hw/can/com/{can_receiver,can_transmitter}.hpp` and their units,
  `quality/build-budget.tsv`, `openspec/specs/app/settings/spec.md`.
- **Docs:** ADR (next free number), `CHANGELOG.md`, `docs/agents/architecture-rules.md`
  (a settings aggregate may expose a subsystem through an accessor over opaque storage),
  GLOSSARY if the settings description changes.

## Measured effect

Measured 2026-12-13 with the shared closure walk (closure = transitive project headers):

- Group A: 22 → 16 wide headers; `command_line` 102→10, `telemetry_layout` 101→6,
  `metrics_settings` 60→35, `file_logger` 52→50.
- Group B: 16 → **13**; `can_receiver` 55→48, `can_transmitter` 53→40, `app_settings` 82→47.
  The logger edge (`iceoryx2_logger` 64→44 in the simulation) is not removable for a
  header-only class template; the header stays at 64 and the cut is deferred (D3).
- The remaining 13 headers are the five policies, `telemetry_core`, the three `synchro` headers,
  `can_client`, `virtual_can_driver` and `application_events`.
