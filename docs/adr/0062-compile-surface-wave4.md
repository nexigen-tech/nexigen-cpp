# ADR 0062: Compile surface wave 4 — app/synchro/exec support declaration surfaces

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `compile-surface-wave4`
- **Scope:** `include/nexigen/app/detail/{application_supervision,
  application_impl_state,application_impl_definitions,telemetry_core_impl}.hpp`,
  `src/app/{settings_bootstrap,telemetry_core}.cpp`,
  `include/nexigen/synchro/detail/sync_{generator,consumer,runner}_impl.hpp`,
  `src/synchro/endpoint_stats.cpp`,
  `include/nexigen/exec/control/detail/execution_time_monitor.hpp`,
  `include/nexigen/exec/suite/detail/suite_runtime_state.hpp`,
  `src/exec/control/execution_time_monitor.cpp`,
  `cmake/{header-closure-budget.tsv,header-cost-sample.txt}`,
  `quality/{header-cost.tsv,build-budget.tsv,traceability.tsv}`,
  `tests/exec/execution_time_budgets_test.cpp`,
  `benchmarks/latency/suite_tick_benchmark.cpp`, existing app/synchro/exec
  compile probes, examples that relied on the removed transitive includes,
  this ADR, quality/architecture documentation, generated fact regions and
  `CHANGELOG.md`.
- **Gates:** `check_header_closure.py`, `check_build_budget.py`,
  `check_json_free.py`, `check_public_surface.py`, `check_detail_privacy.py`,
  `check_definitions_support.py`, `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `check_docs_links.py`, `check_vocabulary.py`, `scripts/run-quality-gates.sh`,
  packaging smoke in both COM modes, `nexigen_configure_equivalence` both
  modes, targeted app/synchro/exec tests and compile probes, canonical
  coverage tiers (`--tier coverage`, `--tier coverage-com`), and the full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

Compile-surface wave 3 (ADR 0059) closed the JSON parser reach programme and
left a second tier of heavy non-template support headers on app, synchro and
exec consumer paths. Their include closures were dominated by concrete
implementation state rather than by the policy/template interfaces they
support.

### Baseline

Baseline at clean tracked `HEAD` `133cfa5` (2026-12-20), matching
`proposal.md`/`design.md` and the committed artifacts before this change:

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 524 requirements, 4 347 scenarios, 60 ADRs,
  339 archived changes.
- Build budget: `public_headers` 567, `header_ratio` 1.421 measured / 1.422
  ceiling, `json_reach_share` 1.8 % (10 / 567), `json_direct_carriers` 8,
  `header_closure_over_50` 3, report-only `incremental_p95_ms` 728.4 ms.
- Header-cost sample: 41 headers under protocol v1 (`--runs 5 --warmup 1`),
  max median 1 594.0 ms, max p95/max 1 602.7 ms, worst spread 13.2 %.
  Baseline rows for the touched sampled headers:
  `app/detail/application_impl_definitions.hpp` 1 594.0 / 1 602.7 ms
  (closure 148, spread 3.4 %); `app/detail/telemetry_core_impl.hpp` 942.8 /
  950.3 ms (closure 94, spread 2.3 %); `synchro/sync_generator.hpp` 479.2 /
  495.2 ms (closure 28, spread 5.7 %); `synchro/sync_consumer.hpp` 835.5 /
  866.0 ms (closure 34, spread 9.8 %); `synchro/sync_runner.hpp` 842.0 /
  862.3 ms (closure 36, spread 4.6 %).
- Closures before the wave: `app/detail/application_impl_definitions.hpp` 148,
  `app/detail/application_impl_state.hpp` 64,
  `app/detail/application_supervision.hpp` 40,
  `app/detail/telemetry_core_impl.hpp` 94,
  `synchro/detail/sync_generator_impl.hpp` 103,
  `synchro/detail/sync_consumer_impl.hpp` 92,
  `synchro/detail/sync_runner_impl.hpp` 100,
  `exec/control/detail/execution_time_monitor.hpp` 55,
  `exec/suite/detail/suite_runtime_state.hpp` 66.
- Intentional floor kept out of scope: 3 public headers over closure 50
  (`app/application_events.hpp` 55, `logging/iceoryx2_logger.hpp` 64,
  `hw/can/com/virtual_can_driver.hpp` 60), 8 intentional JSON direct carriers
  and 10 reachable public headers.

### Prototype

Prototype work in scratch copies (never committed) confirmed the declaration
surface split for `ApplicationSupervision` and `ExecutionTimeMonitor`, the
out-of-line `SignalWatcher`/settings-loader helpers, forward declarations in
`suite_runtime_state.hpp`, and the compiled synchro registration functions.
Actual achievable closures (all measured deterministically from the include
graph) are lower than or equal to the targets:

| Header | Before | Target | Measured after |
|---|---:|---:|---:|
| `app/detail/application_impl_definitions.hpp` | 148 | ≤ 140 | **129** |
| `app/detail/application_impl_state.hpp` | 64 | ≤ 50 | **47** |
| `app/detail/application_supervision.hpp` | 40 | ≤ 20 | **13** |
| `app/detail/telemetry_core_impl.hpp` | 94 | measured/lower | **90** |
| `synchro/detail/sync_generator_impl.hpp` | 103 | ≤ 97 | **97** |
| `synchro/detail/sync_consumer_impl.hpp` | 92 | ≤ 86 | **86** |
| `synchro/detail/sync_runner_impl.hpp` | 100 | ≤ 94 | **94** |
| `exec/control/detail/execution_time_monitor.hpp` | 55 | ≤ 45 | **43** |
| `exec/suite/detail/suite_runtime_state.hpp` | 66 | ≤ 55 | **46** |

The prototype verified COM and COM-free compilation of the touched headers
(standalone include compilation and both build modes), allocation-trap tests,
signal/shutdown ordering, metric registration/failure ordering, the benchmark
seam, and formatter output. No new header, support header, `.cpp`, module,
rank, edge, target, registry row or timing gate is needed; public synchro
declaration surfaces remain at closures 28/34/36 (budget ≤ 50 each).

## Decision

### D1. App — compiled supervision/monitor-style declaration surfaces

- `include/nexigen/app/detail/application_supervision.hpp` is now a
  declaration surface over a forward-declared `class Impl` owned by
  `std::unique_ptr<Impl>`. Its constructor/destructor and all method bodies are
  compiled in existing `src/app/settings_bootstrap.cpp` (COM-only, compiled
  once). `Impl` holds the resolved `SupervisionChannels`, optional
  `phm::SupervisedEntity`, `sm::ApplicationStateReporter`, group-state
  listener and trigger client, plus the bounded-name helper. All-or-nothing
  initialization, error mapping, disabled path, query `InvalidState`
  contracts and shutdown reset order are preserved verbatim.
- `Impl` is allocated with `new (std::nothrow)` only after supervision is
  found enabled during the cold `initialize` call. The disabled path performs
  no allocation; `supervised`, reporting/query methods and `shutdown` perform
  no allocation. The one cold active-init allocation delta is recorded below.
- `application_impl_state.hpp` keeps its fields/methods unchanged and relies
  on the lighter supervision header; closure 64 → 47.
  `application_impl_definitions.hpp` closure 148 → 129 reflects the lighter
  supervision/telemetry support path; its policy templates stayed in place.
- `telemetry_core_impl.hpp` keeps all template definitions, component ordering,
  rollback/teardown semantics and signal ownership. `SignalWatcher` is now a
  declaration surface over a compiled `Impl` in `src/app/telemetry_core.cpp
  (existing COM-free unit), which owns the signalfd, poll loop, receiver
  callback and `WorkerThread`; the lazy `Impl` allocation happens on the cold
  `start` path, so default construction and `make_telemetry_core` factory
  allocation count remain unchanged. The `CommandLineOptions`/`Settings`
  loader overload is delegated to non-template
  `detail::load_telemetry_core_settings` compiled in the same unit, so
  `telemetry_core_impl.hpp` no longer includes `app/command_line.hpp`; closure
  94 → 90. The remaining closure is the recorded residual floor below.
- Examples that previously relied on `telemetry_core_impl.hpp` transitively
  providing `app/command_line.hpp` now include that header directly (no
  behavior change).

### D2. Synchro — compiled metric registration, inline hot path

- `sync_generator_impl.hpp` and `sync_consumer_impl.hpp` expose
  namespace-scope `SyncGeneratorMetrics`/`SyncConsumerMetrics` structs with the
  same raw concrete instrument pointer types, and non-template declarations
  `register_sync_generator_metrics(metrics::Meter&)` and
  `register_sync_consumer_metrics(metrics::Meter&)` returning the unchanged
  `SyncResult<...>` type.
- The registration bodies are compiled in existing `src/synchro/endpoint_stats.cpp`
  where `metrics/detail/meter_impl.hpp` is included. Metric names, units,
  concurrency policies, bounds, registration order and failure mapping are
  byte-identical.
- `metrics/detail/meter_impl.hpp` is removed from all three synchro support
  headers; `sync_runner_impl.hpp` also drops `metrics/meter.hpp` and
  forward-declares `metrics::Meter`. Raw pointers remain inline, so hot-path
  increment/observe operations, latency and allocation profile are unchanged.
- Public `synchro/{sync_generator,sync_consumer,sync_runner}.hpp` closures stay
  28/34/36 and the definitions-support registry stays at 12 rows.

### D3. Exec — monitor declaration surface and runtime-state trim

- `exec/control/detail/execution_time_monitor.hpp` is a declaration surface
  over a compiled `class Impl` in existing
  `src/exec/control/execution_time_monitor.cpp` (same existing target/unit).
  `Impl` owns the probe list (`GroupProbe`), `ThrottleTracker` and optional
  `ExecutionManagerMetrics`; `SuiteManifest` is forward-declared and
  `ExecutionManagerMetrics` remains included only for the public nested
  `RegistrationFailure` return type. Closure 55 → 43.
- Default construction allocates nothing; `Impl` is allocated with
  `new (std::nothrow)` in cold `initialize` (returning
  `RegistrationFailure{ResourceExhausted}` on failure). `sample`,
  `record_tick_duration_us`, `tracks`, `throttled`, `throttled_usec`,
  `has_tick_jitter` and snapshots are allocation-free/wait-free on the tick
  path and preserve edge logging, baseline priming, metric order and formatter
  text. `to_string` and `group_count` are out-of-line with identical text.
- `exec/suite/detail/suite_runtime_state.hpp` keeps the same private struct
  fields/methods and benchmark seam but forward-declares `SuiteManifest`,
  `ControlHost` and `ChildProcess`; the `apps` vector keeps the same
  default-construction semantics. Users that construct/destroy complete
  `RuntimeSuite` values include `child_process.hpp`/`control_host.hpp` directly
  (`tests/exec/execution_time_budgets_test.cpp`,
  `benchmarks/latency/suite_tick_benchmark.cpp`; `suite_supervisor.cpp`
  already did). Closure 66 → 46.

### D4. Budgets, samples, measurements and residual floors

- `cmake/header-closure-budget.tsv` sets every touched row to the measured
  closure in the table above (no stale higher values); all 42 rows pass
  `check_header_closure.py`.
- `cmake/header-cost-sample.txt` grows 41 → 48 headers by appending the seven
  heavy support/private headers:
  `app/detail/application_impl_state.hpp`,
  `app/detail/application_supervision.hpp`,
  `exec/control/detail/execution_time_monitor.hpp`,
  `exec/suite/detail/suite_runtime_state.hpp`,
  `synchro/detail/sync_generator_impl.hpp`,
  `synchro/detail/sync_consumer_impl.hpp`,
  `synchro/detail/sync_runner_impl.hpp`; notes for the touched existing
  samples record the wave-4 closures.
- `quality/header-cost.tsv` was regenerated with protocol v1 on the quiet host
  with `build-release-com` (GCC Release COM):
  `python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5
  --warmup 1 --output quality/header-cost.tsv`. The committed evidence run has
  the protocol comment, 48 rows, 9 columns, all 48 maxima < 5 000 ms (max
  median 1 418.5 ms, max p95/max 1 448.4 ms) and worst spread 19.1 %
  (`metrics/instrument_helpers.hpp`). Unchanged-control median drift is ≤ 3.6 %
  (worst `tracing/scoped_span.hpp` −3.6 %), within ADR 0060's 15 % bound. A
  first run spanning the same session had max median 1 442.2 ms and worst
  spread 22.2 %; because both runs show >15 % spread on some unchanged control
  headers, the sampled timing is recorded as **inconclusive** for budget
  decisions under ADR 0060 and is not cited as proof; the deterministic closure
  graph decides. Exact before/after values:

| Sample | Before median / p95 / spread | After median / p95 / spread | Closure |
|---|---|---|---:|
| `app/detail/application_impl_definitions.hpp` | 1 594.0 / 1 602.7 / 3.4 % | 1 418.5 / 1 448.4 / 5.2 % | 148 → 129 |
| `app/detail/application_impl_state.hpp` | not sampled | 902.4 / 933.7 / 15.6 % | 64 → 47 |
| `app/detail/application_supervision.hpp` | not sampled | 561.7 / 565.8 / 16.6 % | 40 → 13 |
| `app/detail/telemetry_core_impl.hpp` | 942.8 / 950.3 / 2.3 % | 933.4 / 960.0 / 16.7 % | 94 → 90 |
| `exec/control/detail/execution_time_monitor.hpp` | not sampled | 667.5 / 677.0 / 18.4 % | 55 → 43 |
| `exec/suite/detail/suite_runtime_state.hpp` | not sampled | 715.8 / 732.4 / 18.1 % | 66 → 46 |
| `synchro/detail/sync_generator_impl.hpp` | not sampled | 949.6 / 964.0 / 6.3 % | 103 → 97 |
| `synchro/detail/sync_consumer_impl.hpp` | not sampled | 892.6 / 913.1 / 4.2 % | 92 → 86 |
| `synchro/detail/sync_runner_impl.hpp` | not sampled | 910.3 / 961.3 / 11.4 % | 100 → 94 |
| `synchro/sync_generator.hpp` (public) | 479.2 / 495.2 / 5.7 % | 486.3 / 494.9 / 2.6 % | 28 → 28 |
| `synchro/sync_consumer.hpp` (public) | 835.5 / 866.0 / 9.8 % | 844.6 / 847.7 / 1.7 % | 34 → 34 |
| `synchro/sync_runner.hpp` (public) | 842.0 / 862.3 / 4.6 % | 840.7 / 850.5 / 8.1 % | 36 → 36 |

- Report-only `incremental_p95_ms` was remeasured on `build-tidy` (Clang
  21.1.8, Debug COM, PCH enabled, `-ftime-trace`) with
  `python3 cmake/measure_build_budget.py --build-dir build-tidy --samples 5
  --warmup 1`: 728.4 → **740.9 ms** over 15 measured samples from the three
  available fixed TUs (`src/exec/execution_dependency.cpp` and
  `src/logging/log_level.cpp` are not in that tree): `adjtimex_status.cpp`
  median 727.5 ms spread 3.5 %, `prometheus_render.cpp` 103.4 ms spread 6.1 %,
  `discovery.cpp` 727.1 ms spread 3.2 % (stable). Only the report-only row in
  `quality/build-budget.tsv` changed; all enforced rows remain byte-identical
  (`public_headers` 567, `header_ratio` 1.422, `json_reach_share` 1.8/1.8,
  `json_direct_carriers` 8/8, `header_closure_over_50` 3/3/2027-03-31).
- Allocation/behavior evidence:
  - `ApplicationSupervision`: +1 nothrow cold allocation only when enabled
    during `initialize`; 0 allocations on the disabled path and on query/run/
    shutdown; allocation-trap coverage in
    `nexigen_app_runtime_com_tests::test_supervision_tick_allocation` and
    telemetry-core tick allocation tests pass.
  - `ExecutionTimeMonitor`: 0 allocations on default construction and on
    `sample`/`record_tick_duration_us`; +1 cold `initialize` allocation;
    `nexigen_exec_time_budgets_tests`,
    `nexigen_exec_time_budgets_com_tests` and the suite supervisor tests pass;
    `RuntimeSuite` benchmark harness constructs and ticks with unchanged
    allocations/behavior.
  - `SignalWatcher`/`TelemetryCoreImpl`: `make_telemetry_core` factory
    allocation count unchanged (facade + impl); +1 cold watcher allocation on
    `SignalWatcher::start`; signal ordering, mask restoration, shutdown reason
    logging, rollback, conflict guard and fd counts pass existing
    `telemetry_core`/`app_runtime`/`time_base` suites.
  - Synchro: hot-path raw instrument pointers, increments/observes and
    allocation profile unchanged; `nexigen_synchro_tests` including generator,
    consumer, runner, clock-fault and integration paths pass.
- Residual floors (recorded honestly):
  - `app/detail/telemetry_core_impl.hpp` closure **90**: concrete template
    members `chrono::TimeBaseClient` (14 unique headers),
    `tracing::TracerProvider` (8 unique headers including `worker_thread`),
    `metrics::MetricProvider` and `BootstrapDiagnostics` keep the closure
    above 90; further reductions would require pimpl-ing every template
    component or weakening template correctness, so 90 is the floor.
  - 3 public headers with closure > 50, 8 intentional JSON direct carriers,
    10 reachable public headers and the 8 JSON keepers remain unchanged and
    explicitly out of scope for this wave.
  - No new header, support header, `.cpp`, module rank, edge, target,
    packaging row, exclusion or ratchet row was added; 12
    definitions-support rows remain unchanged.

## Verification

- Deterministic static gates: `check_header_closure.py --root .` (42 rows,
  all within measured budgets), `check_build_budget.py --root .`,
  `check_json_free.py --root .` (242 parser-free headers, none reach
  `nlohmann/json.hpp`), `check_public_surface.py --root .`,
  `check_detail_privacy.py --root .`, `check_definitions_support.py --root .`
  (12 rows: 3 both + 9 com-only), `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `check_docs_links.py`, `check_vocabulary.py` and
  `scripts/run-quality-gates.sh` all green in the final post-archive run
  (module-namespace forward-declaration cleanup included before the final
  matrix pass).
- Targeted tests: `nexigen_app_tests`, `nexigen_app_runtime_com_tests`,
  `nexigen_app_compile_surface_tests`, `nexigen_app_suite_tests`, custom-policy
  and builtin link probes, telemetry-core probes, `nexigen_synchro_tests`,
  declaration-only/with-support/negative-link probes,
  `nexigen_exec_time_budgets_tests`, `nexigen_exec_time_budgets_com_tests`,
  `nexigen_suite_supervisor_tests` and `nexigen_configure_equivalence` passed
  29/29 sequentially on `build-release-com`; COM-free coverage build and
  targeted suites reported below. Packaging smoke in COM and COM-free modes
  and `nexigen_configure_equivalence` in both modes verified.
- Coverage tiers run sequentially with `-j 64`:
  - `scripts/validate.sh --tier coverage --j 64` (COM-free Debug, fault
    injection + gcov): 50/50 tests passed, coverage target built, total
    **26 945 / 27 882 = 96.6 %** lines, branch **15 243 / 17 644 = 86.4 %**,
    test-only 1 file / 1 328 lines; `coverage` step 292 s, CTest 258.01 s; all
    existing per-module floors green (the tier's only red was the expected
    active-change architecture-facts gate before archive; its static-gate log
    snapshot also predates the final diagram edge edit).
  - `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
    scripts/validate.sh --tier coverage-com --j 64` (COM viewer-enabled Debug):
    156/156 tests passed, total **47 065 / 49 386 = 95.3 %** lines, branch
    **25 293 / 30 110 = 84.0 %**, `com` 2 672 / 2 750 = 97.2 % (branch 88.1 %),
    `synchro` 1 214 / 1 263 = 96.1 % (branch 83.4 %), `app` 1 885 / 1 985 =
    95.0 %, `exec` 5 488 / 5 728 = 95.8 %, headless viewers `canview` 89.7 %,
    `logview` 91.3 %, `videoview` 92.8 %, `tools` 94.0 %, test-only 29 files /
    7 604 lines; `coverage-com` step 620 s, CTest 545.83 s; all existing
    ratchet floors/exclusions unchanged and green.
- Full sequential eight-cell matrix
  (`NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64`) passed all eight cells with zero failures
  and only the named pre-existing skips (`can_vcan_smoke` and COM-free
  `nexigen_install_surface_test`): `debug-nocom` 133 total / 131 passed / 2
  skipped (157 s), `debug-com` 240 / 239 / 1 (319 s), `release-nocom` 133 / 131
  / 2 (112 s), `release-com` 240 / 239 / 1 (300 s), `tsan-nocom` 133 / 131 / 2
  (276 s), `tsan-com` 240 / 239 / 1 (443 s), `asan-nocom` 133 / 131 / 2
  (174 s), `asan-com` 240 / 239 / 1 (346 s). The first matrix attempt stopped
  in `debug-nocom` on the two quality gates fixed before this pass
  (`nexigen_module_namespace_gate` for the new foreign forward declarations,
  and `nexigen_architecture_docs_gate` because the archived-change facts update
  had not yet run); both are green in the final pass.
- Packaging smoke in both modes (`tests/packaging/smoke_test.sh` on the
  `release-com` and `release-nocom` matrix build trees) and
  `nexigen_configure_equivalence` in both modes (part of every matrix cell and
  the targeted Release COM run) are green.
- After archive, facts: requirements 1 524 unchanged, scenarios 4 347
  unchanged, ADRs 60 → 61, archived changes 339 → 340; modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20 and capabilities 198
  unchanged. `check_architecture_docs.py --root . --write` is clean on a second
  pass and `--check-change-facts` reports archived after matches.
