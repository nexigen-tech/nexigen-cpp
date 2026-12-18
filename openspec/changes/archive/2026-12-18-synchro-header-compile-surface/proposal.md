# Proposal

## Why

After `metrics-meter-compile-surface` and the archived `hub-http-server-decompose`, the
remaining public compile-cost tail is concentrated in `synchro`:

| Public header | Project closure | Main contributors |
|---|---:|---|
| `synchro/sync_generator.hpp` | **102** | `com` 37, `metrics` 29, `synchro` 14, `core` 10, `logging` 7 |
| `synchro/sync_runner.hpp` | **98** | `com` 38, `metrics` 29, `synchro` 13, `core` 10, `logging` 7 |
| `synchro/sync_consumer.hpp` | **91** | `com` 32, `metrics` 29, `synchro` 12, `core` 10, `logging` 7 |

These are three of the six public headers counted by
`header_closure_over_50` (`6`, target/ceiling `6`). The other three are
`logging/iceoryx2_logger.hpp` (64), `hw/can/com/virtual_can_driver.hpp` (60) and
`app/application_events.hpp` (55); this change targets the `synchro` triple only and leaves
the other three for later context-specific work.

Root causes are structural and match the declaration-surface pattern already applied to
`app`, `TelemetryCore`, policies and `metrics`:

- **`sync_generator.hpp` (692 lines)** defines the complete `SyncGenerator<Logger>` template
  inline: state (`com::EventProducer<SyncPayload>`, `std::optional<com::SchemaAnnouncer>`,
  `std::optional<SyncSchedule>`, `runtime::WorkerThread<Body>`, `SyncMetrics` with concrete
  `Counter`/`ExplicitBucketHistogram`/`Gauge` pointers, `Logger*`, `metrics::Meter*`), every
  lifecycle/worker/publication/metrics helper and all eventfd/poll includes. Every consumer
  parses `com` event transport, concrete `metrics` instrument headers via
  `metrics/detail/meter_impl.hpp`, runtime worker, schema descriptors and fault hooks just to
  declare/hold a generator pointer.
- **`sync_consumer.hpp` (724 lines)** defines the complete `SyncConsumer<Logger>` template
  inline: `com::EventConsumer<SyncPayload>` endpoint, handlers, tracker, watchdog, latency
  metrics and logger hooks; it includes the full event transport/node/consumer headers,
  `logging/null_logger.hpp`, concrete metrics instruments and `metrics/detail/meter_impl.hpp`.
- **`sync_runner.hpp` (216 lines)** defines the complete `SyncRunner<Logger>` template inline
  and includes `sync_consumer.hpp`, `com/event/event_consumer_set.hpp`,
  `com/pubsub/node.hpp`, `logging`, `metrics/meter.hpp` and raw clock headers.

`synchro` is a COM-gated module (`NEXIGEN_ENABLE_COM=ON`), so any definitions support extracted
from it is COM-only and fits the registry introduced by `definitions-support-registry`
(ADR 0051): three new `com_only` rows (currently nine deployment-support rows: three `both`,
six `com_only`). Adding them changes total detail headers from 50 to 53 (total 617 → 620) and
support rows from 9 to 12 (three `both`, nine `com_only`), while public headers remain 567.

Note: `hub-http-server-decompose` is archived at `0b4fe9d` (`docs/adr/0052-hub-http-server-decompose.md`);
`HEAD` is `0b4fe9d`, the working tree contains only this untracked change directory, and all
expected facts below are relative to that post-hub baseline (`requirements 1506`, `scenarios 4295`,
`adrs 51`, `archived_changes 319`, `source_cpp 249`, headers `617 = 567 + 50`).

## What Changes

- **`synchro/sync_generator.hpp` becomes a declaration surface.** Keep
  `SyncGenerator<Logger>` public API/signatures/default `Logger` template parameter and
  formatter; replace inline state/template bodies with an opaque implementation handle/state
  declared in `synchro/detail/sync_generator_impl.hpp`; include only lightweight public
  config/error/state/stats/logging-concept types needed by declarations (forward-declare
  `com::Node`/`metrics::Meter` if needed with a justified module-namespace exception row)
  instead of event transport, metrics instrument/meter_impl, runtime worker/schema/poll/eventfd
  headers. Move `create`, lifecycle, worker, publication, metrics and diagnostic template
  definitions verbatim into the installed COM-only definitions support.
- **`synchro/sync_consumer.hpp` becomes a declaration surface.** Keep
  `SyncConsumer<Logger>` inheriting `com::IEventConsumer` with all override/public method
  signatures, `Handler`, `NEXIGEN_SYNCHRO_TESTING` hook and formatter; move state
  (endpoint, handlers, tracker, latency/watchdog, metrics, logger) and template definitions
  verbatim into `synchro/detail/sync_consumer_impl.hpp`; include only light
  `com/event/i_event_consumer.hpp`/error/loss info and sync config/context/error/state/stats
  declarations in the public header, not event channel/consumer/node, concrete metrics
  instruments/`meter_impl.hpp`, logger implementation or clock/fault headers.
- **`synchro/sync_runner.hpp` becomes a declaration surface.** Keep public API
  (`create`, `run_once`, `run`, `wake_up`, `consumer`, `wait_set`, `stats`, `to_string`,
  formatter, `max_consumers`); move definitions and `EventConsumerSet`/node/wait-outcome/
  consumer implementation dependencies into `synchro/detail/sync_runner_impl.hpp` (or keep
  only lightweight declarations in the header and include the implementation support); target
  closure ≤ 50 each for all three public headers and remove all three from
  `header_closure_over_50` (6 → 3).
- **Definitions support and packaging.** Add the three installed COM-only support headers to
  `cmake/definitions-support.tsv` (owner `synchro`, ADR 0053), `src/synchro/CMakeLists.txt`
  private sources, and via the existing `DefinitionsSupport.cmake` install path; update
  `tests/quality/definitions_support_test.py` expected registry (12 rows: 3 `both`, 9
  `com_only`), packaging smoke/install-surface expectations automatically via registry,
  packaging spec delta (12 support headers; COM-free keeps 3 `both`), docs/architecture-rules/
  quality-gates support counts and comments. Update all in-tree users (`tests/synchro/*` and any
  example/tool consumer) that instantiate/use the classes to include the needed support
  header(s); add COM-gated compile-surface probes under `tests/synchro/compile_surface/`:
  declaration-only TU compiles/links without support, support TU compiles/links instantiations,
  and missing-support negative link fails (`WILL_FAIL TRUE`, `RESOURCE_LOCK
  "nexigen-build-tree"`). Register in `tests/CMakeLists.txt` and update
  `quality/traceability.tsv` synchro rows/notes.
- **Budgets/measurements/docs.** Add closure-budget rows in
  `cmake/header-closure-budget.tsv` for `synchro/sync_generator.hpp`,
  `sync_consumer.hpp`, `sync_runner.hpp` (≤50 each, measured after prototype) and their three
  support headers (measured budgets); add the three heavy public headers to
  `cmake/header-cost-sample.txt` (sample count 32 → 35; update quality-gates prose), re-measure
  `quality/header-cost.tsv` on a release build (`--runs 3`) and record before/after
  closure/median/p95 in ADR 0053. No new `.cpp` files are required
  (`source_cpp` stays 249), so `quality/build-budget.tsv` `header_ratio` stays 1.477; update
  both configure fixtures' `nexigen_synchro SOURCES` rows for the private support headers and
  verify `nexigen_configure_equivalence`. Add ADR 0053, sync `synchro/generator`,
  `synchro/consumer` and `packaging` specs via deltas, update `docs/architecture.md`/
  `docs/agents/architecture-rules.md`/`quality-gates.md`, `CHANGELOG.md`.
- **Verify and archive.** Run targeted synchro tests (including allocation/latency/logging/
  integration suites and new probes), packaging smoke COM/COM-free (12/3 support headers) and
  install-surface, both coverage tiers (`scripts/validate.sh --tier coverage` and
  `--tier coverage-com --j 64`, keeping `coverage.module synchro 95.0` floor and hub floor),
  full sequential eight-cell matrix `scripts/run-test-matrix.sh -j 64`, and all static/OpenSpec
  gates. Expected facts after synchro archive relative to post-hub baseline:
  `requirements 1506 -> 1508` (+2), `scenarios 4295 -> 4301` (+6), `adrs 51 -> 52`,
  `archived_changes 319 -> 320`, `headers_total 617 -> 620`, `headers_detail 50 -> 53`;
  `headers_public 567`, `source_cpp 249`, modules/edges/targets and capabilities stay
  unchanged.

## Capabilities

### Modified Capabilities

- `synchro/generator`: `sync_generator.hpp` is a budgeted declaration surface (closure ≤ 50)
  with COM-only installed `synchro/detail/sync_generator_impl.hpp` definitions support;
  creation/lifecycle/worker/metrics behavior, diagnostics and hot-path contracts stay
  unchanged; omitting the support header fails diagnosably.
- `synchro/consumer`: `sync_consumer.hpp` and `sync_runner.hpp` are budgeted declaration
  surfaces (closure ≤ 50 each) with COM-only installed
  `synchro/detail/sync_consumer_impl.hpp` and `sync_runner_impl.hpp` definitions support;
  consumer/runner APIs, diagnostics, watchdog/latency/dispatch behavior and hot-path contracts
  stay unchanged; omitting support fails diagnosably.
- `packaging`: the installed definitions-support set grows from nine to twelve rows in
  `cmake/definitions-support.tsv` — three `both` in COM-free and all twelve in COM; no public
  header or other detail file is installed.

## Impact

- **Files:** `include/nexigen/synchro/{sync_generator.hpp,sync_consumer.hpp,sync_runner.hpp}`,
  new `include/nexigen/synchro/detail/{sync_generator_impl.hpp,sync_consumer_impl.hpp,
  sync_runner_impl.hpp}`, `src/synchro/CMakeLists.txt`, `cmake/definitions-support.tsv`,
  `cmake/header-closure-budget.tsv`, `cmake/header-cost-sample.txt`,
  `cmake/module-namespace-exceptions.tsv` (if forward declarations need rows),
  `tests/synchro/*` and new `tests/synchro/compile_surface/*`, `tests/CMakeLists.txt`,
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`,
  `tests/quality/definitions_support_test.py`, `tests/packaging/public_headers/CMakeLists.txt`
  comment, `quality/header-cost.tsv`, `quality/traceability.tsv`,
  `docs/adr/0053-synchro-header-compile-surface.md`, `docs/architecture.md`,
  `docs/agents/{architecture-rules.md,quality-gates.md}`,
  `openspec/specs/{synchro/generator,synchro/consumer,packaging}/spec.md` (via archive),
  `CHANGELOG.md`, generated facts regions; no new public headers, no new `.cpp` sources.
- **Gates:** `nexigen_synchro_tests` + new compile-surface probes, packaging smoke COM/COM-free,
  `nexigen_install_surface_test`, `nexigen_configure_equivalence`,
  `check_definitions_support.py`, `check_header_closure`, `check_build_budget`,
  `check_public_surface` (567), `check_layering`/`check_link_graph` (19/68/32),
  `check_json_free`, `check_rtti_policy`, `scripts/run-quality-gates.sh`, coverage tiers
  (`synchro` ≥ 95.0), full eight-cell matrix, `openspec validate
  synchro-header-compile-surface --strict`.
- **Performance / latency / memory:** no runtime protocol, lifecycle, latency, allocation or
  behavior change; `synchro` work remains cold-path telemetry/control (producer timer worker
  loop/hot publication unchanged except definitions moved verbatim to support header(s)).
  Object creation may gain one cold-path opaque-state allocation if pimpl state is allocated
  outside the existing heap object; preserve zero allocations on phase publication, consumer
  event dispatch and runner loop, verify existing allocation-trap tests and record any
  creation allocation change in ADR 0053 (target: no hot-path allocation, no latency/coverage
  regression). Compile-time target: public closures ≤ 50 each from 102/98/91 (expected ≤35–45
  after prototype), `header_closure_over_50` 6 → 3, support headers budgeted at measured
  closure, no sampled-header regression beyond run drift.
- **Risk:** template API/defaults/formatter visibility with split definitions can break
  logger template instantiation or declaration-only TUs; pimpl/opaque state must preserve
  object lifetime, allocation-free hot paths, `NEXIGEN_SYNCHRO_TESTING` loss injection, worker
  join order and consumer/runner event semantics. Update all in-tree users and add positive/
  negative probes, keep all existing synchro/COM tests and coverage/matrix green; if a closure
  or cost target is blocked by a necessary public type, record the measured floor in ADR 0053
  rather than hiding includes or weakening tests/thresholds. Baseline is the post-hub archive
  (`0b4fe9d`), so facts/configure fixtures are coherent at apply start.
