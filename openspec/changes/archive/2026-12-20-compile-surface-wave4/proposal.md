# Proposal

## Why

`compile-surface-wave3` (ADR 0059), `measurement-hardening` (ADR 0060) and
`test-architecture-hygiene` (ADR 0061) closed the JSON-reach programme and made
timing measurements reproducible, but the next tier of heavy support headers is
still on the consumer path:

Current baseline on clean `HEAD` `133cfa5` (2026-12-20):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 524 requirements, 4 347 scenarios, 60 ADRs,
  339 archived changes.
- Build budget: `public_headers` 567, `header_ratio` 1.422 measured 1.421,
  `json_reach_share` 1.8 % (10/567), `json_direct_carriers` 8,
  `header_closure_over_50` 3, report-only `incremental_p95_ms` 728.4.
- Header-cost sample: 41 headers with protocol v1 (warmup + interleaved runs,
  `runs`/`spread_pct`); max median 1 594.0 ms, max p95 1 602.7 ms, worst
  spread 13.2 %. Top sampled headers:
  - `app/detail/application_impl_definitions.hpp` 1 594.0 ms, closure 148;
  - `app/detail/telemetry_core_impl.hpp` 942.8 ms, closure 94;
  - `synchro/sync_runner.hpp` 842.0 ms (closure 36, declaration surface) and
    its support `synchro/detail/sync_runner_impl.hpp` closure 100;
  - `synchro/sync_consumer.hpp` 835.5 ms and support `sync_consumer_impl.hpp`
    closure 92; `sync_generator_impl.hpp` closure 103;
  - `app/policies/iceoryx2_policy.hpp` 765.5 ms, closure 10; `com/pubsub/node.hpp`
    751.0 ms, closure 4; `app/detail/application_impl.hpp` 612.1 ms, closure 24;
  - residual audit headers: `exec/control/detail/execution_time_monitor.hpp`
    closure 55 (702.4 ms in ADR 0059), `exec/suite/detail/suite_runtime_state.hpp`
    closure 66 (771.7 ms in ADR 0059).

Root causes are concrete and partly non-template:

- `app/detail/application_supervision.hpp` (closure 40) is a non-template class
  carrying com/field/client/contracts/phm/sm includes into
  `application_impl_state.hpp` (closure 64), which feeds
  `application_impl_definitions.hpp` (closure 148). Unlike the public Policy
  templates, `ApplicationSupervision` has no template boundary forbidding a
  declaration surface with a compiled source-private implementation in the
  existing `src/app/` units.
- `telemetry_core_impl.hpp` (closure 94, 828 lines) mixes non-template support
  code (the signalfd `SignalWatcher`, bootstrap/forwarding adapters) with the
  Policy-templated runtime and pulls `runtime/worker_thread.hpp`, POSIX
  poll/signalfd headers and command-line/settings helpers into every custom
  policy TU. Non-template pieces can live in existing compiled units without a
  new `.cpp`.
- `synchro/detail/sync_{generator,consumer}_impl.hpp` include
  `metrics/detail/meter_impl.hpp` (closure 35) and construct concrete metric
  instruments inline in static `register_metrics` methods. Registration is
  non-template cold-path code and can move to an existing compiled synchro unit
  (`src/synchro/endpoint_stats.cpp` or equivalent) while keeping inline metric
  increments in the hot path.
- `exec/control/detail/execution_time_monitor.hpp` is a non-template class
  exposing `ThrottleTracker`, `ExecutionManagerMetrics` and `SuiteManifest`
  through its header; `suite_runtime_state.hpp` then inherits the closure and
  includes `ControlHost`/`ChildProcess`/`SuiteManifest` for a private runtime
  struct. Most of that can move behind a compiled implementation in existing
  `src/exec/` units.

`json_reach_share`/direct-carrier floors (1.8 % / 8), `header_closure_over_50`
(3 public headers) and the 8 intentional JSON keepers remain out of scope for
this wave; goal is to lower the heavy app/synchro/exec support closures and
sampled timing without growing the public surface or adding files.

## What Changes

- **App support declaration surfaces (no new header/source).**
  - Turn `app/detail/application_supervision.hpp` into a declaration surface:
    pimpl/store its implementation in existing `src/app/supervision_channels.cpp`
    (or another existing app unit proven by prototype); keep the same class
    methods, diagnostics and public/noexcept behavior; lazily allocate only on
    cold initialize if needed, with zero allocation on run/query/hot paths.
  - Trim `app/detail/telemetry_core_impl.hpp`: move non-template
    `SignalWatcher`/bootstrap/forwarder helpers out-of-line into existing app
    units where legal; keep Policy-templated runtime definitions, factory
    allocation count, signal ordering and signal watcher behavior identical.
    Prototype decides which includes can legally leave the support header
    without changing template semantics.
  - Serve `application_impl_state.hpp` / `application_impl_definitions.hpp`
    from the lighter supervision/telemetry headers; lower closure budgets and
    record exact measured closures and timing.
- **Synchro support compile cost (no new header/source).**
  - Move non-template `register_metrics` metric-creation bodies from
    `synchro/detail/sync_generator_impl.hpp` and `sync_consumer_impl.hpp` into
    existing compiled synchro unit(s), exposing small non-template registration
    helpers declared in the support headers; keep concrete metric pointers and
    inline increment paths unchanged for hot-path behavior/latency.
  - Remove `metrics/detail/meter_impl.hpp` (and any proven unnecessary direct
    includes) from the three synchro support headers; keep the public
    `synchro/*.hpp` declaration closures and all existing installed
    definitions-support registry entries unchanged. Update `SyncRunnerImpl`
    includes/forward declarations to stop transitively pulling avoidable
    headers; preserve allocation, clock-fault and wait behavior.
- **Exec support declaration surfaces.**
  - Convert `exec/control/detail/execution_time_monitor.hpp` to a declaration
    surface over a compiled implementation in existing
    `src/exec/control/execution_time_monitor.cpp` (or existing exec unit);
    keep `sample`, `record_tick_duration_us` wait-free/allocation-free and
    preserve metric/log thresholds, group probing and formatter/to_string text.
  - Trim `exec/suite/detail/suite_runtime_state.hpp` includes that exist only
    for the monitor's implementation (use forward declarations/lightweight
    types where legal); keep private runtime layout semantics and benchmark
    seam unchanged.
- **Budgets, samples, measurements and ADR 0062.**
  - Add/lower `cmake/header-closure-budget.tsv` rows for the touched support
    headers at measured values (targets: `application_impl_definitions.hpp`
    148 → ≤140, `telemetry_core_impl.hpp` 94 → measured/lower,
    `application_impl_state.hpp` 64 → ≤50,
    `application_supervision.hpp` 40 → ≤20,
    `synchro/detail/*_impl.hpp` 103/92/100 → ≤97/86/94,
    `execution_time_monitor.hpp` 55 → ≤45,
    `suite_runtime_state.hpp` 66 → ≤55). Do not lower budgets if the
    prototype cannot meet them; record the actual floor in ADR 0062.
  - Add the seven heavy support/private headers (`app/detail/application_impl_state.hpp`,
    `app/detail/application_supervision.hpp`,
    `exec/control/detail/execution_time_monitor.hpp`,
    `exec/suite/detail/suite_runtime_state.hpp`,
    `synchro/detail/sync_{generator,consumer,runner}_impl.hpp`) to
    `cmake/header-cost-sample.txt` (41 → 48 headers), update closure notes,
    re-measure `quality/header-cost.tsv` under the hardened protocol
    (`--runs 5 --warmup 1`, quiet host; graph metrics remain primary, timing is
    corroborating only under the 15 % unchanged-control drift rule); remeasure
    report-only `incremental_p95_ms` on a Clang build database if stable and
    update only that row. Keep all enforced build-budget rows unchanged.
  - Add ADR 0062 (`docs/adr/0062-compile-surface-wave4.md`) with baseline,
    prototype, exact before/after closure/median/spread tables, allocation and
    behavior evidence, residual floors and governing decisions; update
    `docs/agents/quality-gates.md` (sample count 48, support/closure notes),
    `docs/agents/architecture-rules.md` refinement log,
    `docs/architecture.md`, project overviews/brief, `quality/traceability.tsv`,
    `CHANGELOG.md`, and paired Russian `.doc` if edited. No spec delta; set
    `skip_specs: true` because no capability behavior changes.

## Capabilities

### Modified Capabilities

None. This is an internal compile-surface refactor of existing installed
definitions-support headers and private exec detail headers; existing
`app/compile-surface`, `synchro/{generator,consumer}`, `exec` and `packaging`
contracts are preserved (same headers, symbols, behavior and support registry).
`skip_specs: true` applies.

## Impact

- **Files:** `include/nexigen/app/detail/{application_supervision,
  application_impl_state,application_impl_definitions,telemetry_core_impl}.hpp`,
  existing `src/app/` units (`supervision_channels.cpp`, `telemetry_core.cpp`
  or equivalent), `include/nexigen/synchro/detail/sync_{generator,consumer,
  runner}_impl.hpp`, existing `src/synchro/` units (`endpoint_stats.cpp` or
  equivalent), `include/nexigen/exec/control/detail/execution_time_monitor.hpp`,
  `include/nexigen/exec/suite/detail/suite_runtime_state.hpp`, existing
  `src/exec/` units (`execution_time_monitor.cpp`/`suite_supervisor.cpp`),
  affected existing app/synchro/exec/compile-surface tests,
  `cmake/{header-closure-budget.tsv,header-cost-sample.txt}`,
  `quality/{header-cost.tsv,build-budget.tsv,traceability.tsv}`,
  `docs/adr/0062-compile-surface-wave4.md`, docs listed above, `CHANGELOG.md`.
  No files under `tests/com` or tool sources are affected.
- **No new files of installed/public surface:** no new headers, support
  headers, `.cpp`, modules, ranks, edges, targets, CLI tools or exclusions;
  `public_headers` 567, headers 620 (567 + 53), `source_cpp` 249,
  `json_reach_share` 1.8 %, `json_direct_carriers` 8, `header_closure_over_50` 3
  and the definitions-support registry 12 rows stay unchanged.
- **Behavior / performance:** diagnostics, formatter strings, signal order,
  rollback, metric values, synchro event phases, tick-jitter recording and
  probe behavior byte-identical; no hot-path allocations/locks added; cold-path
  pimpl construction may allocate once during initialization (prototype records
  exact count and preserves allocation-trap tests). Timing targets are
  measured with protocol v1 and recorded honestly; no timing-based budget gate
  is added.
- **Gates:** `check_header_closure`, `check_build_budget`, `check_json_free`,
  `check_public_surface`, `check_detail_privacy`, `check_definitions_support`,
  `check_layering`, `check_link_graph`, `check_rtti_policy`, `check_complexity`,
  `check_architecture_docs`, `check_traceability`, `check_docs_links`,
  `check_vocabulary`, `scripts/run-quality-gates.sh`, packaging smoke in both
  modes, `nexigen_configure_equivalence`, targeted app/synchro/exec suites,
  both canonical coverage tiers sequentially (`-j 64`), and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after this archive:** modules 19, headers 620 (567 public
  + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 524 and scenarios 4 347 unchanged; ADRs 60 → 61, archived changes
  339 → 340. (If applied after `test-architecture-hygiene`, refresh the
  `before`/`after` ADR/archive cells to its archived baseline as usual.)
