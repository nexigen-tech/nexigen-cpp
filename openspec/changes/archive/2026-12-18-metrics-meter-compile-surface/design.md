# Design

## Context

See `proposal.md` — Why. Measured facts at the start of this change (2026-12-17, clean tree at
`665a5f4`):

- Current facts: 19 modules, 616 headers (`567` public + `49` detail), 247 `src/` `.cpp`,
  capabilities `196`, requirements `1503`, scenarios `4285`, ADRs `48`, archived_changes `316`.
- `quality/header-cost.tsv` heavy rows (3-run median / p95, release flags):
  `app/detail/application_impl_definitions.hpp` **4536.1 / 4564.0 ms**,
  `metrics/meter.hpp` **3269.9 / 3300.6 ms**, `metrics/metric_snapshot.hpp`
  908.6 / 932.2 ms, `metrics/metric_provider_config.hpp` 545.0 / 549.5 ms. ADR 0047 records
  same-session measurements of `app/detail/telemetry_core_impl.hpp` ~3887 ms and
  `metrics/meter.hpp` 3162–3270 ms.
- Header closure counts from `cmake/header_graph.py`:
  `metrics/meter.hpp` **35** (28 metrics + 6 core + 1 chrono headers),
  `metrics/metric_provider.hpp` **48** (31 metrics + 13 core + 3 runtime + 1 chrono),
  `metrics/metric_snapshot.hpp` 18,
  `metrics/counter.hpp`/`gauge.hpp`/`explicit_histogram.hpp`/`exponential_histogram.hpp` 25,
  `metrics/descriptive_statistics.hpp` 26, `metrics/state_gauge.hpp` 23,
  `metrics/metric_identity.hpp` 0, `metrics/policy_enums.hpp` 7,
  `app/detail/telemetry_core_impl.hpp` **126** (36 metrics, 24 core, 21 chrono, 20 tracing,
  12 app, 7 logging, 6 runtime), `app/detail/application_impl_definitions.hpp` **180**,
  `app/application.hpp` 25, `app/telemetry_core.hpp` 15.
- `metrics/meter.hpp` is 342 lines and includes all concrete instrument headers
  (`counter.hpp` 385, `gauge.hpp` 452, `state_gauge.hpp` 526, `descriptive_statistics.hpp`
  552, `explicit_histogram.hpp` 724, `exponential_histogram.hpp` 1144) plus
  `metric_snapshot.hpp` (an umbrella of 7 value-type headers), `core/result.hpp`,
  `core/concepts/meter_concept.hpp` and `policy_enums.hpp`; it defines `MeterPasskey`,
  `Meter`, the six creation-template declarations, concept `static_assert`s and the
  `std::formatter<MeterPasskey>` specialization. `Meter::create_instrument` and all six
  `create_*` template bodies are defined at the bottom of `metrics/metric_provider.hpp`
  (lines ~515–664), which includes `meter.hpp`, `metric_snapshot.hpp`, `metric_provider_config.hpp`,
  `instrument_helpers.hpp`, `core/sink_binding.hpp`, `runtime/worker_thread.hpp`,
  `runtime/thread_management.hpp`, `nlohmann/json_fwd.hpp` and standard mutex/thread/atomic/
  condition-variable headers. `MetricProvider` currently stores all config, kind pools,
  aligned block pointers, meter/record buffers, three mutexes, condition variable, liveness/
  seal atomics and `WorkerThread<Body>` inline in the header (664 lines); non-template
  methods are already compiled in `src/metrics/provider.cpp`; `worker_thread_report()` is
  inline returning `runtime::ThreadApplyReport`.
- `src/metrics/CMakeLists.txt` currently owns 40 public `FILE_SET HEADERS` plus 10 private
  `detail/` headers; `src/metrics/instrument_assertions.cpp` includes all instrument headers
  and `meter.hpp` and owns size/access `static_assert`s. `CMakeLists.txt` installs the eight
  documented `app/detail/` support headers; packaging smoke and install-surface tests
  explicitly allowlist exactly those eight, with two COM-free and six COM-only.
- In-tree `metrics/meter.hpp` consumers (files including it): `include/nexigen/app/detail/
  {application_instruments_definitions,iceoryx2_policy_impl,policies_impl,telemetry_core_impl}.hpp`,
  `include/nexigen/exec/control/execution_manager_metrics.hpp`,
  `include/nexigen/metrics/metric_provider.hpp`, `include/nexigen/synchro/sync_{consumer,
  generator,runner}.hpp`, `src/canopen/observability/detail/runtime_metrics.cpp`,
  `src/metrics/provider.cpp`/`instrument_assertions.cpp`, `tests/metrics/*`,
  `tests/synchro/synchro_test_support.hpp`, `tests/canopen/observability/
  observability_test_support.hpp`, all six `examples/metrics/*.cpp` and
  `examples/diagnostics/ex_stopwatch_histogram.cpp`. `metric_provider.hpp` is included by
  metrics provider/settings/snapshot units, app telemetry_core_impl, tests/app, tests/metrics,
  tests/synchro, tests/canopen and `tests/packaging/consumer/main.cpp`.
- `openspec/specs/metrics/metric-provider/spec.md` defines the factory/registry/provider
  behavior but has no compile-surface requirement; `openspec/specs/packaging/spec.md` now
  names the eight existing support headers; `docs/agents/architecture-rules.md` rules 1.7,
  3.6, 7.2/7.5 define the declaration-surface/definitions-support pattern; ADR 0047 records
  the `telemetry_core_impl.hpp` 126-header floor as the accepted follow-up for this change.
- No concurrent/atomic hot-path behavior is changed; `MetricProvider` state already contains
  mutexes/condition-variable/worker but all its runtime mutation stays cold path; the
  `alignas(64)`/single-block registry layout and zero-allocation creation/harvest contract
  remain invariants to preserve and test.

## Goals / Non-Goals

**Goals:**

- Make `metrics/meter.hpp` a lightweight public declaration surface (target closure ≤ 20,
  median ≥ 60 % lower from 3269.9 ms) and `metrics/metric_provider.hpp` a declaration surface
  over opaque state (target closure ≤ 30 from 48, sampled median materially lower).
- Move concrete instrument headers and `Meter` factory template definitions into an installed
  definitions-support header `include/nexigen/metrics/detail/meter_impl.hpp` (target closure
  ≤ 60), installed in both COM modes as the ninth documented support header, outside public
  `FILE_SET HEADERS`; update all in-tree consumers and package consumers/probes accordingly.
- Reduce the `telemetry_core_impl.hpp` floor via the lighter metrics declarations plus any
  legal declaration/include cleanup: target closure ≤ 105 (from 126) and median ≥ 20 % lower;
  lower `application_impl_definitions.hpp` closure ≤ 160 (from 180) and median ≥ 15 % lower
  (the ADR 0047 missed target), with no sampled-header regressions.
- Keep public header count 567, no new modules/ranks/edges/targets and no new `.cpp`
  (`source_cpp` 247); total headers 616 → 617 (detail 49 → 50), `metrics` headers +1, support
  set 8 → 9; preserve all APIs, diagnostics, JSON, affinity/quiescence and zero-allocation
  creation/harvest semantics; record honest actual results and budget updates in ADR 0050.

**Non-Goals:**

- No change to metric behavior, telemetry protocol, snapshot/JSON formatting, sink interfaces,
  wire/payload layout, logging/tracing/chrono behavior, or public signatures; no new
  public header; no change to `app/application.hpp` 25 closure or app policy frontends.
- Do not add target/source-local RTTI overrides or weaken RTTI policy (ADR 0048); do not relax
  `quality/build-budget.tsv` ceilings without an ADR-backed row; do not change the
  `quality/header-cost.tsv` sample methodology/flags or release-bar hard bound.
- Do not split unrelated `exec`/`hub`/GUI modules or change metrics runtime architecture beyond
  the declaration/definitions seam and opaque provider state; no behavior change in provider
  worker startup/shutdown, affinity, diagnostics, quiescence or allocation count during
  creation/harvest.
- Do not force a compile-cost number by hiding necessary includes or weakening tests; if the
  prototype shows a floor cannot meet a target, record the measured limit and stop/record why
  (as ADR 0047 did for the earlier missed target) instead of adjusting budgets downward.

## Decisions

### D1. `metrics/meter.hpp` declaration surface and `metrics/detail/meter_impl.hpp` support

- `include/nexigen/metrics/meter.hpp` keeps `MeterPasskey` (private ctor/friend `Meter`,
  `to_string`), free `to_string`, `Meter` (deleted copy/move, `identity()`, `to_string()`,
  six `create_*` template declarations with policy/value template parameters and defaults,
  private `create_instrument` declaration, friend `MetricProvider`), free `to_string`,
  `std::formatter<MeterPasskey>` and `core::concepts` usage claims (declarations only).
  Replace concrete instrument includes with forward declarations of the six class templates
  (`template <ConcurrencyPolicy, AccessPolicy, ResetPolicy> class Counter;`, similarly
  `StateGauge`, `DescriptiveStatistics`, `ExplicitBucketHistogram`, `ExponentialHistogram`;
  `template <typename, ConcurrencyPolicy, AccessPolicy, ResetPolicy> class Gauge;` — no
  duplicate default template arguments; the creation declarations pass their policy/value
  parameters explicitly). Include only lightweight headers required for declarations
  (`metric_identity.hpp`, `policy_enums.hpp`, `core/result.hpp`, `core/concepts/meter_concept.hpp`
  and needed standard headers); `Meter::to_string()` may stay inline if it only uses lightweight
  identity helpers, otherwise move its body to the support header/compiled path without
  changing output. Move the concept `static_assert`s that require complete instruments
  (`CounterLike`/`GaugeLike`/`StateGaugeLike`/`DescriptiveStatisticsLike`/`HistogramLike` for
  `Counter<>` etc.) to `src/metrics/instrument_assertions.cpp` or the support header, keeping
  the same compile-time guarantees.
- New `include/nexigen/metrics/detail/meter_impl.hpp` (COM-free, installed in both COM modes,
  documented definitions support, not public API) includes concrete instrument headers and the
  provider declaration/private access needed; defines `Meter::create_instrument` and all six
  `Meter::create_*` template bodies verbatim from `metric_provider.hpp` (same `MetricKind`
  values, bounds validation, scale validation, placement construction with `MeterPasskey`,
  identity wiring, error codes, lock/publication ordering). Consumers calling any
  `Meter::create_*` include this header; declaration-only consumers keep using `meter.hpp`.
  Instrument constructors and public signatures remain unchanged; `MeterPasskey` stays
  constructible only by `Meter`.
- Compile-surface probes: a declaration-only TU includes `metrics/meter.hpp` (and optionally
  `metric_provider.hpp`) and compiles/links without the support header (for example
  `Meter*`/`identity`/`to_string` usage); a creation TU including only the declaration headers
  and calling `create_counter` fails diagnosably (compile/link undefined template reference);
  adding `metrics/detail/meter_impl.hpp` makes it compile/link and run. Add/register these
  under `tests/metrics/`/`tests/CMakeLists.txt` in the existing probe style and add a
  packaging consumer `metrics_meter.cpp` that includes `nexigen/metrics/detail/meter_impl.hpp`
  from an installed package and creates a counter/gauge/histogram. Update all in-tree
  instrument-creating consumers/examples/tests to include the support header; update docs/
  examples that show Meter creation.

### D2. `metrics/metric_provider.hpp` declaration surface over opaque state

- `include/nexigen/metrics/metric_provider.hpp` keeps the full public `MetricProvider` API,
  `worker_stack_size`, deleted copy/move, templated sink constructors and
  `bind_diagnostics(L&)` template (they build `core::SinkBinding<MetricBatchSnapshot>`/
  `core::DiagnosticBinding` and delegate to a private non-template constructor/method in
  `provider.cpp`), and exposes non-template control/inspect declarations. Replace all inline
  state (config copy, kind pools/block pointers, meter/record/occupied arrays, three mutexes,
  condition variable, liveness/seal/harvest error atomics, `WorkerThread<Body>`, desctructor
  body) with an opaque pointer to `detail::MetricProviderImpl` (forward-declared; definition
  remains in `src/metrics/provider.cpp` or a private non-installed detail header used only by
  metrics sources). The header includes only what its declarations/template constructors need:
  `metric_provider_config.hpp`, `metric_batch_snapshot.hpp` (or minimal record/batch types),
  `core/{result,diagnostic_binding,sink_binding}.hpp`, `concepts/metric_sink_concept.hpp`,
  `core/concepts/diagnostic_logger_concept.hpp`, lightweight meter declaration/forward
  declarations and standard headers; remove `<array>`, `<atomic>`, `<condition_variable>`,
  `<mutex>`, `<thread>`, `runtime/{thread_management,worker_thread}.hpp`,
  `instrument_helpers.hpp`, `metric_snapshot.hpp` umbrella and concrete instrument includes
  from the public declaration where the prototype confirms declarations only need lighter
  types. Public methods returning `ThreadApplyReport` may forward-declare/retain only the
  minimal type needed; keep declarations legal and standalone-compilable.
- Define `detail::MetricProviderImpl` and all non-template `MetricProvider` methods in
  existing `src/metrics/provider.cpp` (constructor/destructor, `get_meter`, `collect_now`,
  `find_metric`, `flush`, `bind_diagnostics`, `harvest_status`, `quiesce`,
  `startup_status`, `to_string`, `harvest_loop`, `KindPool`/slot helpers, `snapshot_locked`,
  etc.). No new `.cpp` unit is required (`source_cpp` stays 247); if implementation proves a
  separate compiled unit is needed, update facts and ADR/budget accordingly only with
  rationale.
- Allocation/lifetime contract: provider construction remains cold path; keep the existing
  one aligned registry block layout/capacity math/alignment and destruction order (instruments,
  meters, worker stop/join, sink flush, block release) inside `MetricProviderImpl`. An opaque
  state object allocated once at provider construction (or embedded in the same
  construction path) must not add any allocation to `get_meter`, any `Meter::create_*`,
  `collect_now`, harvest, or hot recording paths; verify with existing allocation-trap tests
  and add an explicit construction/allocation regression test if needed (record exact
  construction allocation count behavior in ADR). Keep the `alignas(64)` registry/instrument
  alignment and `std::atomic`/mutex/condition-variable lock order (`delivery -> registry`,
  wake mutex separate) unchanged.
- Template `Meter::create_instrument` definitions in `meter_impl.hpp` need private provider
  registry access. Keep it narrow and encapsulated: declare private non-template helper
  methods on `MetricProvider` (or a `detail` accessor/friend-only interface) in
  `metric_provider.hpp` that are defined in `provider.cpp` and operate on
  `MetricProviderImpl`, and allow the support header to invoke the existing
  reserve/construct/publish sequence with a construction callback while preserving the
  registry mutex hold and publication ordering. Do not expose `MetricProviderImpl`/registry
  layout in any installed header. Keep the `MeterPasskey`/friend and public signatures
  unchanged.

### D3. Telemetry floor reduction and compile-surface budgets

- With `meter.hpp` + `metric_provider.hpp` declared lightweight, `telemetry_core_impl.hpp`
  should no longer transitively include concrete instrument/template headers; it still needs
  `MetricProvider` complete type for its `std::optional<MetricProvider> metrics_` member and
  provider method calls (class declaration is complete; state is pimpl) and `Meter` declaration
  for `meter()`. Audit remaining heavy metrics includes in `telemetry_core_impl.hpp` (for
  example `metrics_settings.hpp` currently includes `json_file_metric_sink.hpp`; if
  `telemetry_core_impl` only consumes `settings.metrics.options`/`Settings`, consider a
  legal lightweight include/forward-declaration split in `metrics_settings.hpp` or keep only
  the necessary include and record it) without changing `metrics_settings` API/behavior.
  Prototype must measure actual closure and median for
  `telemetry_core_impl.hpp` and `application_impl_definitions.hpp`; target closure
  `telemetry_core_impl.hpp` ≤ 105 (from 126), `application_impl_definitions.hpp` ≤ 160 (from
  180), median reductions ≥ 20 % / ≥ 15 % respectively. If legal include cleanup cannot reach
  a target, record the measured floor and rationale in ADR 0050 and stop; do not hide includes
  or lower budgets below measured.
- Update `cmake/header-closure-budget.tsv`: add rows for `metrics/meter.hpp` (target ≤20),
  `metrics/metric_provider.hpp` (≤30), `metrics/detail/meter_impl.hpp` (≤60), add a row for
  `app/detail/telemetry_core_impl.hpp` (≤105 target / measured), lower
  `app/detail/application_impl_definitions.hpp` budget 180 → measured (≤160 target); keep all
  existing rows passing. Update `cmake/header-cost-sample.txt` to add
  `metrics/metric_provider.hpp` and `app/detail/telemetry_core_impl.hpp` as recorded heavy
  samples (update `docs/agents/quality-gates.md` sample count if it names the fixed count;
  currently 30 headers → 32) and re-measure `quality/header-cost.tsv` with
  `cmake/measure_header_cost.py` on a release build (`--runs 3`), recording before/after
  closure/median/p95 for `metrics/meter.hpp`, `metrics/metric_provider.hpp`,
  `metrics/detail/meter_impl.hpp`, `app/detail/telemetry_core_impl.hpp`,
  `app/detail/application_impl_definitions.hpp` and confirming other sampled headers do not
  regress beyond normal run drift. Do not change the release-bar hard bound or sample flags.
- Public headers stay 567; total headers 616 → 617 (`detail` 49 → 50; `metrics` headers
  +1); `source_cpp` 247; no module/rank/edge/target changes; `header_closure_over_50` stays
  ≤ 6; `json_reach_share`/`json_direct_carriers` unchanged (no parser includes added; the
  new support header includes no JSON parser; check `check_json_free`). `quality/build-budget.tsv`
  rows should not need relaxation; if any measured metric genuinely changes, follow ADR 0049
  (no silent ceiling increase; ADR 0050 must name it if relaxed).

### D4. Packaging/install/docs/spec synchronization

- Add `include/nexigen/metrics/detail/meter_impl.hpp` to `src/metrics/CMakeLists.txt` as a
  private source (not public `FILE_SET HEADERS`), and to root `CMakeLists.txt` install rules
  in both COM modes under `include/nexigen/metrics/detail` (install(FILES ... DESTINATION
  .../metrics/detail)). Update:
  - `tests/packaging/smoke_test.sh`: allow nine documented support headers; `metrics/detail/
    meter_impl.hpp` must be present in both COM and COM-free installs; only documented details
    allowed; existing installed-public-header count/self-compilation checks still pass;
  - `tests/quality/install_surface_test.py`: `DEFINITIONS_SUPPORT` set adds
    `nexigen/metrics/detail/meter_impl.hpp` and comment names the ninth/both-modes header;
  - `tests/packaging/consumer/` adds a `metrics_meter.cpp` consumer/target linking
    `nexigen::metrics` and using installed `metrics/detail/meter_impl.hpp` (create counter,
    gauge, histogram; print/return checks), wired into target build list in consumer
    CMake/smoke test;
  - `docs/agents/architecture-rules.md` rules 3.6 and 7.2 (support-header list/pattern; nine
    support headers, three COM-free in both modes + six COM-only; declaration-surface examples)
    plus Refinement log line; `docs/agents/quality-gates.md` Detail privacy/packaging support
    notes and header-cost sample count if changed; `docs/architecture.md` metrics module
    declaration/support note; `docs/adr/0050-metrics-meter-compile-surface.md`;
  - `openspec/specs/metrics/metric-provider/spec.md` ADDED requirement + scenarios;
    `openspec/specs/packaging/spec.md` MODIFIED requirement/scenarios for nine support
    headers (delta in this change; syncs on archive).
- Update `quality/traceability.tsv` notes/test lists for `metrics/metric-provider` with any new
  probe/consumer/test identifiers (maintain existing row; no capability count change).
  `CHANGELOG.md` entry; facts after archive: add 1 requirement + 4 scenarios in metrics spec
  (packaging modification keeps counts), add ADR 0050 and archive directory, add one detail
  header: expected `requirements 1503 -> 1504`, `scenarios 4285 -> 4289`, `adrs 48 -> 49`,
  `archived_changes 316 -> 317`, `headers_total 616 -> 617`, `headers_detail 49 -> 50`,
  `headers_public 567` unchanged, `src` cpp `247` unchanged, modules `19`, capabilities `196`.
- No include-header Doxygen omission: update Doxygen comments in touched/added headers and
  public `meter.hpp`/`metric_provider.hpp`; no Mermaid edge/node changes (no module graph
  change), but update `docs/architecture.md` metrics section text if declaration/support
  terminology changes and refresh facts via `--write` after archive.

### D5. Verification and archive

- Targeted before full matrix: build/tests for `nexigen_metrics_tests`, all metrics
  compiled-unit/instrument assertions, `nexigen_app_tests`, telemetry core probes/custom
  policy consumers, compile-surface positive/negative probes, packaging smoke in COM and
  COM-free, examples using Meter, allocation-trap tests (`meter_test`, `metric_provider_test`,
  `counter_test`, etc.), `nexigen_configure_equivalence` (both COM modes; configure baseline
  fixtures may need regeneration if source ownership changes? header is PRIVATE source added to
  metrics target, configure baseline dumps include SOURCES maybe fixtures need update if
  private source list changes! Check `ConfigureBaseline` captures SOURCES property including
  private source lists; task update COM/COM-free fixtures or verify; likely need regenerate or
  update if `SOURCES` includes header path? Existing configure fixtures list app support
  private headers, so adding metrics support private header changes sources row in both
  fixtures; update both fixtures accordingly and verify configure equivalence). `nexigen_rtti_gate`
  in COM/COM-free (support header no RTTI constructs).
- Required full verification: compile and pass 100 % of unit/integration/CLI tests under Debug,
  Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including
  COM and COM-free configurations, via `scripts/run-test-matrix.sh -j 64` on the final tree
  (all eight cells sequentially, no concurrent heavy jobs); record tested revision, date/host,
  command/environment, per-cell totals/skips/wall times, all eight `PASS` and zero failures in
  `design.md` "Recorded evidence" and `CHANGELOG.md`. Also run coverage tiers
  `scripts/validate.sh --tier coverage` and `--tier coverage-com --j 64` since headers/provider
  changed; packaging smoke COM/COM-free; full static gates and selftests; `openspec validate
  metrics-meter-compile-surface --strict`.
- Archive after evidence/spec/docs/changelog with `openspec archive`; run
  `check_architecture_docs.py --root . --write`, verify only expected facts cells change and
  module table `metrics` header count is updated if required by the gate, run `--write` again
  and check mode; verify `openspec validate --archived --strict` shows
  `2026-12-17-metrics-meter-compile-surface` valid (frozen older incomplete archives
  untouched); `graphify update .`.

## Risks / Trade-offs

- **Include-requirement change for external `Meter::create_*` consumers.** Moving template
  bodies to installed support header means a TU that only includes `meter.hpp` and calls
  `create_counter` fails until it includes `metrics/detail/meter_impl.hpp`; this is the
  established ADR 0018/0046/0047 contract, but all in-tree usages/examples/tests/docs and
  packaging consumer must be updated in the same change with positive/negative probes and
  package documentation. → Update every call site, add compile/link negative probe with
  diagnosable error, document support header in packaging spec and smoke/install tests.
- **Opaque provider state could change allocation/lifetime or lock order.** Provider
  construction is cold path, but registry block allocation/alignment, worker stop/join,
  sink/diagnostics binding and creation/harvest allocation freedom are pinned by tests and
  specs. → Keep `MetricProviderImpl` state ownership coherent, allocate only once at
  construction or preserve existing single-block semantics, place worker last in teardown
  order, keep lock order and callbacks identical; run allocation-trap, sanitizer, TSan/ASan
  and matrix tests; record allocation behavior in ADR.
- **Pimpl/template support makes ABI/API subtle (forward declarations, default template args,
  private access).** → Prototype first, preserve exact public signatures/defaults/`MeterPasskey`
  friend rules, compile standalone public headers, run concept/negative probes and packaging
  consumer; do not expose provider state or change `Meter` layout semantics needed by size
  static assertions (`sizeof(Meter)` assertion must be verified/updated only if layout size
  changes? `Meter` layout can stay same fields; support definitions must preserve
  `sizeof(Meter)` budget).
- **Compile-cost targets may be limited by remaining non-metrics includes in
  `telemetry_core_impl` (logging/tracing/chrono/app settings).** → Prototype measures before
  budgets are committed; legal declaration/include cleanup only; if target unreachable record
  measured floor and rationale in ADR 0050 rather than weakening tests or hiding includes;
  keep `application_impl_definitions` ≥15 % target as goal and report honestly.
- **Packaging/configure fixture churn:** adding a private header changes `ConfigureBaseline`
  SOURCES rows and install allowlists in both COM modes; update fixtures/tests/spec/docs in
  same change and verify `nexigen_configure_equivalence`, install surface, packaging smoke,
  public header count 567 and `check_detail_privacy`/layering/link graph.
- **Build cost of extra sampling/ADR changes:** adding two sample rows affects release bar
  timing slightly; keep sample reasons concise and verify hard bound unchanged; full matrix
  takes ~36–40 min sequentially and must run alone.

## Verification

- Closure/cost table recorded in ADR 0050: `metrics/meter.hpp` closure ≤ 20 and median
  ≥ 60 % lower; `metrics/metric_provider.hpp` closure ≤ 30 and sampled median materially
  lower; `metrics/detail/meter_impl.hpp` closure ≤ 60; `app/detail/telemetry_core_impl.hpp`
  closure ≤ 105 and median ≥ 20 % lower; `app/detail/application_impl_definitions.hpp`
  closure ≤ 160 and median ≥ 15 % lower; no sampled-header regression beyond run drift;
  public headers 567, total 617 = 567 + 50, source_cpp 247, modules/edges/targets unchanged,
  `header_closure_over_50` ≤ 6, JSON metrics unchanged.
- Tests: metrics unit/meaningful/negative/allocation suites, app/telemetry/application tests,
  compile-surface declaration/missing-support probes, packaging smoke and installed meter
  consumer in COM and COM-free, configure equivalence both modes, `nexigen_rtti_gate` both
  modes, coverage tiers `scripts/validate.sh --tier coverage` / `--tier coverage-com --j 64`,
  and full eight-cell sequential matrix `scripts/run-test-matrix.sh -j 64` with all cells
  `PASS`, zero failed tests, named skips recorded and evidence in `design.md`/`CHANGELOG.md`.
- Static/OpenSpec: `scripts/run-quality-gates.sh`, `check_header_closure`,
  `check_build_budget` (no un-ADR'd relaxation), `check_detail_privacy`, `check_public_surface`,
  `check_layering`, `check_link_graph`, `check_json_free`, `check_architecture_docs`,
  `check_traceability`, `check_vocabulary`, `check_ratchet`, `check_rtti_policy`,
  `openspec validate metrics-meter-compile-surface --strict`, `graphify update .`, archive
  facts `requirements 1503 -> 1504`, `scenarios 4285 -> 4289`, `adrs 48 -> 49`,
  `archived_changes 316 -> 317`, `headers_total 616 -> 617`, `headers_detail 49 -> 50`.


## Recorded evidence

Recorded on 2026-12-18 03:38 MSK on host `v86e9-algo`
(`AMD Ryzen Threadripper 9970X 32-Cores`, 64 logical CPUs, 122 GiB RAM) against
`git rev-parse HEAD` `665a5f43dfcb5731d47b265daf012586ee432f10` plus the
uncommitted `metrics-meter-compile-surface` working-tree changes (88 paths in
`git status --short`; no generated logs/summary committed). The host power
profile was set to `performance` (`powerprofilesctl set performance`). Unless
noted, all heavy steps ran sequentially, never in parallel.

### Full eight-cell matrix

Exact command and environment:

```bash
NEXIGEN_ICEORYX2_SOURCE_DIR="$PWD/build-release-com/_deps/iceoryx2-src" \
  scripts/run-test-matrix.sh -j 64
```

`NEXIGEN_ICEORYX2_SOURCE_DIR` was set to
`/home/v86e9/projects/nexigen-ecosystem/nexigen-cpp/build-release-com/_deps/iceoryx2-src`.
All eight cells configured, built and passed `ctest` with zero failures:

| Cell | COM | Build | configure (s) | build (s) | ctest (s) | wall (s) | total | passed | failed | skipped | Result |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| `debug-nocom` | OFF | Debug | 0.2 | 3.2 | 95.9 | 99 | 124 | 122 | 0 | 2 | PASS |
| `debug-com` | ON | Debug | 0.3 | 2.9 | 288.5 | 292 | 228 | 227 | 0 | 1 | PASS |
| `release-nocom` | OFF | Release | 0.2 | 0.0 | 94.5 | 95 | 124 | 122 | 0 | 2 | PASS |
| `release-com` | ON | Release | 0.4 | 7.8 | 261.2 | 269 | 228 | 227 | 0 | 1 | PASS |
| `tsan-nocom` | OFF | RelWithDebInfo | 0.2 | 9.1 | 425.1 | 434 | 124 | 122 | 0 | 2 | PASS |
| `tsan-com` | ON | RelWithDebInfo | 0.4 | 45.1 | 512.3 | 558 | 228 | 227 | 0 | 1 | PASS |
| `asan-nocom` | OFF | Debug | 0.2 | 15.7 | 440.3 | 456 | 124 | 122 | 0 | 2 | PASS |
| `asan-com` | ON | Debug | 0.3 | 26.2 | 774.2 | 801 | 228 | 227 | 0 | 1 | PASS |

Named skips: every cell skipped `can_vcan_smoke` (virtual CAN hardware
dependency); COM-free cells (`debug-nocom`, `release-nocom`, `tsan-nocom`,
`asan-nocom`) also skipped `nexigen_install_surface_test` (COM-only install
surface). The final matrix includes the harness fixes described below.

### Coverage tiers

Both tiers ran sequentially on the final tree with `-j 64`; both finished
`VALIDATION GREEN`:

- `scripts/validate.sh --tier coverage --j 64`: `coverage` target 627 s,
  CTest `Total Test time (real) = 609.59 sec` with 50/50 tests passed;
  `metrics` 3059/3170 = **96.5 %** (floor 96.4 %), `recorder` 2602/2686 =
  **96.9 %** (floor 96.8 %).
- `NEXIGEN_ICEORYX2_SOURCE_DIR="$PWD/build-release-com/_deps/iceoryx2-src"
  scripts/validate.sh --tier coverage-com --j 64`: `coverage-com-configure`
  17 s, `coverage-com` target 938 s, CTest `Total Test time (real) = 882.46
  sec` with 129/129 tests passed; `metrics` 3126/3233 = **96.7 %** (floor
  96.6 %), `recorder` 2776/2871 = **96.7 %** (floor 96.7 %).

### Targeted, packaging, static and archive checks

- `tests/packaging/smoke_test.sh build-matrix/release-com` and
  `... build-matrix/release-nocom` both exited 0; both installed-header
  self-compile checks and `installed metrics meter consumer: ok` passed
  (`nexigen_metrics_meter_consumer` built against the installed
  `nexigen/metrics/detail/meter_impl.hpp`; COM-gated consumers skipped in
  COM-free mode as expected).
- In both `debug-nocom` and `debug-com`: `nexigen_configure_equivalence`,
  `nexigen_rtti_gate`, the three metrics compile-surface probes, and (COM)
  `nexigen_install_surface_test` passed; `nexigen_metrics_tests` debug run
  reported `total: 470680 checks, 0 failed` (470754 on the Release run).
- `openspec validate metrics-meter-compile-surface --strict`:
  `Change 'metrics-meter-compile-surface' is valid`.
- Test-harness corrections included in this evidence: nested `cmake --build`
  negative-link tests are serialized with `RESOURCE_LOCK
  "nexigen-build-tree"` so parallel CTest jobs cannot race the same build
  directory; the two post-destruction `MetricProvider::get_meter()` UB
  assertions that TSan flagged as heap-use-after-free were removed and replaced
  with safe coverage tests (`MetricDaemonConfig::validate` invalid
  `http_thread`, non-object/invalid-`app_id` `Iceoryx2MetricSinkConfig`, empty
  explicit-histogram bounds); the strict latency benchmark pins its timing
  thread to one allowed CPU for its duration to remove scheduler-migration
  noise without changing any latency threshold.
