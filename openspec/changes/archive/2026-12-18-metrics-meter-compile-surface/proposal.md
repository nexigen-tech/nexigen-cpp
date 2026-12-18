# Proposal

## Why

The remaining compile-cost floor after `app-compile-surface-wave2` (ADR 0047) is in
`metrics`/`telemetry`:

| Header | Median / p95 cost | Project closure | Current role |
|---|---:|---:|---|
| `app/detail/application_impl_definitions.hpp` | 4536.1 / 4564.0 ms | 180 | custom-policy core definitions support |
| `metrics/meter.hpp` | 3269.9 / 3300.6 ms | 35 | public meter factory header |
| `app/detail/telemetry_core_impl.hpp` | ~3887 ms (same-session measurement in ADR 0047) | 126 | installed custom-policy definitions support |

`metrics/meter.hpp` is a public header that currently includes all six concrete instrument
implementations (`counter`, `gauge`, `state_gauge`, `descriptive_statistics`,
`explicit_histogram`, `exponential_histogram`), the `metric_snapshot.hpp` umbrella and the
core concept/result headers only to declare `MeterPasskey`/`Meter`, its instrument-creation
templates and concept static assertions. Those instrument headers total ~3.7k lines of
template code; every consumer that only names a `Meter*` or includes `meter.hpp` for type
declarations pays for them. `metric_provider.hpp` (~664 lines) also includes `meter.hpp`,
`metric_snapshot.hpp`, runtime worker/thread headers and `<mutex>`/`<condition_variable>`/
`<thread>` state, and defines the `Meter::create_*` template bodies inline; `telemetry_core_impl.hpp`
includes both and therefore inherits the full concrete instrument include tree. As a result
`telemetry_core_impl.hpp` retains a 126-header closure, and `app/detail/application_impl_definitions.hpp`
(which includes `telemetry_core_impl.hpp`) still measures ~4.5 s and misses the ≥15 % median
reduction target recorded in ADR 0047.

This is the same declaration-surface pattern already proven for `Application` and
`TelemetryCore` (ADR 0018/0046/0047), now applied to the metrics facade and provider:

- `metrics/meter.hpp` should declare `MeterPasskey`/`Meter` and the creation-template
  signatures without including concrete instrument implementations; forward-declare the
  instrument templates and keep one-time concept/static checks in a compiled unit/support
  header.
- `metric_provider.hpp` should declare `MetricProvider` over opaque implementation state,
  keeping its template sink/diagnostics constructors lightweight and moving the registry,
  worker, mutex, condition-variable and control-plane methods to the compiled
  `src/metrics/provider.cpp` unit.
- The `Meter::create_instrument`/`create_counter`/`create_gauge`/`create_state`/
  `create_statistics`/`create_explicit_histogram`/`create_exponential_histogram` template
  definitions need the concrete instrument types and provider registry access, so they move
  to an installed definitions-support header; consumers that create instruments include it
  (declaration-only consumers stay light).

The established repository rule is that declarations and definitions support are split so a
facade stays cheap while behavior, diagnostics, JSON and the zero-allocation creation/harvest
contract stay identical. This change applies that rule to `metrics`, lowers the
`telemetry_core_impl.hpp` floor, and finally gives `application_impl_definitions.hpp` a
measured chance to meet its ADR 0047 ≥15 % target.

## What Changes

- **`metrics/meter.hpp` becomes a declaration surface.** Declare `MeterPasskey`, `Meter`
  (deleted copy/move, `identity()`, `to_string()`, the six creation-template declarations with
  default policy template parameters, private `create_instrument` declaration, friend
  `MetricProvider`), forward-declare the concrete instrument templates (no defaults repeated;
  the creation declarations bind their policy/value template parameters explicitly), include
  only the lightweight identity/policy/core-result/concept and standard headers needed for the
  declarations, and keep the `std::formatter<MeterPasskey>` specialization and free
  `to_string`. Move the concept `static_assert` checks that need complete instrument types out
  of this header to `src/metrics/instrument_assertions.cpp` (which already owns the
  size/access assertions) or the support header. Add/keep closure budget rows for
  `metrics/meter.hpp` and `metrics/metric_provider.hpp`.
- **`metrics/metric_provider.hpp` becomes a declaration surface over opaque state.** Keep the
  public `MetricProvider` API, template constructors and `bind_diagnostics` template; replace
  the inline registry/worker/mutex/condition-variable state with an opaque
  `detail::MetricProviderImpl` pointer (or equivalent opaque state owned by the provider) and
  move non-template configuration, state, registry, harvest, control-plane and destructor
  definitions into existing `src/metrics/provider.cpp` (no new compiled unit required).
  Preserve the single-aligned-registry-block allocation semantics and zero allocation during
  meter/instrument creation and harvesting; provider construction remains cold path. Keep
  worker affinity/diagnostics/quiescence/JSON behaviors unchanged. If template factory bodies
  need private registry access, expose narrow non-template private hooks or an internal
  `detail::ProviderAccess` helper declared in the header and defined in `provider.cpp` rather
  than exposing state publicly; preserve the lock/construction/publication order.
- **Add installed definitions support `include/nexigen/metrics/detail/meter_impl.hpp`.**
  Include concrete instrument headers plus the provider declaration/private access helpers and
  define `Meter::create_instrument` and all six `Meter::create_*` template bodies verbatim
  (including bounds/scale validation, placement construction, identity wiring and passkey
  construction). Install it in both COM modes as the ninth documented definitions-support
  header, but keep it out of the public `FILE_SET HEADERS`; list it as a private source of
  `nexigen_metrics`, add it to the root install rules, `tests/packaging/smoke_test.sh`,
  `tests/quality/install_surface_test.py`, `docs/agents/architecture-rules.md` rule 3.6/7.2,
  `docs/agents/quality-gates.md` support-header notes and the `packaging` spec delta. Update
  in-tree consumers that instantiate `Meter::create_*` (tests, examples, `src/canopen/...`,
  app policy/instrument definitions support, packaging consumer, etc.) to include the new
  support header; declaration-only consumers that only hold/include `Meter*` or provider
  declarations stay light. Add positive/negative compile/link probes proving declaration-only
  inclusion compiles/links and calling a creation method without the support header fails
  diagnosably, and add a packaging consumer that creates a metric through the installed
  package.
- **Reduce the `telemetry_core_impl.hpp` and `application_impl_definitions.hpp` floor.** The
  lighter meter/provider declarations remove the concrete instrument include tree from
  `telemetry_core_impl.hpp`; audit its remaining includes and use legal forward declarations/
  declaration splits for any remaining concrete metrics/sink/settings headers that are not
  needed in the declarations (without changing behavior or moving unrelated modules). Lower the
  closure budgets for `metrics/meter.hpp`, `metrics/metric_provider.hpp`,
  `app/detail/telemetry_core_impl.hpp` (add a row) and
  `app/detail/application_impl_definitions.hpp` (180 → measured) in
  `cmake/header-closure-budget.tsv`, keeping `metrics/detail/meter_impl.hpp` budgeted to stop
  regrowth; update `cmake/header-cost-sample.txt` (add `metrics/metric_provider.hpp` and
  `app/detail/telemetry_core_impl.hpp` as recorded heavy samples) and re-measure
  `quality/header-cost.tsv` on a release build. Keep public headers at 567, no new modules/
  ranks/edges/targets, no new `.cpp` (source_cpp stays 247), total headers 616 → 617
  (detail 49 → 50), nine documented support headers.
- **Add ADR 0050, synchronize docs/CHANGELOG, verify and archive.** Record the prototype and
  before/after closure/median/p95 table, the declaration/support split, the packaging
  nine-support-header rule, budget changes and any honestly missed metric/time target.
  Update `docs/architecture.md` metrics section and app/compile notes if needed (facts refresh
  after archive), `docs/agents/architecture-rules.md` support/declaration rule and refinement
  log, `docs/agents/quality-gates.md` packaging/header-cost notes, `CHANGELOG.md` and
  `quality/traceability.tsv` notes/test names if new probes are added. Because headers and
  `provider.cpp` change, run targeted metrics/app/compile-surface/packaging tests, coverage
  tiers, packaging smoke in COM and COM-free, the full sequential eight-cell matrix
  `scripts/run-test-matrix.sh -j 64`, static gates and strict OpenSpec validation.

## Capabilities

### Modified Capabilities

- `metrics/metric-provider`: `meter.hpp` and `metric_provider.hpp` are budgeted declaration
  surfaces; concrete instrument headers and `Meter` factory template definitions live in the
  installed `metrics/detail/meter_impl.hpp` support header (installed both COM modes, outside
  public FILE_SET HEADERS); calling meter creation methods requires that support header and
  omitting it fails diagnosably; provider/meter APIs, registry allocation, harvesting,
  diagnostics, JSON and behavior stay unchanged.
- `packaging`: the installed detail-header exceptions are now the nine documented
  definitions-support headers (the eight existing `app/detail/` headers plus COM-free
  `metrics/detail/meter_impl.hpp` in both COM modes).

## Impact

- **Files:** `include/nexigen/metrics/{meter.hpp,metric_provider.hpp}`, new
  `include/nexigen/metrics/detail/meter_impl.hpp`, `src/metrics/{CMakeLists.txt,provider.cpp,
  instrument_assertions.cpp}`, `CMakeLists.txt` (support install), in-tree consumers in
  `src/canopen/observability/detail/runtime_metrics.cpp`, `include/nexigen/app/detail/*`,
  `tests/metrics/*`, `tests/app/*`, `tests/synchro/*`, `examples/metrics/*`,
  `examples/diagnostics/*`, `tests/packaging/{smoke_test.sh,consumer/*}`,
  `tests/quality/install_surface_test.py`, `tests/CMakeLists.txt`,
  `cmake/{header-closure-budget.tsv,header-cost-sample.txt,check_detail_privacy.py doc-only if
  touched}`, `quality/{header-cost.tsv,build-budget.tsv as needed,traceability.tsv}`,
  `docs/adr/0050-*.md`, `docs/architecture.md`, `docs/agents/{architecture-rules.md,
  quality-gates.md}`, `openspec/specs/{metrics/metric-provider/spec.md,
  packaging/spec.md}` (via archive), `CHANGELOG.md`, generated facts regions.
- **Gates:** `check_header_closure`, `check_build_budget` (no threshold relaxation without
  ADR), `check_detail_privacy`, `check_public_surface` (567), `check_layering`,
  `check_link_graph` (19 modules/68 edges/32 targets), `check_json_free`,
  `check_architecture_docs`, `check_traceability`, `check_vocabulary`, `check_ratchet`,
  `check_rtti_policy`, `scripts/run-quality-gates.sh`, packaging smoke COM/COM-free,
  `nexigen_configure_equivalence`, full eight-cell matrix, `openspec validate
  metrics-meter-compile-surface --strict`.
- **Performance / latency / memory:** no runtime behavior, hot-path, allocation, lock or
  latency change; meter/instrument creation and harvesting stay zero-allocation, registry
  storage stays one aligned block reserved at construction, provider construction remains
  cold path (any opaque state is allocated once during provider construction, before handles
  exist; no allocation is added to creation/harvest/hot paths). Compile-time targets to verify
  by prototype: `metrics/meter.hpp` median ≥ 60 % lower and closure ≤ 20 (from 35);
  `metrics/metric_provider.hpp` closure ≤ 30 (from 48) and sampled median materially lower;
  `metrics/detail/meter_impl.hpp` closure ≤ 60; `app/detail/telemetry_core_impl.hpp` closure
  ≤ 105 (from 126) and median ≥ 20 % lower; `app/detail/application_impl_definitions.hpp`
  closure ≤ 160 (from 180) and median ≥ 15 % lower, with all other sampled headers
  non-regressing. Record actuals honestly in ADR 0050 even if a target is missed.
- **Risk:** moving `Meter` template bodies and `MetricProvider` state out of headers changes
  include requirements for consumers that instantiate `Meter::create_*`; all in-tree call sites,
  examples, tests, packaging consumers and docs must include the support header, with
  positive/negative probes and spec/packaging updates in the same change. Opaque provider state
  must preserve the one-allocation/zero-allocation-in-create-and-harvest contract and lock
  order/worker lifetime; verify with allocation traps, sanitizers, TSan/ASan matrix and
  `nexigen_configure_equivalence`. If a compile-cost target is blocked by a remaining legal
  include (for example `metric_provider_config`/settings or tracing/logging/chrono headers in
  `telemetry_core_impl`), stop and record the measured floor rather than hiding includes or
  relaxing thresholds.
