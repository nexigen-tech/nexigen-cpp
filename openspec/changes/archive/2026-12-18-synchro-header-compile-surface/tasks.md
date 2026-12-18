# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). No retry masking, filters, lowered coverage/ratchet floors or skipped tests are
allowed. Update Doxygen comments in every touched/added `include/` header. No module/rank/
edge/target or Mermaid graph changes are expected. **Sequence:** `hub-http-server-decompose`
is already archived at `0b4fe9d`; this change must not edit hub implementation files.

## 0. Preconditions, baseline and prototype

- [x] 0.0 Confirmed `hub-http-server-decompose` is archived (`2026-12-18-hub-http-server-decompose`,
  all tasks `[x]`, ADR 0052), the working tree contains only this untracked change directory,
  and post-hub facts match the expected baseline (`requirements 1506`, `scenarios 4295`,
  `adrs 51`, `archived_changes 319`, `source_cpp 249`, headers `617 = 567 + 50`, modules 19,
  capabilities 196).
- [x] 0.1 Record baseline closure/cost numbers: `synchro/sync_generator.hpp` closure 102,
  `sync_runner.hpp` 98, `sync_consumer.hpp` 91, current `header_closure_over_50` list (6),
  sample count 32, `header_ratio` 1.477, `source_cpp` 249, sync module files/tests/coverage
  floor 95.0; prototype declaration surfaces and three COM-only support headers and measure
  expected closures/cost (target ≤ 50 each, aim ≤ 35–45; support headers measured/budgeted),
  public API/default template/formatter/lifetime/allocation/latency behavior, and whether
  forward declarations need module-namespace exception rows.
- [x] 0.2 Prototype and confirm: declaration-only TUs compile/link without support, support
  TUs compile/link/run with `NullLogger` and test `CaptureLogger`; missing-support negative
  link fails diagnosably; existing generator/consumer/runner/integration allocation/latency/
  logging tests would pass unchanged; record exact cold-path creation allocation impact (if
  any) and confirm hot paths remain allocation-free. Do not commit scratch copies.

## 1. Declaration surfaces and definitions support

- [x] 1.1 Refactor `include/nexigen/synchro/sync_generator.hpp` into a declaration surface:
  keep `SyncGenerator<Logger = NullLogger>` public API/signatures/defaults, deleted copy/move,
  method declarations (`create`, `start`, `start_at`, `stop`, `state`, `stats`, `proc_stats`,
  `to_string`), destructor declaration, `std::formatter`; replace inline state/template bodies
  with opaque `detail::SyncGeneratorImpl<Logger>` pointer/state forward declaration. Include
  only lightweight declaration types (`sync_config.hpp`, `sync_error.hpp`,
  `sync_generator_stats.hpp`, `sync_state.hpp`, logging concepts/null logger, standard
  headers; include or forward-declare `com::Node`/`metrics::Meter` using justified
  module-namespace exception rows if needed). Create COM-only installed
  `include/nexigen/synchro/detail/sync_generator_impl.hpp` with the complete state
  (`config`, `Logger*`, `Meter*`, `SyncMetrics`, `EventProducer<SyncPayload>`,
  `SchemaAnnouncer`, `SyncSchedule`, `StatsStorage`, atomics, `stop_fd_`, `WorkerThread` last)
  and verbatim former definitions for `create`/lifecycle/worker/registration/publication/
  overrun/fault/events/to_string; preserve registration order, eventfd/close/join ordering,
  memory orders, diagnostics, formatter output and allocation-free phase publication.
- [x] 1.2 Refactor `include/nexigen/synchro/sync_consumer.hpp` into a declaration surface:
  keep `SyncConsumer<Logger = NullLogger> final : com::IEventConsumer`, `Handler`, all public
  methods/overrides/signatures, `NEXIGEN_SYNCHRO_TESTING` `inject_loss`, deleted copy/move,
  destructor declaration and formatter; include only light base/signature types
  (`com/event/i_event_consumer.hpp`, `com/pubsub/{error,loss_info}.hpp`, sync consumer
  config/context/state/stats/error, logging concepts/null logger, standard headers; forward
  declare `com::Node`/`metrics::Meter` if needed). Create COM-only installed
  `include/nexigen/synchro/detail/sync_consumer_impl.hpp` with complete endpoint/handlers/
  tracker/latency/watchdog/metrics/logger state and verbatim former definitions
  (`create`, `register_metrics` exact names/units/bounds, drain/activation/listener/
  attachment, handlers, watchdog/loss/event/dispatch, stats/state/to_string, test loss hook);
  preserve all behavior, error mapping, diagnostics/JSON/formatters and allocation-free
  dispatch.
- [x] 1.3 Refactor `include/nexigen/synchro/sync_runner.hpp` into a declaration surface over
  light `sync_consumer.hpp`/wait_outcome/config/error/stats/logging/standard includes with
  public `SyncRunner<Logger = NullLogger>` API/signatures/defaults, `max_consumers = 16`,
  destructor declaration, formatter, opaque/pimpl state or forward-declared
  `com::EventConsumerSet`/node support as prototype requires; create COM-only installed
  `include/nexigen/synchro/detail/sync_runner_impl.hpp` defining `create`/`run_once`/`run`/
  `wake_up`/`consumer`/`wait_set`/`stats`/`to_string`/destructor verbatim with full consumer/
  EventConsumerSet/node/clock includes, preserving attach/detach, stop callback wake-up,
  watchdog timeout mapping, diagnostics and hot-path allocation/latency contracts. Verify
  each public header closure ≤ 50 and `header_closure_over_50` drops 6 → 3.
- [x] 1.4 Update all in-tree users to include the needed support header(s): `tests/synchro/
  {generator_test.cpp,consumer_test.cpp,runner_test.cpp,integration_test.cpp}` (and
  `synchro_test_support.hpp` if needed) and any example/tool consumer found by grep; keep
  `nexigen_synchro_tests` suites/assertions unchanged. Add `tests/synchro/compile_surface/`
  probes: declaration-only TU using public headers compiles/links without support, support TU
  includes `synchro/detail/*_impl.hpp` and instantiates/uses templates, missing-support
  negative link fails; register in `tests/CMakeLists.txt` inside the `NEXIGEN_ENABLE_COM`
  block with `synchro;compile-surface`/`synchro;negative` labels, timeouts and negative
  `WILL_FAIL TRUE` + `RESOURCE_LOCK "nexigen-build-tree"`; update `quality/traceability.tsv`
  synchro test/note entries with probe names while keeping existing test bindings.

## 2. Registry, packaging, budgets and docs

- [x] 2.1 Add three `com_only` rows for `nexigen/synchro/detail/sync_generator_impl.hpp`,
  `sync_consumer_impl.hpp`, `sync_runner_impl.hpp` (owner `synchro`, ADR `0053`, concise
  reasons) to `cmake/definitions-support.tsv`; list the headers as PRIVATE sources in
  `src/synchro/CMakeLists.txt` (no new target/public header; root install automatically via
  `DefinitionsSupport.cmake`). Update `tests/quality/definitions_support_test.py` expected
  mapping/counts to 12 rows (3 `both`, 9 `com_only`, new synchro rows) and verify
  `check_definitions_support.py --root .`/`--self-test`; packaging smoke/install surface read
  registry automatically (COM-free 3 `both`, COM 12) — update their comments/expected text
  and `tests/packaging/public_headers/CMakeLists.txt` support count comment; add justified
  `cmake/module-namespace-exceptions.tsv` rows only if forward declarations require them.
- [x] 2.2 Budgets/measurements: add rows in `cmake/header-closure-budget.tsv` for the three
  public declaration headers (budget ≤50, record measured) and three support headers
  (measured budgets); add `synchro/sync_generator.hpp`, `sync_consumer.hpp`,
  `sync_runner.hpp` to `cmake/header-cost-sample.txt` as recorded heavy headers (sample count
  32 → 35; update `docs/agents/quality-gates.md` count text), re-measure
  `quality/header-cost.tsv` with `cmake/measure_header_cost.py` on a release build
  (`--runs 3`), record before/after closure/median/p95 and other-sample drift in ADR 0053.
  Update `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` `nexigen_synchro SOURCES`
  row for the three private support headers; verify `nexigen_configure_equivalence` both
  modes. Keep `quality/build-budget.tsv` `header_ratio 1.477`/no new `.cpp`/`source_cpp 249`
  unchanged; if a real ratio/ceiling change is needed follow ADR 0049 shrink-only rules and
  record in ADR 0053.
- [x] 2.3 Write `docs/adr/0053-synchro-header-compile-surface.md` (Accepted, 2026-12-18) with
  prototype/measured before-after closure/median/p95 table for three public + three support
  headers, declaration/support/COM-only registry decision, allocation/latency/probe evidence
  and honest missed-target notes if any. Update `docs/architecture.md` synchro section
  (declaration surfaces + support), `docs/agents/architecture-rules.md` rule 1.7/3.6/7.2 and
  refinement log (twelve registry rows, synchro declarations), `docs/agents/quality-gates.md`
  support/header-cost/sample-count notes, packaging spec delta + synchro spec deltas, and
  `CHANGELOG.md`. Ensure no hardcoded nine/twelve support list remains outside the registry/
  tests/docs authority.

## 3. Verification, evidence and archive

- [x] 3.1 Targeted verification: `nexigen_synchro_tests` + new compile-surface probes,
  packaging smoke COM/COM-free (12/3 support headers) and `nexigen_install_surface_test`,
  `nexigen_configure_equivalence` both modes, `nexigen_rtti_gate` both modes,
  `check_definitions_support.py --root .`/`--self-test`,
  `tests/quality/definitions_support_test.py`, `scripts/run-quality-gates.sh`,
  `check_header_closure` (all budgets; `header_closure_over_50 == 3`),
  `check_build_budget` (no un-ADR'd change), `check_public_surface` (567),
  `check_layering`/`check_link_graph` (19/68/32, 0 baseline), `check_json_free`,
  `check_complexity`, `check_header_prints`, `check_architecture_docs`,
  `check_traceability`, `check_vocabulary`, `check_ratchet`.
- [x] 3.2 Run coverage tiers sequentially with `-j 64`: `scripts/validate.sh --tier coverage`
  and `scripts/validate.sh --tier coverage-com --j 64`; verify `coverage.module synchro`
  stays ≥ 95.0 and hub/other floors stay green; add tests if moved branches need coverage; do
  not lower any floor/report-only.
- [x] 3.3 Compile and pass 100% of unit/integration/CLI tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan
  (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including COM and COM-free configurations, via
  `scripts/run-test-matrix.sh -j 64` on the final tree (all eight cells sequentially, no
  concurrent heavy jobs). Record in `design.md` "Recorded evidence" tested revision
  (`git rev-parse HEAD` plus applied working-tree state), date/host, exact command and
  environment (`NEXIGEN_ICEORYX2_SOURCE_DIR` if set), per-cell configure/build/ctest wall
  times and passed/failed/skipped totals with named skips, all eight `PASS` and zero failures.
  If any cell is red, diagnose/fix root cause; never retry/filter/lower flags or thresholds.
  Do not commit generated logs/summary.
- [x] 3.4 Inspect `git diff --name-status` for planned files only (no new public headers,
  no new `.cpp`/module/edge/target changes; 3 COM-only detail support headers only); run
  `openspec validate synchro-header-compile-surface --strict`, `graphify update .`, archive
  the change, then `check_architecture_docs.py --root . --write`. Verify only expected facts
  change relative to post-hub baseline: `requirements 1506 -> 1508`,
  `scenarios 4295 -> 4301`, `adrs 51 -> 52`, `archived_changes 319 -> 320`,
  `headers_total 617 -> 620`, `headers_detail 50 -> 53`; `headers_public 567`,
  `source_cpp 249`, modules 19, capabilities 196, targets/edges unchanged. Run `--write` again
  (no changes), check mode, and verify `openspec validate --archived --strict` marks
  `2026-12-18-synchro-header-compile-surface` valid (frozen older incomplete archives
  untouched).

## Workflow follow-up

- After archive, the remaining `header_closure_over_50` set is the three non-synchro headers
  (`logging/iceoryx2_logger.hpp` 64, `hw/can/com/virtual_can_driver.hpp` 60,
  `app/application_events.hpp` 55); handle them by context-specific changes only if compile
  cost justifies. Next roadmap priority after synchro is GUI monolith decomposition
  (`canview-window-decompose`, then `logview-window-decompose`) per the plan.
