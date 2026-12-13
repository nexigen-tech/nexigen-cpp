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
  - `logging/file_logger.hpp` includes `logging/concepts/logger_concept.hpp`, which its base
    class already provides.
- **Group B — structural (16 → 12).** Four more cuts need a storage decision:
  - `hw/can/com/can_receiver.hpp` and `can_transmitter.hpp` hold
    `std::optional<com::EventProducer<T>>` **by value**; the producer becomes an opaque member
    (`unique_ptr` with an out-of-line destructor), so the header needs only a forward
    declaration of the template.
  - `logging/iceoryx2_logger.hpp` **inherits** `detail::LoggerCore<...>`, which forces the full
    logger header into every consumer; the logger switches to composition.
  - `app/app_settings.hpp` holds `tracing::Settings` by value; that member becomes an opaque
    `tracing()` accessor backed by a pointer, so the aggregate header no longer pulls the
    tracing settings tree.

The second group changes the shape of `Settings`, which the `app/settings` spec describes
member by member — hence a spec delta. Everything else is header hygiene with no behaviour
change.

## What Changes

- Group A: the four include eliminations above, each verified by the closure count and the
  module's own suite.
- Group B:
  - the two CAN adapters hold their producers through an opaque member;
  - `Iceoryx2Logger` composes a `LoggerCore` instead of deriving from it, keeping its public
    methods and diagnostics;
  - `app::Settings` exposes `tracing` through `const tracing::Settings& tracing() const`,
    keeping `logging`, `metrics`, `chrono`, `supervision` and `background_cpus` as members; the
    aggregate loading and serialization keep their behaviour, with the tracing serialization
    compiled where the type is complete.
- A MODIFIED `app/settings` requirement that states the accessor and keeps the aggregation,
  worst-status and serialization semantics.
- Lower `header_closure_over_50` to the measured value (12) and keep the dated target.

Not in this change: the policies (5 headers), `telemetry_core`, the `synchro` chain,
`can_client`, `virtual_can_driver` and `application_events` — they remain above 50 by design of
this scope (see `design.md` D4 for why the target is 12, not lower).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `app/settings`: "App settings aggregate every subsystem" changes the `tracing` member into an
  accessor over opaque storage; the aggregate contents, the loading delegation, the worst-status
  rule and serialization are unchanged.

## Impact

- **Performance / latency / memory:** cold-path only. The CAN adapters already allocate during
  setup; the opaque producer adds one allocation per channel. The logger composition adds one
  pointer indirection on the producer path — the allocation-trap and latency gates measure it,
  and the design states the fallback (narrow the logger base instead) if it shows.
- **Compile time:** four headers leave the wide set mechanically, four more structurally; the
  `app` and `logging` clusters are among the most included in the tree.
- **Observability:** none.
- **APIs:** `settings.tracing` becomes `settings.tracing()`; `Iceoryx2Logger` keeps its methods;
  the CAN adapters keep their signatures. No release exists, so no compatibility shim is added;
  the change record and the ADR list the source change.
- **Code:** `app/{telemetry_layout,command_line,app_settings}.hpp`, `app/app_settings.cpp` (new
  or extended), `metrics/metrics_settings.hpp`, `logging/{file_logger,iceoryx2_logger}.hpp`,
  `hw/can/com/{can_receiver,can_transmitter}.hpp` and their units,
  `quality/build-budget.tsv`, `openspec/specs/app/settings/spec.md`.
- **Docs:** ADR (next free number), `CHANGELOG.md`, `docs/agents/architecture-rules.md`
  (a settings aggregate may expose a subsystem through an accessor over opaque storage),
  GLOSSARY if the settings description changes.

## Measured effect (expected, to be replaced by the measurement)

- Group A: 22 → 16 wide headers.
- Group B: 16 → **12**, meeting the target; the four structural edits each drop one header
  below 50 (`can_receiver` 55→47, `can_transmitter` 53→39, `iceoryx2_logger` 64→44,
  `app_settings` 81→49 by simulation).
