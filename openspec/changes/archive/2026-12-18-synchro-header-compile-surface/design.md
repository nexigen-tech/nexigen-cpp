# Design

## Context

See `proposal.md` — Why. Facts at the start of this change (2026-12-18):

- **Workspace baseline:** `HEAD` is `0b4fe9d` (`refactor(hub): decompose HTTP server into
  routing/SSE/transport seams`); `hub-http-server-decompose` is archived as
  `2026-12-18-hub-http-server-decompose` with `docs/adr/0052-hub-http-server-decompose.md`.
  The working tree contains only this untracked change directory (`openspec/changes/
  synchro-header-compile-surface`), and facts match the post-hub baseline used for this
  change: `requirements 1506`, `scenarios 4295`, `adrs 51`, `archived_changes 319`,
  `source_cpp 249`, headers `617` (`567` public + `50` detail), `capabilities 196`,
  `modules 19`.
- Current `synchro` public headers and closures (measured via `cmake/header_graph.py`):
  `synchro/sync_generator.hpp` **102** (`com` 37, `metrics` 29, `synchro` 14, `core` 10,
  `logging` 7, `runtime` 3, `chrono` 1, `wire` 1), `synchro/sync_runner.hpp` **98**
  (`com` 38, `metrics` 29, `synchro` 13, `core` 10, `logging` 7, `chrono` 1),
  `synchro/sync_consumer.hpp` **91** (`com` 32, `metrics` 29, `synchro` 12, `core` 10,
  `logging` 7, `chrono` 1). Other synchro headers are small:
  `synchro/sync_config.hpp` 14, `sync_consumer_config.hpp` 11,
  `sync_channel_config.hpp` 9, `sync_error.hpp` 6, `sync_clock.hpp` 8, `sync_tracker.hpp` 9,
  `sync_payload.hpp` 3, `sync_payload_schema.hpp` 6, `sync_context.hpp` 0,
  `sync_state.hpp`/`sync_consumer_state.hpp` 1 each, stats 0, `sync_faults.hpp` 0.
  Relevant com/logging/metrics closures: `com/event/i_event_consumer.hpp` 9,
  `com/pubsub/error.hpp` 2, `com/pubsub/loss_info.hpp` 3, `com/pubsub/wait_outcome.hpp` 1,
  `com/event/event_consumer_set.hpp` 19, `com/pubsub/node.hpp` 4,
  `logging/concepts/logger_concept.hpp` 7, `logging/null_logger.hpp` 12,
  `metrics/meter.hpp` 11, `metrics/detail/meter_impl.hpp` 35.
- `sync_generator.hpp` 692 lines: inline `SyncGenerator<Logger>` template with `SyncMetrics`
  raw pointers (`Counter`/`ExplicitBucketHistogram`/`Gauge`), `create`, `start/_at/stop`,
  `state/stats/proc_stats/to_string`, `register_metrics` calling `Meter::create_*`,
  `worker_` (`runtime::WorkerThread<Body>`), producer, `SchemaAnnouncer`, `SyncSchedule`,
  eventfd/poll/clock/fault helpers, nested `StatsStorage`/atomics/destructor and formatter;
  includes all `com/event`/`com/pubsub`/`com/schema`, `runtime/worker_thread.hpp`,
  `metrics/{concurrency_policy,counter,explicit_histogram,gauge,detail/meter_impl}.hpp`,
  `logging/null_logger.hpp` and synchro implementation headers.
- `sync_consumer.hpp` 724 lines: inline `SyncConsumer<Logger> final : com::IEventConsumer`
  with `Handler` callback, `SyncMetrics` (4 counters/2 histograms/gauge), `create`, `drain`,
  `consume_activation`, listener/attachment/received overrides, handler registration,
  watchdog/loss/event handling/dispatch, state/stat/counters, `Logger*`, `metrics::Meter*`,
  endpoint/tracker/handlers, formatter; includes com event/channel/consumer/node/service-name,
  logging, concrete metrics instruments plus `metrics/detail/meter_impl.hpp`, synchro clock/
  payload/tracker/config headers.
- `sync_runner.hpp` 216 lines: inline `SyncRunner<Logger>` template with `create`, `run_once`,
  `run`, `wake_up`, `consumer`, `wait_set`, `stats`, `to_string`, formatter, unique_ptr
  consumer/wait_set/Logger*; includes `sync_consumer.hpp`, `com/event/event_consumer_set.hpp`,
  `com/pubsub/{node,wait_outcome}.hpp`, logging concepts/null logger, `metrics/meter.hpp`,
  synchro clock/config/stats/error.
- Existing `synchro` support: `src/synchro/{endpoint_stats.cpp,protocol_types.cpp,schedule.cpp,
  vocabulary_json.cpp}` (617 lines total) compile config/vocab/stats; no support headers or
  declaration surfaces; `src/synchro/CMakeLists.txt` globs `src/synchro/*.cpp`, owns 23 public
  headers (`FILE_SET HEADERS`) and links COM-gated `nexigen_com nexigen_chrono
  nexigen_logging nexigen_metrics nexigen_core nexigen_runtime nexigen_wire PRIVATE
  Threads::Threads`; `tests/synchro/*` instantiate the templates directly (generator_test,
  consumer_test, runner_test, integration_test; support includes
  `metrics/detail/meter_impl.hpp`); `nexigen_synchro_tests` is a single COM-gated test target
  with `NEXIGEN_SYNCHRO_TESTING`; `coverage.module synchro 95.0 95.0` ratchet.
- `header_closure_over_50` = 6: the three synchro headers above plus
  `logging/iceoryx2_logger.hpp` 64, `hw/can/com/virtual_can_driver.hpp` 60,
  `app/application_events.hpp` 55. `header-cost` sample currently 32 headers (3 synchro
  headers not in sample; docs quality-gates says 32). `quality/build-budget.tsv` after hub
  has `header_ratio 1.477` (567/384; adding no new `.cpp` keeps it unchanged).
- `definitions-support-registry` (ADR 0051) is in HEAD: `cmake/definitions-support.tsv` has
  nine rows (3 `both`, 6 `com_only`), `cmake/DefinitionsSupport.cmake` installs them,
  `cmake/check_definitions_support.py` validates rows, `tests/quality/definitions_support_test.py`
  hardcodes the expected 9-row mapping (3 `both`/6 `com_only`), packaging smoke/install tests
  read the registry dynamically. `synchro` headers are only built when `NEXIGEN_ENABLE_COM=ON`,
  so its definitions support must be `com_only`.
- `openspec/specs/synchro/generator/spec.md` and `synchro/consumer/spec.md` define behavior
  but have no compile-surface requirements; `synchro/protocol/spec.md` covers payload/config/
  schedule/errors; `packaging/spec.md` currently names nine support rows (3 both, 6 com_only).

## Goals / Non-Goals

**Goals:**

- Make `synchro/sync_generator.hpp`, `synchro/sync_consumer.hpp` and
  `synchro/sync_runner.hpp` budgeted declaration surfaces with project-include closures
  ≤ 50 each (from 102/98/91; prototype expected ~30–45), removing all three from
  `header_closure_over_50` (6 → 3).
- Move all concrete template/state/implementation bodies verbatim into three COM-only
  installed definitions-support headers `include/nexigen/synchro/detail/
  sync_generator_impl.hpp`, `sync_consumer_impl.hpp`, `sync_runner_impl.hpp`; public API,
  templates/defaults (`Logger = logging::NullLogger`), formatters, diagnostics/JSON,
  lifecycle, worker/join order, watchdog/latency/logging, `NEXIGEN_SYNCHRO_TESTING` loss
  injection and hot-path allocation/latency contracts stay unchanged. No new public headers;
  support headers added to the registry (9 → 12 rows: 3 `both`, 9 `com_only`), total headers
  617 → 620 (detail 50 → 53), public 567 unchanged; no new `.cpp` (`source_cpp` stays 249).
- Add positive/negative compile-link probes for declaration-only/support/omitted-support,
  update all in-tree synchro test/example consumers, update closure/cost budgets/measurements
  and configure fixtures, add ADR 0053/spec deltas/docs/CHANGELOG, and verify coverage
  (`synchro` ≥ 95.0), full eight-cell matrix and static/OpenSpec gates.

**Non-Goals:**

- No change to sync protocol/payload/grid arithmetic, publication timing/spin/ppoll behavior,
  consumer continuity/tracker/late policy/watchdog/handler dispatch, runner loop/wait-set,
  metrics names/units/counts, logging messages, error taxonomy, signatures/default template
  arguments or public API.
- Do not touch other wide headers (`logging/iceoryx2_logger.hpp`, `hw/can/com/virtual_can_driver.hpp`,
  `app/application_events.hpp`) or other modules; no new module/rank/edge/target/ownership
  change; no new CTest executable (add probes as additional tests/targets under existing COM
  gate is allowed, but keep existing `nexigen_synchro_tests` contract and test names).
- Do not change `quality/build-budget.tsv` thresholds (`header_ratio` stays 1.477 with no new
  cpp), `coverage.module synchro 95.0`, release-bar hard bound, or other gates; do not skimp
  on tests/coverage or use std::shared_ptr moves that add hot-path allocations.
- Do not modify any hub implementation files; `hub-http-server-decompose` is already archived
  at `0b4fe9d`, so its files are part of the baseline and remain untouched by this change.

## Decisions

### D1. `sync_generator.hpp` declaration surface + `detail/sync_generator_impl.hpp`

- Public `include/nexigen/synchro/sync_generator.hpp` keeps:
  - `template <logging::concepts::Logger Logger = logging::NullLogger> class SyncGenerator`
    with deleted copy/move, public method declarations `create`, `start`, `start_at`, `stop`,
    `state`, `stats`, `proc_stats`, `to_string`, destructor declaration and
    `std::formatter<SyncGenerator<Logger>>` calling declared `to_string()`; static member/API
    signatures unchanged;
  - only lightweight includes needed by declarations: `sync_config.hpp`,
    `sync_error.hpp`, `sync_generator_stats.hpp`, `sync_state.hpp`,
    `logging/concepts/logger_concept.hpp`, `logging/null_logger.hpp`, standard `<memory>`/
    `<string>`/`<string_view>`/`<cstdint>` etc; include `metrics/meter.hpp` (closure 11) or
    forward-declare `metrics::Meter` and `com::Node` if that trims without harming
    usability; forward declarations of external-module types need justified rows in
    `cmake/module-namespace-exceptions.tsv` (documented reason) or use lightweight includes.
  - private opaque state: `std::unique_ptr<detail::SyncGeneratorImpl<Logger>> impl_` (or
    equivalent opaque pointer) with `struct detail::SyncGeneratorImpl<Logger>` forward
    declared; destructor/copy/move deleted/declaration only; no producer/worker/schema/
    schedule/metrics/eventfd/poll/clock/fault/logging-medium includes or member state in the
    public header. Formatting/`to_string()` declared, definitions in support.
- New `include/nexigen/synchro/detail/sync_generator_impl.hpp` (COM-only installed
  definitions support, not public API): defines `detail::SyncGeneratorImpl<Logger>` with the
  exact former state (`config_`, `logger_`, `meter_`, `SyncMetrics` including concrete
  metrics pointer types, `com::EventProducer<SyncPayload>`, `SchemaAnnouncer`, optional
  `SyncSchedule`, `StatsStorage`, atomic state, `stop_fd_`, `WorkerThread<Body>` declared
  last) and all former `SyncGenerator` member/template definitions verbatim (`create`,
  destructor/stop/worker, `register_metrics`, start/resolve/publication/overrun/wait/spin/
  eventfd/fault helpers, `to_string`, state/stats accessors, formatter needs). Includes
  concrete com event/transport/schema, runtime worker, metrics instrument/meter_impl,
  logging/null_logger, synchro clock/faults/payload/schema/schedule headers. Preserve
  registration order (config -> metrics -> transport), eventfd creation/cleanup, worker
  start/join/destructor ordering, atomics/memory orders, allocation-free phase publication,
  `Logger*`/`Meter*` lifetime warnings and diagnostics. Creation may allocate the opaque
  state once on the cold path (record exact allocation evidence in ADR 0053); phase
  publication/recording runtime loop must allocate nothing (existing allocation-trap tests).

### D2. `sync_consumer.hpp` declaration surface + `detail/sync_consumer_impl.hpp`

- Public `include/nexigen/synchro/sync_consumer.hpp` keeps:
  - `template <logging::concepts::Logger Logger = logging::NullLogger> class SyncConsumer
    final : public com::IEventConsumer` with `using Handler = std::function<void(const
    SyncContext&)>`, public methods/overrides (`create`, destructor, deleted copy/move,
    `drain`, `consume_activation`, `NEXIGEN_SYNCHRO_TESTING` `inject_loss`, `listener`,
    `attached_to_set`, `set_attached_to_set`, `received`, `on_any_phase`, `on_phase`,
    `on_cycle_start`, `check_sync_loss`, `check_timeout`, `watchdog_deadline_ns`, `stats`,
    `state`, `to_string`, remaining public accessors) and formatter;
  - lightweight includes needed for the base class/signatures: `com/event/
    i_event_consumer.hpp` (closure 9), `com/pubsub/error.hpp` (2),
    `com/pubsub/loss_info.hpp` (3) for test-only injection, `sync_consumer_config.hpp`,
    `sync_context.hpp`, `sync_error.hpp`, `sync_consumer_state.hpp`,
    `sync_consumer_stats.hpp`, logging concepts/null logger and standard headers; forward
    declare `com::Node`/`metrics::Meter` if needed (module-namespace exception rows documented
    if used); no com event channel/consumer/node/service-name, no metrics instrument/
    `meter_impl.hpp`, no clock/fault/tracker implementation includes in the public header;
  - opaque state pointer (`std::unique_ptr<detail::SyncConsumerImpl<Logger>> impl_` or
    equivalent) with forward-declared impl; destructor/methods declarations only; base
    virtual overrides declared.
- New `include/nexigen/synchro/detail/sync_consumer_impl.hpp` (COM-only installed support):
  defines `detail::SyncConsumerImpl<Logger>`/endpoint/handlers/tracker/latency/watchdog/
  metrics/logger state and all former body definitions verbatim (`create`, register_metrics
  with exact names/units/counts/bounds, event/loss callbacks, drain/activation/listener/
  attachment, handler registration/dispatch, check_sync_loss/check_timeout/watchdog deadline,
  state/stats/to_string, `inject_loss` under `NEXIGEN_SYNCHRO_TESTING`) with concrete com
  event/channel/consumer/node, `metrics/detail/meter_impl.hpp` + instruments, logging,
  sync clock/faults/tracker/payload includes. Preserve exact behavior, late/drop/warn logic,
  continuity reconciliation, error mapping, allocation-free dispatch, logger/error text and
  `IEventConsumer` identity.

### D3. `sync_runner.hpp` declaration surface + `detail/sync_runner_impl.hpp`

- Public `include/nexigen/synchro/sync_runner.hpp` keeps `SyncRunner<Logger>` public API
  identical (`max_consumers = 16`, `create`, destructor, deleted copy/move, `run_once`, `run`,
  `wake_up`, `consumer`, `wait_set`, `stats`, `to_string`, formatter); includes only light
  `sync_consumer.hpp` (declaration surface), `sync_consumer_config.hpp`, `sync_error.hpp`,
  `sync_consumer_stats.hpp`, `com/pubsub/wait_outcome.hpp`, logging concepts/null logger and
  standard headers; forward-declares `com::EventConsumerSet`/`com::Node` if required (justified
  module-namespace exception rows); private pimpl/opaque pointer or unique_ptr to incomplete
  support state with destructor/methods defined in new `synchro/detail/sync_runner_impl.hpp`
  (COM-only installed support). Support header includes full consumer impl,
  `com/event/event_consumer_set.hpp`, node/wait-outcome/clock headers and defines
  `create`/run loop/wait/attach/detach/wake methods verbatim, preserving creation/
  attach/detach order, stop callback wake-up, watchdog timeout mapping and diagnostics/latency
  behavior. Prototype confirms public closure ≤ 50; if `sync_runner.hpp` light includes meet
  ≤ 50 without pimpl state changes, still keep template bodies in support header for
  declaration consistency and budget.

### D4. Registry/packaging/tests/budgets/docs

- Add three rows to `cmake/definitions-support.tsv` with `com_only`, owner `synchro`, ADR
  `0053`, concise reasons for `sync_generator_impl.hpp`, `sync_consumer_impl.hpp`,
  `sync_runner_impl.hpp`; list them as private sources in `src/synchro/CMakeLists.txt`
  (target `nexigen_synchro` owns 23 public FILE_SET headers + 3 private support headers; no
  new target/public header); root install handled by `nexigen_install_definitions_support()`
  from DefinitionsSupport.cmake. Update `tests/quality/definitions_support_test.py` committed
  expectation to exactly 12 rows (3 `both`, 9 `com_only`, new `synchro` rows) and update its
  CLI count/category assertions; packaging smoke and install-surface read the registry
  automatically (COM-free sees 3 `both`; COM sees 12). Update `packaging` spec delta
  (requirement/scenarios say registry authority and twelve rows now: 3 `both`, 9 `com_only`;
  no other detail), `docs/agents/architecture-rules.md` rule 3.6/7.2 + refinement log,
  `docs/agents/quality-gates.md` support counts/notes, `tests/packaging/public_headers/
  CMakeLists.txt` comment; docs `docs/architecture.md` synchro section note declaration/
  support surfaces. No new public headers; total headers 617 → 620 (detail 50 → 53).
- Update in-tree users: `tests/synchro/generator_test.cpp`, `consumer_test.cpp`,
  `runner_test.cpp`, `integration_test.cpp` (and `synchro_test_support.hpp` if helper requires
  complete templates) include the relevant support header(s); any examples/tools that
  include/instantiate these classes (check via grep) updated. Add `tests/synchro/compile_surface/`
  probes (declaration-only TU includes public headers and compiles/links without support;
  support probe includes support headers and compiles/links template instantiations/uses;
  negative link probe calls a class method without support header and fails build) registered
  in `tests/CMakeLists.txt` under the existing `if(NEXIGEN_ENABLE_COM)` block with labels
  `synchro;compile-surface` / `synchro;negative`, `TIMEOUT`, negative `WILL_FAIL TRUE` +
  `RESOURCE_LOCK "nexigen-build-tree"` (same pattern as metrics probes). Update
  `quality/traceability.tsv` synchro test rows/notes with new probe identifiers if registered
  (keep `nexigen_synchro_tests` binding).
- Budgets/measurements: prototype closures/median/p95 (release flags, 3 runs) for
  `sync_generator.hpp` (102 current), `sync_consumer.hpp` (91), `sync_runner.hpp` (98),
  prototype support headers; add rows to `cmake/header-closure-budget.tsv` (public ≤ 50 each
  target; support headers set to measured budgets to prevent regrowth; existing budgets
  unchanged and all pass). Add the three heavy public headers to `cmake/header-cost-sample.txt`
  (sample count 32 → 35; update `docs/agents/quality-gates.md` fixed-sample count), re-measure
  `quality/header-cost.tsv` with `cmake/measure_header_cost.py` on a release build (`--runs
  3`), record before/after closure/median/p95 and other-sample drift in ADR 0053. No new
  `.cpp` files are expected (`source_cpp` stays 249); `quality/build-budget.tsv` remains
  `header_ratio 1.477` (verify `check_build_budget`; if a genuine ratio change appears, follow
  ADR 0049 shrink-only rules and record in ADR 0053). `src/synchro/CMakeLists.txt` private
  source additions change `nexigen_synchro SOURCES` in both configure fixtures; regenerate
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` and verify
  `nexigen_configure_equivalence` both modes. If public forward declarations require new
  `cmake/module-namespace-exceptions.tsv` rows, add dated reason rows and record them in ADR
  0053.
- ADR `docs/adr/0053-synchro-header-compile-surface.md` records baseline/prototype/measured
  closure/median/p95 table, support-header/public-API rules, COM-only registry impact, tests/
  probes, allocation/latency evidence, any missed target honestly; update `CHANGELOG.md`.
  Spec deltas: ADD requirement in `synchro/generator` (3 scenarios), ADD requirement in
  `synchro/consumer` (3 scenarios), MODIFY packaging requirement/scenarios for twelve support
  rows.
- Expected facts after archive relative to post-hub baseline (`1506/4295/51/319/249`,
  headers 617/567/50): `requirements 1506 -> 1508`, `scenarios 4295 -> 4301`, `adrs 51 -> 52`,
  `archived_changes 319 -> 320`, `headers_total 617 -> 620`, `headers_detail 50 -> 53`;
  `headers_public 567`, `source_cpp 249`, modules 19, capabilities 196, targets/edges
  unchanged. Run `check_architecture_docs.py --root . --write` after archive, verify only
  expected fact cells change, second `--write`/check mode clean.

### D5. Verification and archive

- Targeted before matrix: `nexigen_synchro_tests` (all existing suites plus probes),
  COM-gated only; packaging smoke COM/COM-free (12/3 support headers) and
  `nexigen_install_surface_test`; `nexigen_configure_equivalence` both modes;
  `check_definitions_support.py --root .`/`--self-test` and
  `tests/quality/definitions_support_test.py`; `scripts/run-quality-gates.sh`;
  `check_header_closure` (all budgets, `header_closure_over_50` 3), `check_build_budget`,
  `check_public_surface` (567), `check_layering`/`check_link_graph` (19/68/32, 0 baseline),
  `check_json_free`, `check_rtti_policy`, `check_complexity`, `check_header_prints`,
  `check_vocabulary`, `check_ratchet`, `check_architecture_docs`, `check_traceability`.
- Coverage: sequential `scripts/validate.sh --tier coverage` and
  `scripts/validate.sh --tier coverage-com --j 64` (`-j 64`, no parallel heavy runs); per-
  module `synchro` floor 95.0 must stay green (new support headers are template definitions;
  ensure tests cover moved branches; do not lower ratchet; if coverage decreases add tests).
- Required full verification: compile and pass 100% of unit/integration/CLI tests under
  Debug, Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including
  COM and COM-free configurations, via `scripts/run-test-matrix.sh -j 64` on the final tree
  (all eight cells sequentially, no concurrent heavy jobs). Record tested revision/date/host/
  command/environment, per-cell configure/build/ctest wall times and passed/failed/skipped
  totals with named skips, all eight `PASS` and zero failures in `design.md` "Recorded
  evidence" and `CHANGELOG.md`; no generated logs/summary committed.
- Final: `hub-http-server-decompose` is already archived at `0b4fe9d` (leave hub files untouched);
  inspect `git diff --name-status` planned files only (no new public headers/edge/target
  changes; only 3 new COM-only detail support headers and 3 private sync sources in CMake
  ownership); run `openspec validate synchro-header-compile-surface --strict`,
  `graphify update .`, archive, then `check_architecture_docs.py --root . --write` verify
  expected facts and idempotence; `openspec validate --archived --strict` shows
  `2026-12-18-synchro-header-compile-surface` valid (frozen older incomplete archives
  untouched).

## Risks / Trade-offs

- **Template API/default/formatter breakage when splitting class template definitions.**
  `SyncGenerator`/`SyncConsumer`/`SyncRunner` are templates over any `Logger` satisfying the
  logger concept; definitions must be available to arbitrary logger instantiation through the
  installed support headers, while declaration-only TUs must still compile/link when they
  only name types/pointers/formatters. → Prototype with default `NullLogger` and tests'
  `CaptureLogger`; preserve exact template parameter/default/formatter declarations; add
  positive/negative compile-link probes and update all in-tree consumers; verify standalone
  installed-header self-compilation (public headers compile alone; negative link omits
  support).
- **Opaque state/pimpl adds cold-path allocations or lifetime changes.** `sync_generator` and
  `sync_consumer` already allocate their objects at creation; moving state to an impl pointer
  may add one cold-path allocation; hot phase publication/recording/consumer dispatch must stay
  allocation-free, worker must be last/torn down before state dies, and `Logger*`/`Meter*`
  borrowing lifetimes must be unchanged. → Keep existing allocation-trap/latency/logging
  tests; measure creation allocations and hot-path counters; record in ADR 0053; verify
  TSan/ASan matrix, shutdown/stop ordering and loss injection (`NEXIGEN_SYNCHRO_TESTING`).
- **Synchro is COM-only:** support headers must be `com_only` in `cmake/definitions-support.tsv`;
  wrong mode would break COM-free packaging/install checks or leak COM headers/definitions.
  → Add rows as `com_only`, update `definitions_support_test` expected 12 rows (3 both, 9
  com_only), packaging spec/docs/comments, verify smoke COM/COM-free and install surface;
  never include synchro support in COM-free package.
- **Coverage dilution / new support lines:** new header lines and moved branches need tests.
  Synchro floor 95.0 is a hard ratchet floor. → Preserve all existing tests/coverage, add
  compile-surface/probe and branch tests if needed; run both coverage tiers and full matrix;
  do not lower ratchet or exclude files.
- **Baseline drift since hub archive:** hub was archived at `0b4fe9d` with all hub tasks closed,
  ADR 0052, `header_ratio 1.477`, `source_cpp 249` and the facts listed above. → Task 0.0 is
  already verified; re-check `git status --porcelain` shows only this change directory before
  starting and never modify hub files in this change.
- **`header_ratio`/fixtures/example drift:** adding private support headers changes
  `nexigen_synchro SOURCES` configure fixtures; no new `.cpp` expected so ratio stays 1.477;
  adding sample headers changes fixed sample count 32→35 (update docs). → Regenerate both
  configure fixtures, verify configure equivalence and build budget; update docs sample count;
  if new `.cpp` unexpectedly needed, update source_cpp/ratio via ADR 0049 shrink-only path
  and facts.
- **Forward declarations/module-namespace rows:** using forward `com::Node`/`metrics::Meter`
  may require new justified rows in `cmake/module-namespace-exceptions.tsv`; minimize by
  including lightweight headers if closure stays ≤ 50; if adding rows record reason in ADR/
  docs and keep gate green.

## Verification

- Public closures after prototype/implementation: `synchro/sync_generator.hpp` ≤ 50,
  `synchro/sync_consumer.hpp` ≤ 50, `synchro/sync_runner.hpp` ≤ 50 (from 102/98/91);
  `header_closure_over_50` 6 → 3; support headers measured/budgeted; no sampled-header cost
  regressions beyond run drift; `metrics/detail/meter_impl.hpp`/`metrics/meter.hpp` unchanged;
  public headers 567, total 620 (567 + 53 detail), `source_cpp 249`, modules 19/edges 68/
  targets 32, `header_ratio` 1.477.
- Tests: existing `nexigen_synchro_tests` generator/consumer/runner/integration/protocol/
  schedule suites, new declaration-only/support/missing-support compile/link/run probes, all
  COM/COM-free package smoke/install-surface checks (12/3 support headers),
  `nexigen_configure_equivalence`, `nexigen_rtti_gate`; coverage tiers with synchro ≥ 95.0;
  full eight-cell sequential matrix `scripts/run-test-matrix.sh -j 64` with all `PASS`, zero
  failed, named skips and evidence in `design.md`/`CHANGELOG.md`.
- Gates/OpenSpec: `scripts/run-quality-gates.sh`, `check_definitions_support.py --root .`/
  `--self-test`, `tests/quality/definitions_support_test.py`, `check_header_closure`,
  `check_build_budget`, `check_public_surface`, `check_layering`, `check_link_graph`,
  `check_json_free`, `check_rtti_policy`, `check_complexity`, `check_header_prints`,
  `check_architecture_docs`, `check_traceability`, `check_vocabulary`, `check_ratchet`,
  `openspec validate synchro-header-compile-surface --strict`, `graphify update .`, archive
  facts expected `requirements 1506 -> 1508`, `scenarios 4295 -> 4301`, `adrs 51 -> 52`,
  `archived_changes 319 -> 320`, `headers_total 617 -> 620`, `headers_detail 50 -> 53` with
  public headers/modules/edges/targets/source_cpp unchanged.

## Recorded evidence

To be filled in by tasks 0.1/0.2 (prototype measurements), 3.2 (coverage results) and 3.3
(full matrix): tested revision/date/host, exact commands/environment, before/after header
closure and cost table, coverage percentages, and the eight-cell matrix summary with wall
times and passed/failed/skipped totals. No generated logs or summaries are committed.
