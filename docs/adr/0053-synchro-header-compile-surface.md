# ADR 0053 — Synchro header declaration surfaces and installed `synchro/detail/*_impl.hpp`

- **Status:** Accepted
- **Date:** 2026-12-18
- **Scope:** `include/nexigen/synchro/{sync_generator,sync_consumer,sync_runner}.hpp`,
  new `include/nexigen/synchro/detail/{sync_generator_impl,sync_consumer_impl,
  sync_runner_impl}.hpp`, `tests/synchro/*`, new `tests/synchro/compile_surface/*`,
  `src/synchro/CMakeLists.txt`, `cmake/{definitions-support.tsv,
  module-namespace-exceptions.tsv,header-closure-budget.tsv,
  header-cost-sample.txt}`, `tests/CMakeLists.txt`,
  `tests/quality/{definitions_support_test.py,fixtures/configure-baseline-*.tsv}`,
  `tests/packaging/public_headers/CMakeLists.txt`,
  `quality/{header-cost.tsv,traceability.tsv,build-budget.tsv}`,
  `quality/traceability.tsv`, `docs/{architecture.md,
  agents/architecture-rules.md,agents/quality-gates.md}`, `CHANGELOG.md`
- **Change:** `openspec/changes/synchro-header-compile-surface`
- **Specs:** `synchro/generator`, `synchro/consumer`, `packaging`
- **Gates:** `nexigen_synchro_tests`, new synchro compile-surface probes,
  packaging smoke COM/COM-free, `nexigen_install_surface_test`,
  `nexigen_configure_equivalence`, `check_definitions_support.py`,
  `check_header_closure`, `check_build_budget`, `check_public_surface`,
  `check_layering`/`check_link_graph`, `check_json_free`, `check_rtti_policy`,
  `scripts/run-quality-gates.sh`, coverage tiers, eight-cell test matrix

## Context

After `metrics-meter-compile-surface` and the archived `hub-http-server-decompose`
the remaining `synchro` public closures were the heaviest project-header tails:
`sync_generator.hpp` 102, `sync_runner.hpp` 98, `sync_consumer.hpp` 91. All three
held complete template bodies and state inline: event transport, schema
announcer, runtime worker, concrete metrics instruments and
`metrics/detail/meter_impl.hpp`, logging, tracker and clock/fault headers.

`synchro` is COM-gated, so extracted definitions support is COM-only and fits the
definitions-support registry from ADR 0051 (nine rows before this change: three
`both`, six `com_only`).

## Decision

### D1. Declaration surfaces and COM-only definitions support

- `include/nexigen/synchro/sync_generator.hpp` keeps the public
  `SyncGenerator<Logger>` API, default `NullLogger`, deleted copy/move,
  `std::formatter` and `detail::SyncGeneratorImpl<Logger>` pointer declaration.
  All former state (`SyncConfig`, logger/meter borrowings, `SyncMetrics`,
  `EventProducer<SyncPayload>`, `SchemaAnnouncer`, `SyncSchedule`, atomic
  `StatsStorage`, `state_`, `stop_fd_`, worker last) and former definitions live
  verbatim in the installed COM-only
  `include/nexigen/synchro/detail/sync_generator_impl.hpp`.
- `include/nexigen/synchro/sync_consumer.hpp` keeps the public
  `SyncConsumer<Logger>` API (`IEventConsumer` overrides, `Handler`, test-only
  `inject_loss`, formatter) over an opaque
  `detail::SyncConsumerImpl<Logger>`. The endpoint, handler table, tracker,
  watchdog, latency and metrics state and all former definitions live verbatim
  in installed COM-only `include/nexigen/synchro/detail/sync_consumer_impl.hpp`.
- `include/nexigen/synchro/sync_runner.hpp` keeps the public
  `SyncRunner<Logger>` API (`max_consumers = 16`, factory, loop, accessors,
  formatter) over an opaque `detail::SyncRunnerImpl<Logger>`; the owned consumer,
  wait set, logger and former definitions live in installed COM-only
  `include/nexigen/synchro/detail/sync_runner_impl.hpp`.
- The public headers forward-declare `com::Node`, `com::EventConsumerSet` and
  `metrics::Meter` to stay lightweight; the six cross-module namespace forward
  declarations are documented rows in `cmake/module-namespace-exceptions.tsv`.
- Registration/creation order, eventfd/close/join ordering, memory orders,
  error mapping, diagnostics/log text, JSON and formatter output, allocation-free
  phase publication and hot-path dispatch are unchanged. Creation allocates the
  opaque implementation once in addition to the existing heap object(s); the
  exact cold-path allocation delta is recorded under Recorded evidence.

### D2. Registry, packaging, probes and budgets

The three support headers are added as `com_only` rows owned by `synchro` in
`cmake/definitions-support.tsv` (12 rows: 3 `both`, 9 `com_only`) and as private
sources in `src/synchro/CMakeLists.txt`. No public header, `.cpp`, module, edge
or target is added: public headers stay 567, total headers 617 → 620 (detail
50 → 53), `source_cpp` 249, `header_ratio` 1.477.

In-tree consumers include the relevant support header. New probes under
`tests/synchro/compile_surface/` cover declaration-only compilation/link without
support, template instantiation with support, and a negative link without
support (`WILL_FAIL TRUE`, `RESOURCE_LOCK "nexigen-build-tree"`).
`cmake/header-closure-budget.tsv` gets the three public declaration rows
(budget ≤ 50) and the three support rows (measured budgets), and the three heavy
public headers join `cmake/header-cost-sample.txt` (sample count 32 → 35).
Configure fixtures gain the three private support sources in the
`nexigen_synchro SOURCES` row.

## Measured results

Closure before/after (project headers, `cmake/check_header_closure.py --report`):

| Header | Before | After | Budget |
|---|---:|---:|---:|
| `synchro/sync_generator.hpp` | 102 | 28 | 50 (target ≤ 50) |
| `synchro/sync_consumer.hpp` | 91 | 34 | 50 (target ≤ 50) |
| `synchro/sync_runner.hpp` | 98 | 36 | 50 (target ≤ 50) |
| `synchro/detail/sync_generator_impl.hpp` | — | 103 | 103 |
| `synchro/detail/sync_consumer_impl.hpp` | — | 92 | 92 |
| `synchro/detail/sync_runner_impl.hpp` | — | 100 | 100 |

`header_closure_over_50` drops 6 → 3 (the three remaining non-synchro headers),
and `json_reach_share` drops 8.5 → 7.9 % (45/567) because the three public
headers no longer reach the JSON parser.

Standalone include cost (release flags from `build-release-com`, `--runs 3`,
2026-12-18; before measured against the HEAD headers through a temp include
overlay, after is the committed `quality/header-cost.tsv`):

| Header | Before median / p95 | After median / p95 | Median change |
|---|---:|---:|---:|
| `synchro/sync_generator.hpp` | 3485.9 / 3701.7 ms | 468.5 / 473.2 ms | −86.6 % |
| `synchro/sync_consumer.hpp` | 3689.3 / 3783.7 ms | 815.7 / 821.9 ms | −77.9 % |
| `synchro/sync_runner.hpp` | 3524.8 / 3724.9 ms | 816.8 / 819.4 ms | −76.8 % |

The three support headers are not in the fixed sample; their closures are
103/92/100 and budgeted at those measured values. Other sampled headers stayed
within run drift: the largest increases were `com/pubsub/node.hpp`
+70.6 ms (+10.6 %), `exec/instance/detail/instance_stop.hpp` +41.0 ms (+4.7 %)
and `tracing/trace_daemon_config.hpp` +31.1 ms (+7.2 %), while many samples
improved (for example `metrics/metric_snapshot.hpp` −12.0 % and
`app/detail/application_impl.hpp` −13.8 %); no sampled header changed its
include closure. `quality/build-budget.tsv` lowered `header_closure_over_50`
6 → 3 and `json_reach_share` 8.5 → 7.9 %, with `public_headers` 567,
`header_ratio` 1.477 (567/384 `.cpp`), `source_cpp` 249 and
`header-cost-sample.txt` count 32 → 35 unchanged in surface/edge/target facts.

Cold-path creation allocation impact (C++ heap objects constructed per
`create()` call, relative to the inline-state baseline):
`SyncGenerator::create` +1 (`SyncGeneratorImpl`), `SyncConsumer::create` +1
(`SyncConsumerImpl`), `SyncRunner::create` +2 (`SyncConsumerImpl` inside the
owned consumer plus `SyncRunnerImpl`). Phase publication, recording, consumer
dispatch, drain and runner wait/run paths allocate nothing; the existing
`integration allocations` allocation-trap suite passes unchanged.

## Recorded evidence

Tested working tree on base revision `0b4fe9ded760ec002eeddca99e2a45c70592e494`
with the change applied, host `v86e9-algo`, 2026-12-18. All commands used `-j 64`
and ran sequentially.

- **Targeted suites and probes:** `nexigen_synchro_tests` (including the new
  metric-conflict, handle-event clock-fault and runner clock-fault suites),
  `nexigen_synchro_declaration_only_probe`, `nexigen_synchro_with_support_probe`
  and `nexigen_synchro_without_support_negative_link` passed; packaging smoke
  passed in COM and COM-free builds (twelve/three installed support headers),
  `nexigen_install_surface_test`, `nexigen_configure_equivalence` in both
  modes, RTTI gates, `check_definitions_support.py --root .`/`--self-test`,
  `tests/quality/definitions_support_test.py` and
  `scripts/run-quality-gates.sh` were green.
- **Coverage (sequential):**
  `scripts/validate.sh --tier coverage` (COM-free) passed: total
  27711/28953 = 95.7% lines, configure 0 s, coverage 296 s.
  `NEXIGEN_ICEORYX2_SOURCE_DIR=<build-release-com/_deps/iceoryx2-src>
  scripts/validate.sh --tier coverage-com --j 64` passed: `synchro`
  1214/1264 = 96.0% (floor 95.0), total 39825/41863 = 95.1%,
  configure 20 s, coverage 462 s. New tests cover the remaining metric
  registration failure arms and clock-fault consumer/runner branches.
- **Eight-cell matrix (sequential, `NEXIGEN_ICEORYX2_SOURCE_DIR` set for COM
  cells):** `scripts/run-test-matrix.sh -j 64`, wall sum 1834 s, all eight
  `PASS`, zero failed tests; skips are `can_vcan_smoke` in every cell and
  `nexigen_install_surface_test` in the four COM-free cells.

| Cell | COM | Build | Configure | Build | CTest | Total | Passed | Failed | Skipped | Wall s |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `debug-nocom` | OFF | Debug | PASS | PASS | PASS | 126 | 124 | 0 | 2 | 97 |
| `debug-com` | ON | Debug | PASS | PASS | PASS | 233 | 232 | 0 | 1 | 274 |
| `release-nocom` | OFF | Release | PASS | PASS | PASS | 126 | 124 | 0 | 2 | 95 |
| `release-com` | ON | Release | PASS | PASS | PASS | 233 | 232 | 0 | 1 | 277 |
| `tsan-nocom` | OFF | RelWithDebInfo | PASS | PASS | PASS | 126 | 124 | 0 | 2 | 209 |
| `tsan-com` | ON | RelWithDebInfo | PASS | PASS | PASS | 233 | 232 | 0 | 1 | 398 |
| `asan-nocom` | OFF | Debug | PASS | PASS | PASS | 126 | 124 | 0 | 2 | 152 |
| `asan-com` | ON | Debug | PASS | PASS | PASS | 233 | 232 | 0 | 1 | 332 |

No generated logs or summaries are committed.

## Rejected alternatives

- **Keep template bodies inline and trim includes only.** The event, worker,
  schema and concrete metrics types are referenced by the definitions, so the
  closures cannot drop to ≤ 50 without moving the bodies.
- **Add a new compiled `.cpp` per class.** The classes are templates over
  arbitrary `Logger` types; template definitions must ship as installed support
  headers, and adding sources would change `source_cpp`/`header_ratio` without
  removing the need for definitions.
- **Make the support headers public.** They are implementation definitions
  outside the declared public surface and would change `public_headers`; the
  ADR 0051 registry path installs them as `detail/` exceptions in COM mode only.
