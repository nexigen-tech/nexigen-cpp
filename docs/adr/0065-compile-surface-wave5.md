# ADR 0065: Compile surface wave 5 — time-trace audit, compiled runtime/support boundaries and public closure floor

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `compile-surface-wave5`
- **Scope:** `include/nexigen/app/detail/{telemetry_core_impl,
  application_impl_definitions,application_impl_state}.hpp`,
  `src/app/{telemetry_core,settings_bootstrap}.cpp`,
  `include/nexigen/synchro/detail/sync_{generator,consumer}_impl.hpp`,
  `include/nexigen/exec/control/execution_manager_metrics.hpp`,
  `src/exec/control/execution_manager_metrics.cpp`,
  `include/nexigen/hw/can/com/virtual_can_driver.hpp`,
  `src/hw/can/com/virtual_can_driver.cpp`,
  `cmake/{header-closure-budget.tsv,header-cost-sample.txt}`,
  `quality/{header-cost.tsv,build-budget.tsv,traceability.tsv}`,
  affected test/example transitive includes (`tests/app/`,
  `examples/app/`), this ADR, quality/architecture documentation and
  `CHANGELOG.md`.
- **Gates:** `check_header_closure.py`, `check_build_budget.py`,
  `check_json_free.py`, `check_public_surface.py`, `check_detail_privacy.py`,
  `check_definitions_support.py`, `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `check_docs_links.py`, `check_vocabulary.py`, `scripts/run-quality-gates.sh`,
  packaging smoke both COM modes, `nexigen_configure_equivalence` both modes,
  targeted app/synchro/exec/hw tests and compile probes, canonical coverage
  tiers sequentially (`-j 64`), and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Context

Compile-surface wave 4 (ADR 0062) left a measured floor on the app, synchro and
exec consumer paths and kept three public headers above closure 50. Wave 5 is
prototype-first and time-trace-driven under ADR 0060: deterministic include
closures decide; sampled timing corroborates only when unchanged controls drift
≤15 % on a quiet host.

### Baseline

Baseline at clean tracked `HEAD` `c616bec` (2026-12-20):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 524 requirements, 4 348 scenarios, 63 ADRs,
  342 archived changes.
- Build budget: `public_headers` 567, `header_ratio` 1.421 measured / 1.422
  ceiling, `json_reach_share` 1.8 % (10 / 567), `json_direct_carriers` 8,
  `header_closure_over_50` 3, report-only `incremental_p95_ms` 740.9 ms.
- Header-cost sample: 48 headers under protocol v1 (`--runs 5 --warmup 1`),
  max median 1 418.5 ms, max p95/max 1 448.4 ms, worst spread 19.1 %
  (recorded inconclusive under ADR 0060).
- Closures before the wave: `app/detail/application_impl_definitions.hpp` 129,
  `app/detail/application_impl_state.hpp` 47,
  `app/detail/telemetry_core_impl.hpp` 90,
  `synchro/detail/sync_generator_impl.hpp` 97,
  `synchro/detail/sync_consumer_impl.hpp` 86,
  `synchro/detail/sync_runner_impl.hpp` 94,
  `exec/control/detail/execution_time_monitor.hpp` 43,
  `exec/suite/detail/suite_runtime_state.hpp` 46,
  `hw/can/com/virtual_can_driver.hpp` 60.
- Intentional floors kept: 3 public headers over closure 50, 8 JSON direct
  carriers, 10 reachable public headers.

### Time-trace audit

`clang++ 21.1.8 -ftime-trace -ftime-trace-granularity=50` standalone compiles
using the `build-release-com` semantic flags on the same quiet host. Totals are
`ExecuteCompiler` microseconds converted to milliseconds; top contributors name
the largest project-source windows and template instantiations.

| Header | Total ms | Largest reducible/dominant contributors | Decision |
|---|---:|---|---|
| `app/detail/application_impl_definitions.hpp` | 1 705 | own body 1 460, `application_impl_state` 426, `application_supervision` 307, `node` 300, `telemetry_core_impl` 241, `tracer_provider` 169, `stamp_source` 153; `std::format` instantiation 1 446/931 | Edit via telemetry runtime, embedded guard and consumer-set boundary |
| `app/detail/application_impl_state.hpp` | 1 362 | own body 1 130, supervision 298, node 288, application 90; `std::vformat_to` dominant | Edit via compiled consumer-set wrapper (drop `event_consumer_set`) |
| `app/detail/telemetry_core_impl.hpp` | 1 131 | own body 945, `app_settings` 409, `tracer_provider` 204, settings paths 160, supervision settings 155, `stamp_source` 155; `std::format` 153 | Edit by moving fixed time-base/bootstrap runtime out of the support header |
| `synchro/detail/sync_generator_impl.hpp` | 1 334 | own body 1 122, `event_channel` 394, `event_consumer` 349, `event` 332; `chrono` 470, `sstream` 294 | Edit: replace `EventChannel` with direct `EventProducer` creation |
| `synchro/detail/sync_consumer_impl.hpp` | 1 084 | own body 903, `event_channel` 307, `event_consumer` 273, `event` 258; `chrono` 403, `sstream` 252 | Edit: replace `EventChannel` with direct `EventConsumer` creation |
| `synchro/detail/sync_runner_impl.hpp` | 1 312 | own body 1 101, `event_consumer_set` 406, `event` 339, embedded consumer support 102; `chrono` 520, `sstream` 328 | Edit via consumer support outflow; keep wait set |
| `exec/suite/detail/suite_runtime_state.hpp` | 1 010 | own body 807, `execution_time_monitor` 487, `execution_manager_metrics` 289, `metric_provider_config` 163; `memory` 222 | Edit via monitor/metrics surface trim |
| `exec/control/detail/execution_time_monitor.hpp` | 934 | own body 740, `execution_manager_metrics` 280, `metric_provider_config` 165; `format` 335, `locale` 160 | Edit via opaque `ExecutionManagerMetrics` surface |
| `app/policies/iceoryx2_policy.hpp` | 1 036 | own body 835, `node` 379; `format` 330, `locale` 153, `string` 86 | Reject split: low closure 10, dominated by `node`/`format` policy declaration cost |
| `com/pubsub/node.hpp` | 1 038 | own body 834, `error_mapping` 22, `error` 22; `format` 336, `locale` 154 | Reject: foundational transport handle; closure 4, no reducible project headers |
| `app/application_events.hpp` | 1 231 | own body 1 019, `application` 378, `event_channel` 341, `event_consumer` 326, `event` 313 | Reject split: template event bodies dominate; no support-header addition, closure 55 residual |
| `logging/iceoryx2_logger.hpp` | 1 347 | own body 1 152, `node` 662, `logger_core` 252, `producer` 140, `stamp_source` 127 | Reject split: full logger template/class body and node dependency; closure 64 residual |
| `hw/can/com/virtual_can_driver.hpp` | 1 261 | own body 1 049, `event_channel` 356, `event_consumer` 311, `event` 295, `event_consumer_set` 150 | Edit: move nested Endpoint/state/wait loop behind compiled `Impl` |

## Decision

### D1. App — compiled telemetry runtime and application support boundary

- `telemetry_core_impl.hpp` declares `detail::TelemetryCoreRuntime`, a
  non-template compiled runtime owning the attached `chrono::TimeBaseClient`,
  `BootstrapDiagnostics`, clock attach/detach, `begin_tick` and diagnostics
  rebinding. Its compiled state lives in existing `src/app/telemetry_core.cpp`.
  The runtime object is stored by value (one pointer) and its compiled state is
  allocated lazily with `new (std::nothrow)` on the cold `initialize` path, so
  `make_telemetry_core` keeps its facade + impl allocation count, and tick/run
  paths remain allocation-free. Policy templates, component build/quiesce/
  signal ordering, rollback, diagnostics/formatter output and signal ownership
  are unchanged. Closure 90 → 74 (goal ≤75). `metrics::MetricProvider` and the
  policy-typed `tracing::TracerProvider` remain in the template because their
  sink binding/ring storage is template-constructed; that residual is recorded
  below.
- `application_impl_state.hpp` replaces the inline
  `std::optional<com::EventConsumerSet<16>>` with the compiled
  `detail::ApplicationConsumerSet` (same fixed capacity, attach/drain/wait
  semantics; one +1 nothrow cold `initialize` allocation for its compiled
  state) and hides the embedded time base behind `detail::EmbeddedTimeBaseGuard`
  in existing `src/app/settings_bootstrap.cpp`. Closure 47 → 36 (goal ≤40).
- `application_impl_definitions.hpp` now uses those compiled guards and drops
  the transitive embedded time-base / consumer-set chains. Closure 129 → 98
  (goal ≤110). Policy template definitions stay in place; no support header was
  added.

### D2. Synchro — direct endpoint creation, inline hot path

- `sync_generator_impl.hpp` creates `com::EventProducer<SyncPayload>` directly
  through its existing validation/creation path instead of allocating a
  temporary `com::EventChannel` wrapper. Metric registration order
  (configuration → metrics → transport), failure mapping, raw metric pointers
  and inline hot-path increments/observes are unchanged. Closure 97 → 87
  (goal ≤88).
- `sync_consumer_impl.hpp` creates `com::EventConsumer<SyncPayload,
  EventCallback, LossCallback>` directly with the same configuration,
  callbacks, failure mapping and inline event/loss dispatch. Closure 86 → 76
  (goal ≤78).
- `sync_runner_impl.hpp` keeps the owned consumer/wait set/loop bodies and
  benefits from the lighter consumer support header. Closure 94 → 85 (goal
  ≤85). `sync_consumer.hpp`/`sync_runner.hpp` public surfaces stay at closures
  34/36.

### D3. Exec — opaque execution-manager metrics surface

- `execution_manager_metrics.hpp` becomes a declaration surface over a
  compiled `class Impl` in existing
  `src/exec/control/execution_manager_metrics.cpp`. The provider, meter,
  counters, tick-jitter histogram, sink and startup state move verbatim into
  `Impl`; public constants, `RegistrationFailure`, constructor/destructor and
  method signatures are unchanged. Registration order, synchronous
  `publish()`, wait-free/allocation-free histogram recording and formatter
  text are preserved. Constructor performs one extra cold nothrow state
  allocation alongside the existing sink/provider allocations; recording and
  publish hot paths do not allocate. 
- `execution_time_monitor.hpp` and `suite_runtime_state.hpp` now reach only the
  light metrics surface plus the monitor/state includes. Closures 43 → 17
  (goal ≤38) and 46 → 20 (goal ≤40); the metrics header includes
  `metrics/metric_record.hpp` for the complete public return types rather than
  opening a foreign namespace block. Private suite runtime fields, forward
  declarations and the benchmark seam are unchanged.

### D4. Public >50 closure audit — virtual CAN driver

- `hw/can/com/virtual_can_driver.hpp` is now a declaration surface: the nested
  `EndpointBase`/`Endpoint` templates, node/wait-set/channel state, loss
  counter and wait loop live behind `class VirtualCanDriver::Impl` in the
  existing `src/hw/can/com/virtual_can_driver.cpp`. Public methods,
  `usable()` semantics (`node` and wait set created and worker running),
  ownership/lifetime ordering (stop/join worker, clear channels, reset wait set
  and node), capabilities, attach/detach, batch validation and loss accounting
  are preserved. Closure 60 → 16; the header is appended to the header-cost
  sample (48 → 49) and `header_closure_over_50` lowers 3 → 2 in
  `quality/build-budget.tsv` with this ADR.
- `app/application_events.hpp` (55) and `logging/iceoryx2_logger.hpp` (64) are
  audited but not split: their time-trace evidence is dominated by template
  bodies and `node`/`format`/logger parsing, and splitting would need a new
  public/support header without measured payoff. `app/policies/iceoryx2_policy.hpp`
  (10) and `com/pubsub/node.hpp` (4) are low-closure heavy headers dominated by
  `format`/locale parsing and transport declarations; they stay unchanged.

### D5. Budgets, measurements and residual floors

- `cmake/header-closure-budget.tsv` lowers every improved row to its measured
  closure (42 rows green); `quality/build-budget.tsv` changes only
  `header_closure_over_50` 3 → 2 (target 2, date `-`, ADR this file). JSON
  reach/direct-carrier rows (1.8/8) and all JSON keepers stay untouched.
- `quality/header-cost.tsv` was regenerated with protocol v1 on the
  `build-release-com` tree (`python3 cmake/measure_header_cost.py --build-dir
  build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`):
  protocol comment, 49 rows, 9 columns, all maxima <5 000 ms (max median
  **1 362.7 ms**, max p95 **1 412.1 ms** on
  `app/detail/application_impl_definitions.hpp`, worst spread **18.7 %** on
  `exec/instance/detail/instance_stop.hpp`). Exact before/after values:

| Sample | Before median / p95 / spread | After median / p95 / spread | Closure |
|---|---|---|---:|
| `app/detail/application_impl_definitions.hpp` | 1 418.5 / 1 448.4 / 5.2 % | 1 362.7 / 1 412.1 / 10.9 % | 129 → 98 |
| `app/detail/application_impl_state.hpp` | 902.4 / 933.7 / 15.6 % | 884.1 / 907.8 / 12.5 % | 47 → 36 |
| `app/detail/telemetry_core_impl.hpp` | 933.4 / 960.0 / 16.7 % | 912.2 / 946.7 / 5.4 % | 90 → 74 |
| `exec/control/detail/execution_time_monitor.hpp` | 667.5 / 677.0 / 18.4 % | 471.5 / 509.4 / 14.3 % | 43 → 17 |
| `exec/suite/detail/suite_runtime_state.hpp` | 715.8 / 732.4 / 18.1 % | 533.3 / 558.0 / 7.6 % | 46 → 20 |
| `synchro/detail/sync_generator_impl.hpp` | 949.6 / 964.0 / 6.3 % | 936.1 / 975.4 / 6.4 % | 97 → 87 |
| `synchro/detail/sync_consumer_impl.hpp` | 892.6 / 913.1 / 4.2 % | 880.4 / 917.3 / 7.9 % | 86 → 76 |
| `synchro/detail/sync_runner_impl.hpp` | 910.3 / 961.3 / 11.4 % | 902.1 / 934.5 / 11.6 % | 94 → 85 |
| `hw/can/com/virtual_can_driver.hpp` (new sample) | not sampled | 468.6 / 477.5 / 12.4 % | 60 → 16 |

  Unchanged-control median drift: worst **+45.7 %**
  (`app/detail/application_supervision.hpp`, 561.7 → 818.6 ms, spread 12.3 %);
  the remaining controls stayed within −3.3 % … +4.9 %. Because one unchanged
  control exceeded 15 % and the run's worst spread was 18.7 %, the sampled
  timing is recorded as **inconclusive** under ADR 0060 and is not cited for
  budget decisions; the deterministic closure graph decides.
- Report-only `incremental_p95_ms` was remeasured on `build-tidy` (Clang
  21.1.8, Debug COM, PCH enabled, `-ftime-trace`) with
  `python3 cmake/measure_build_budget.py --build-dir build-tidy --samples 5
  --warmup 1`: a first run had spread 18.7 % on `adjtimex_status.cpp` and was
  discarded as unstable; the stable run gives **740.9 → 727.0 ms** over 15
  measured samples from the three available fixed TUs
  (`src/exec/execution_dependency.cpp` and `src/logging/log_level.cpp` are not
  in that tree): `src/chrono/adjtimex_status.cpp` median **702.5 ms** spread
  4.2 %, `src/metrics/prometheus_render.cpp` **104.6 ms** spread 5.8 %,
  `src/hub/discovery.cpp` **719.2 ms** spread 3.1 %. Only the report-only row in
  `quality/build-budget.tsv` changed besides the ADR-backed
  `header_closure_over_50` lowering.
- Residual floors: `telemetry_core_impl.hpp` **74** (template-bound
  `TracerProvider`/`MetricProvider` and policy sinks), `application_impl_state`
  **36**, `application_impl_definitions` **98**, synchro support
  **87/76/85**, exec support **17/20**, 2 public headers over closure 50
  (`app/application_events.hpp` 55, `logging/iceoryx2_logger.hpp` 64), and 8
  intentional JSON direct carriers / 10 reachable public headers.

## Verification

- Deterministic static gates: `check_header_closure.py --root .` (42 rows,
  all within measured budgets), `check_build_budget.py --root .` (567 public
  headers, ratio 1.421, JSON reach 1.8 %, direct carriers 8, 2 closures over
  50), `check_json_free.py --root .` (242 parser-free headers),
  `check_public_surface.py --root .` (567 public headers, 28 listed),
  `check_detail_privacy.py --root .`, `check_definitions_support.py --root .`
  (12 rows: 3 both + 9 com-only), `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py --root .`, `check_complexity.py --threshold 15`,
  `check_traceability.py`, `check_docs_links.py`, `check_vocabulary.py` all
  green, and `scripts/run-quality-gates.sh` is green after archive; the
  archived change reports `change-facts: ok (archived; after matches)` and a
  second `check_architecture_docs.py --root . --write` is clean.
- Targeted verification: `nexigen_app_tests`, `nexigen_app_runtime_com_tests`,
  `nexigen_app_compile_surface_tests`, custom-policy/link/negative probes,
  `nexigen_synchro_tests`, declaration-only/with-support/negative-link probes,
  `nexigen_exec_time_budgets_tests`, `nexigen_exec_time_budgets_com_tests`,
  `nexigen_hw_can_bridge_tests`, `nexigen_hw_can_transport_tests`,
  `nexigen_app_suite_tests`, `nexigen_install_surface_test`,
  `nexigen_configure_equivalence` and `nexigen_can_client_header_cost` passed
  30/30 sequentially on `build-release-com`; `nexigen_configure_equivalence`
  also passed on `build-matrix/release-nocom`; packaging smoke passed on both
  `build-release-com` and `build-matrix/release-nocom`. No public-surface
  count changed (567 public / 620 total; 249 `source_cpp`, 19 modules, 20 CLI
  tools).
- Allocation/behavior/hot-path evidence:
  - `TelemetryCoreRuntime`: +1 cold `initialize` nothrow allocation; factory,
    tick and run allocation counts unchanged; `tick_allocation` trap passes.
  - `ApplicationConsumerSet`/`EmbeddedTimeBaseGuard`: +0 allocation delta on the
    disabled/embedded path (the consumer-set compiled state adds one cold
    `initialize` allocation); run/tick allocation behavior unchanged.
  - `ExecutionManagerMetrics`: +1 cold constructor allocation; recording and
    publish hot paths remain allocation-free (`test_tick_jitter_histogram`
    trap) and wait-free.
  - Synchro: no out-of-line hot-path calls added; metric/event behavior
    unchanged.
  - Virtual CAN driver: single `Impl` allocation replaces inline state; wait
    loop and endpoint semantics unchanged; CAN bridge/transport tests pass.
- Coverage tiers run sequentially with `-j 64`:
  - `scripts/validate.sh --tier coverage --j 64` (COM-free Debug, fault
    injection + gcov): 50/50 tests passed, total **27 019 / 27 945 = 96.7 %**
    lines, branch **15 281 / 17 667 = 86.5 %**, `app` 1 175 / 1 201 = 97.8 %,
    `exec` 4 779 / 4 971 = 96.1 %, test-only 1 file / 1 328 lines; coverage
    step 286 s, CTest 249.97 s; all existing per-module floors green (the
    tier's only red was the expected active-change architecture-facts gate and
    a clang-format finding fixed before the final pass).
  - `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
    scripts/validate.sh --tier coverage-com --j 64` (COM viewer-enabled Debug):
    156/156 tests passed, total **47 224 / 49 484 = 95.4 %** lines, branch
    **25 386 / 30 174 = 84.1 %**, `app` 1 991 / 2 041 = 97.6 %,
    `exec` 5 517 / 5 758 = 95.8 %, `com` 2 680 / 2 750 = 97.5 % (branch
    89.0 %), `synchro` 1 210 / 1 258 = 96.2 %, headless viewers `canview`
    89.7 %, `logview` 91.3 %, `videoview` 92.8 %, `tools` 94.0 %, `tools-hw`
    100.0 %; test-only 29 files / 7 604 lines; `coverage-com` step 517 s,
    CTest 444.80 s; all existing ratchet floors/exclusions unchanged and
    green.
- Full sequential eight-cell matrix
  (`NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64`) passed all eight cells with zero failures
  and only named pre-existing skips (`can_vcan_smoke`,
  `nexigen_install_surface_test` in COM-free cells): `debug-nocom` 134 / 132
  passed / 0 failed / 2 skipped (108 s), `debug-com` 241 / 240 / 0 / 1
  (301 s), `release-nocom` 134 / 132 / 0 / 2 (101 s), `release-com` 241 / 240 /
  0 / 1 (281 s), `tsan-nocom` 134 / 132 / 0 / 2 (199 s), `tsan-com` 241 / 240 /
  0 / 1 (470 s), `asan-nocom` 134 / 132 / 0 / 2 (215 s), `asan-com` 241 / 240 /
  0 / 1 (346 s). Two earlier matrix attempts hit the pre-existing
  `nexigen_tracing_tests` TSan timing flake (`collector.count == 3` and a
  600 s timeout) in `tsan-nocom`, unrelated to this change; the final run
  above passed `tsan-nocom` (199 s) and all remaining cells.
