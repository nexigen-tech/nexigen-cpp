# ADR 0050 — Metrics meter/provider declaration surfaces and installed `metrics/detail/meter_impl.hpp`

- **Status:** Accepted
- **Date:** 2026-12-17
- **Scope:** `include/nexigen/metrics/{meter,metric_provider}.hpp`,
  `include/nexigen/metrics/detail/meter_impl.hpp`,
  `include/nexigen/metrics/{metrics_settings,concepts/metric_concept,
  concepts/metric_sink_concept,instrument_*,counter,gauge,state_gauge,
  descriptive_statistics,explicit_histogram,exponential_histogram,
  metric_record,sharded_scalar,thread_slot}.hpp`,
  `include/nexigen/app/{application.hpp,detail/application_instruments_definitions.hpp,
  detail/policies_impl.hpp,detail/iceoryx2_policy_impl.hpp}`,
  `include/nexigen/tracing/tracing_settings.hpp`,
  `include/nexigen/synchro/sync_{consumer,generator}.hpp`,
  `src/metrics/{CMakeLists.txt,provider.cpp,instrument_assertions.cpp}`,
  in-tree consumers in `src/canopen`, `src/exec`, `tools/nexigen-videoview`,
  `tests/`, `examples/`, `tests/CMakeLists.txt`,
  `tests/metrics/compile_surface/`, `tests/packaging/` (smoke/consumer),
  `tests/quality/{install_surface_test.py,fixtures/configure-baseline-*.tsv}`,
  `CMakeLists.txt`, `cmake/{check_layering.py,header-closure-budget.tsv,
  header-cost-sample.txt,module-namespace-exceptions.tsv}`,
  `quality/{header-cost.tsv,build-budget.tsv,traceability.tsv}`,
  `docs/agents/{architecture-rules.md,quality-gates.md}`,
  `docs/architecture.md`, `docs/project-overview.md`, `CHANGELOG.md`
- **Change:** `openspec/changes/metrics-meter-compile-surface`
- **Specs:** `metrics/metric-provider`, `packaging`
- **Gates:** `nexigen_metrics_declaration_only_probe`,
  `nexigen_metrics_meter_create_probe`,
  `nexigen_metrics_create_without_support_negative_link`,
  `nexigen_configure_equivalence`, `nexigen_install_surface_test`,
  `nexigen_header_closure_gate`, `nexigen_layering_gate`,
  `nexigen_link_graph_gate`, `nexigen_public_surface_gate`,
  `nexigen_json_free_gate`, `nexigen_build_budget_gate`,
  `nexigen_rtti_gate`, `tests/packaging/smoke_test.sh`, and the eight-cell
  test matrix
- **Follows:** ADR 0018, ADR 0022, ADR 0046, ADR 0047, ADR 0048, ADR 0049

## Context

After `app-compile-surface-wave2` (ADR 0047), the remaining compile-cost floor
was in `metrics`/`telemetry`. `metrics/meter.hpp` included every concrete
instrument class template (`counter`, `gauge`, `state_gauge`,
`descriptive_statistics`, `explicit_histogram`, `exponential_histogram`), the
`metric_snapshot.hpp` umbrella and the concept/result headers just to declare
`MeterPasskey`/`Meter` and the creation templates; the same declaration also
dragged the full concrete tree into `metric_provider.hpp` and
`app/detail/telemetry_core_impl.hpp`. `MetricProvider` stored all registry,
worker, mutex, condition-variable and diagnostic state inline, and
`telemetry_core_impl.hpp` reached 126 project headers; the heavier settings
headers (`metrics_settings.hpp`, `tracing_settings.hpp`) included concrete
sink headers only to name their config values.

Measured baseline (2026-12-17, clean tree at `665a5f4`, release flags from
`build-release-com`, three standalone runs):

| Header | Closure | Median / p95 |
|---|---:|---:|
| `metrics/meter.hpp` | 35 | 3056.1 / 3324.5 ms |
| `metrics/metric_provider.hpp` | 48 | 3468.3 / 3597.2 ms |
| `app/detail/telemetry_core_impl.hpp` | 126 | 3956.2 / 3975.3 ms |
| `app/detail/application_impl_definitions.hpp` | 180 | 4165.1 / 4235.6 ms |

The previously recorded `quality/header-cost.tsv` values for `meter.hpp`
(3269.9 / 3300.6 ms) and `application_impl_definitions.hpp` (4536.1 / 4564.0 ms)
are consistent with the same-session run and are reported alongside in the
change evidence.

## Decision

### D1. `meter.hpp` is a declaration surface; `detail/meter_impl.hpp` is the ninth support header

`include/nexigen/metrics/meter.hpp` keeps `MeterPasskey`, free `to_string`,
`Meter` (deleted copy/move, `identity()`, `to_string()`, the six creation
template declarations with defaults, the private `create_instrument`
declaration and `friend class MetricProvider`), and
`std::formatter<MeterPasskey>`. It forward-declares the six instrument class
templates without duplicate default arguments and includes only lightweight
identity/policy/metric-kind/core-result/meter-concept headers (closure 35 → 11,
budget 11, target ≤ 20). Concept checks that need complete instruments
(`MeterLike<Meter>`, `InstrumentMeterLike<Meter>`, `CounterLike<Counter<>>`,
`GaugeLike<Gauge<>, int64_t>`, `StateGaugeLike<StateGauge<>>`,
`DescriptiveStatisticsLike<DescriptiveStatistics<>>` and both histogram
`HistogramLike` checks) moved to `src/metrics/instrument_assertions.cpp`,
which already owns the size/access static assertions.

New `include/nexigen/metrics/detail/meter_impl.hpp` (COM-free, installed in
both COM modes, not public API, closure 35, budget 35, target ≤ 60) includes
the concrete instrument headers and defines `Meter::create_instrument` plus all
six `Meter::create_*` bodies verbatim: the same `MetricKind`, validation order
(bounds finite/increasing/count and scale range before touching the registry),
placement construction with `MeterPasskey`, identity wiring, error codes and
lock/publication ordering. The locked registry body lives behind the narrow
`detail::ProviderInstrumentRequest` + `detail::create_provider_instrument`
hook declared in `meter.hpp` and defined in `src/metrics/provider.cpp`; the
template callback runs construction and identity wiring while the provider
holds the registry mutex, so the harvester still observes either no slot or a
fully constructed instrument. `MeterPasskey` remains constructible only by
`Meter`, and `sizeof(Meter)` stays 264 bytes (the existing
`max_meter_size` assertion passes unchanged).

All in-tree instrument creators include the support header: metrics/app
support headers, synchro metric registration, canopen observability, exec
control, examples, tests, the packaging consumer and `tools/nexigen-videoview`.
Declaration-only consumers keep `meter.hpp`. Public API signatures,
default/template parameters, diagnostics, JSON and behavior are unchanged.

### D2. `metric_provider.hpp` is a declaration surface over opaque `MetricProviderImpl`

`include/nexigen/metrics/metric_provider.hpp` keeps the full public API,
`worker_stack_size`, deleted copy/move, both templated sink constructors,
`bind_diagnostics(L&)` and the non-template method declarations, and stores
only `detail::MetricProviderImpl* impl_`. The complete runtime state moved to
`detail::MetricProviderImpl` in `src/metrics/provider.cpp`: config, sink and
diagnostic bindings, single aligned registry block and kind pools, meter table
and arena, records/occupied arrays, the three mutexes, condition variable,
liveness/seal/startup/error atomics, and the `WorkerThread` (declared last so it
joins before the registry dies). All non-template methods and the destructor
are defined in the existing `provider.cpp`; no new `.cpp` was added
(`source_cpp` stays 247). The header removed runtime worker/thread-management,
instrument helpers, the snapshot umbrella and concrete instrument includes
from its declarations and forward-declares `MetricProviderConfig` and
`ThreadApplyReport` (the latter via the module-namespace exception); closure
48 → 20, budget 20, target ≤ 30.

Lifetime and allocation contract: registry storage is still one aligned block
allocated once at provider construction; provider construction now performs
two cold-path allocations (the opaque `MetricProviderImpl` object plus the
single aligned registry block), and destruction tears down the worker,
instruments and meters before releasing the block and deleting the impl.
`get_meter`, every `Meter::create_*`, `collect_now`, harvesting and recording
add no allocation: the existing `registry_zero_alloc`, `counter`,
`meter_provider` allocation-trap suites pass with the arena counters flat.
The aligned registry layout, lock order (`delivery -> registry`, separate wake
mutex), worker affinity and quiescence/shutdown ordering are unchanged. A
`create` after `quiesce()` and after destruction retains the same
`NotInitialized` behavior via the outer pointer null check.

### D3. Telemetry floor reduction and include hygiene

The lighter declarations remove the concrete instrument tree from
`app/detail/telemetry_core_impl.hpp` (closure 126 → 95, budget 95, target
≤ 105) and `app/detail/application_impl_definitions.hpp` (180 → 149, budget 149,
target ≤ 160); `application_instruments_definitions.hpp` stays within its
existing 92 budget, and `application.hpp` drops 25 → 23. The prototype also
made two legal include trims with no API/behavior change:

- `metrics_settings.hpp` now includes `json_file_metric_sink_config.hpp`
  (needed for its `Settings::sink` member) instead of the concrete
  `json_file_metric_sink.hpp` header; closure 35 → 11.
- `tracing_settings.hpp` similarly includes `json_file_trace_sink_config.hpp`
  and `tracer_provider_config.hpp` instead of the concrete sink/provider
  headers; closure 49 → 12. Consumers that use the concrete tracer provider
  include `tracer_provider.hpp` explicitly.
- `application.hpp` names the three individual metric policy enum headers
  instead of the `policy_enums.hpp` umbrella, and the metric headers that
  included that umbrella were switched to the specific policy headers they
  use; this removes the umbrella from those closures and lowers
  `json_reach_share` 9.3 % (53/567) → 8.5 % (48/567) without changing any API,
  and `metric_provider.hpp` no longer reaches the parser through a forward
  declared `MetricBatchSnapshot`/`MetricRecord`. `quality/build-budget.tsv`
  records the lowered ceiling.

Policy/support headers (`policies_impl.hpp`, `iceoryx2_policy_impl.hpp`) include
`metrics/detail/meter_impl.hpp` so the `MeterLike<Meter>` checks on policy
logger templates see complete instruments; their closures remain within budget
(117/129 and 119/141). Built-in `TelemetryCore`/application units include
those support headers through their existing translation units. No runtime
behavior, diagnostics, JSON, affinity, quiescence or allocation contract on
creation/harvest paths changed.

### D4. Packaging, installation, layering and probes

`metrics/detail/meter_impl.hpp` is the ninth documented definitions-support
header: added to `src/metrics/CMakeLists.txt` private sources and root
`CMakeLists.txt` install rules for both COM modes, excluded from public
`FILE_SET HEADERS`. The nine-header set is now three COM-free headers installed
in both modes (`app/detail/telemetry_core_impl.hpp`,
`app/detail/policies_impl.hpp`, `metrics/detail/meter_impl.hpp`) plus six
COM-only application/Iceoryx2 headers. `tests/packaging/smoke_test.sh` and
`tests/quality/install_surface_test.py` assert exactly that set;
`tests/packaging/consumer/metrics_meter.cpp` (target
`nexigen_metrics_meter_consumer`) includes the installed support header and
creates a counter, gauge and histogram, running in both COM and COM-free
packages. Configure fixtures gained the private header in the `nexigen_metrics`
SOURCES row in both COM modes; `nexigen_configure_equivalence` passes.

`cmake/check_layering.py` permits the nine documented installed
definitions-support headers as cross-module detail includes while keeping the
baseline at zero rows; this is required because installed support headers may
be included by sibling modules' public support/template headers (for example
`synchro` metric registration). The rule is recorded in
`docs/agents/architecture-rules.md` 3.1/3.6/7.2 and
`docs/agents/quality-gates.md`, with `module-namespace-exceptions.tsv` naming
the `metric_provider.hpp` forward declaration of `ThreadApplyReport`.

New probes under `tests/metrics/compile_surface/`:
`nexigen_metrics_declaration_only_probe` includes only `meter.hpp` +
`metric_provider.hpp` and compiles/links/runs without the support header;
`nexigen_metrics_meter_create_probe` includes the support header and runs all
six creation templates; `nexigen_metrics_create_without_support_negative_link`
calls `create_counter<>` without the support header and fails the build at
link, as required.

### D5. Closure and cost results

Closure before/after (project headers; measured by `cmake/check_header_closure.py`):

| Header | Before | After | Budget |
|---|---:|---:|---:|
| `metrics/meter.hpp` | 35 | 11 | 11 (target ≤ 20) |
| `metrics/metric_provider.hpp` | 48 | 20 | 20 (target ≤ 30) |
| `metrics/detail/meter_impl.hpp` | — | 35 | 35 (target ≤ 60) |
| `app/detail/telemetry_core_impl.hpp` | 126 | 95 | 95 (target ≤ 105) |
| `app/detail/application_impl_definitions.hpp` | 180 | 149 | 149 (target ≤ 160) |
| `app/detail/application_instruments_definitions.hpp` | 92 | 92 | 92 |
| `app/detail/policies_impl.hpp` | 129 | 117 | 129 |
| `app/detail/iceoryx2_policy_impl.hpp` | 141 | 119 | 141 |
| `metrics/metrics_settings.hpp` | 35 | 11 | — |
| `tracing/tracing_settings.hpp` | 49 | 12 | — |

Standalone include cost (release flags, `--runs 3`, 2026-12-17; after values
are the committed `quality/header-cost.tsv` rows, `metrics/detail/meter_impl.hpp`
measured separately because it is definitions support and not in the fixed
sample):

| Header | Before median / p95 | After median / p95 | Median change |
|---|---:|---:|---:|
| `metrics/meter.hpp` | 3056.1 / 3324.5 ms | 433.8 / 494.7 ms | −85.8 % (target ≥ 60 %) |
| `metrics/metric_provider.hpp` | 3468.3 / 3597.2 ms | 481.4 / 495.5 ms | −86.1 % |
| `metrics/detail/meter_impl.hpp` | — | 3512.4 / 3641.9 ms | definitions support only |
| `app/detail/telemetry_core_impl.hpp` | 3956.2 / 3975.3 ms | 1634.7 / 1684.4 ms | −58.7 % (target ≥ 20 %) |
| `app/detail/application_impl_definitions.hpp` | 4165.1 / 4235.6 ms | 1729.5 / 1948.3 ms | −58.5 % (target ≥ 15 %) |

All closure and median targets are met. Other sampled headers stayed within
run drift for the loaded host (the largest small-header shifts were app
policy/application rows of ~16–20 %, whose closures fell or were unchanged;
no new include exists in them). The release-bar hard bound and sample flags
are unchanged.

## Rejected alternatives

- **Keep the template bodies in `metric_provider.hpp` or make them a public
  header.** That preserves the common-include cost and violates the established
  declaration/support contract of ADR 0018/0046/0047; the support header is
  installed outside the public set and explicitly documented.
- **Move only `meter.hpp`'s concrete includes and leave inline provider state.**
  The provider header still pulls runtime/thread-management and worker headers
  into every telemetry consumer and cannot reach the closure target; opaque
  state in an existing compiled unit keeps the public API stable and adds no
  new `.cpp`.
- **Shrink `telemetry_core_impl` by hiding required includes or weakening
  checks.** The measured floor is 95 (target ≤ 105) after removing only
  genuinely unnecessary includes (settings config headers and the policy-enum
  umbrella) and keeping every behavior test and declaration complete.
- **Create a second compiled provider unit or put `Meter` definitions in a new
  public header.** Both would change `source_cpp`/public header counts and the
  support-header contract; the existing `provider.cpp` hosts the impl and hook.

## Consequences

- Consumers that create instruments through `Meter` must include
  `nexigen/metrics/detail/meter_impl.hpp`; omission is diagnosed by a link
  error, while declaration-only consumers stay light. All in-tree call sites
  and the installed consumer were updated in the same change, and the
  packaging spec now names the nine support headers.
- Public surface stays 567 headers; total headers grow 616 → 617 (detail
  49 → 50, metrics +1), `source_cpp` stays 247, modules/edges/targets/ranks stay
  19/68/32/unchanged, `header_closure_over_50` stays 6 and
  `json_direct_carriers` stays 16; `json_reach_share` lowers 9.3 → 8.5 %.
- Provider construction performs one additional cold-path allocation for the
  opaque impl; creation, harvesting, recording and shutdown paths remain
  allocation-free and preserve the single aligned registry block and lock
  order. The next roadmap architecture step after this change is the P3-30
  `hub/http_server.cpp` decomposition unless the recorded telemetry floor
  suggests a higher-priority follow-up.

## Verification references

- `python3 cmake/check_header_closure.py --root . --report`,
  `cmake/check_build_budget.py`, `cmake/check_detail_privacy.py`,
  `cmake/check_public_surface.py`, `cmake/check_layering.py`,
  `cmake/check_link_graph.py`, `cmake/check_json_free.py`,
  `cmake/check_architecture_docs.py`, `cmake/check_traceability.py`,
  `cmake/check_vocabulary.py`, `cmake/check_ratchet.py`,
  `cmake/check_rtti_policy.py`; `scripts/run-quality-gates.sh`.
- `scripts/run-test-matrix.sh -j 64` (eight sequential Debug/Release/TSan/ASan
  × COM/COM-free cells), `scripts/validate.sh --tier coverage` and
  `--tier coverage-com --j 64`, `tests/packaging/smoke_test.sh` in COM and
  COM-free, `nexigen_configure_equivalence` in both modes, the metrics/app/
  compile-surface/packaging tests including the new probes and installed
  meter consumer, and `openspec validate metrics-meter-compile-surface
  --strict` / archived validation. The final fresh coverage tiers passed
  (`metrics` 3059/3170 = 96.5 % COM-free and 3126/3233 = 96.7 % COM;
  `recorder` 2602/2686 = 96.9 % COM-free and 2776/2871 = 96.7 % COM), and the
  final eight-cell matrix passed all eight cells with zero failures on
  2026-12-18 (including the latency benchmark affinity stabilization and
  serialization of nested build-directory tests, with thresholds unchanged);
  final per-cell evidence is recorded in
  `openspec/changes/metrics-meter-compile-surface/design.md` and `CHANGELOG.md`.
