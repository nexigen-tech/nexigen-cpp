# ADR 0059: Compile surface wave 3 — out-of-line inline diagnostic JSON delegation

- **Status:** Accepted
- **Date:** 2026-12-19
- **Change:** `compile-surface-wave3`
- **Scope:** `include/nexigen/metrics/{metric_record,instrument_helpers,counter,gauge,
  state_gauge,descriptive_statistics,explicit_histogram,exponential_histogram,composite_metric_sink}.hpp`,
  `src/metrics/snapshot_format.cpp`,
  `include/nexigen/tracing/{span_record,tracer,scoped_span,composite_trace_sink}.hpp`,
  `src/tracing/{vocabulary_json,record_format}.cpp`,
  `include/nexigen/app/supervision_settings.hpp`,
  `src/app/supervision_settings.cpp`,
  `include/nexigen/logging/log_daemon_config.hpp`,
  `include/nexigen/exec/instance/detail/instance_stop.hpp`,
  `cmake/{json-free-headers.txt,header-closure-budget.tsv,
  header-cost-sample.txt}`, `quality/{build-budget.tsv,header-cost.tsv,
  traceability.tsv}`, existing tracing/metrics/app/logging/exec tests,
  `docs/adr/0059-compile-surface-wave3.md`,
  `docs/agents/{quality-gates,architecture-rules}.md`,
  `docs/{architecture,project-brief,project-overview,project-overview-rus}.md`,
  `CHANGELOG.md`, generated fact regions and the OpenSpec spec delta.
- **Gates:** `check_json_free.py`, `check_build_budget.py`,
  `check_header_closure.py`, `check_public_surface.py`,
  `check_detail_privacy.py`, `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py`, `check_traceability.py`,
  `check_vocabulary.py`, `scripts/run-quality-gates.sh`, targeted
  tracing/metrics/app/logging/exec suites, canonical coverage tiers
  (`--tier coverage`, `--tier coverage-com`) and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

The remaining top sampled headers still pulled the full `nlohmann/json.hpp`
parser even though their JSON surfaces were declaration-only or diagnostic-only
(`app/detail/application_impl_definitions.hpp`, `app/detail/telemetry_core_impl.hpp`,
`exec/instance/detail/instance_stop.hpp`, `metrics/metric_snapshot.hpp`,
`tracing/span_record.hpp` and the tracing/metrics helper headers).

### Baseline

Baseline at clean tracked `HEAD` `ea36ff4` (2026-12-19), recorded per task 0.1
(also matching `proposal.md` and `quality/header-cost.tsv`):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 522 requirements, 4 339 scenarios, 56 ADRs,
  335 archived changes. (The sibling `coverage-debt-wave2` archive/ADR 0058
  that landed in the shared working tree brings the live tree to 57 ADRs and
  336 archived changes; this wave then adds ADR 0059 to 58 ADRs and its own
  archive to 337 archived changes. All other facts stay unchanged.)
- Build budget:
  - `public_headers` 567
  - `header_ratio` 1.421 measured / 1.422 ceiling
  - `json_reach_share` 7.9 % (45 / 567), target 10.9 %
  - `json_direct_carriers` 16, target 16
  - `header_closure_over_50` 3
  - 35 header-cost samples in `cmake/header-cost-sample.txt`
- Top sampled header cost (`quality/header-cost.tsv`, median / p95 ms):
  - `app/detail/application_impl_definitions.hpp` 1713.9 / 1944.6 (closure 149)
  - `app/detail/telemetry_core_impl.hpp` 1561.3 / 1580.5 (closure 95)
  - `exec/instance/detail/instance_stop.hpp` 910.4 / 915.1 (closure 14)
  - `metrics/metric_snapshot.hpp` 796.5 / 832.4 (closure 17)
  - `tracing/span_record.hpp` 793.4 / 802.1 (closure 10)
  - `synchro/sync_runner.hpp` 816.8 / 819.4 (closure 36)
  - `com/pubsub/node.hpp` 739.5 / 742.1 (closure 4)
  - `metrics/metric_provider_config.hpp` 554.8 / 560.7 (closure 6)
  - `app/application.hpp` 586.8 / 587.9 (closure 23)
- Closure budgets before the wave (`cmake/header-closure-budget.tsv` entries
  quoted by the proposal): `app/application.hpp` 50,
  `app/detail/application_impl.hpp` 26, `app/detail/application_impl_definitions.hpp`
  149, `app/detail/application_instruments_definitions.hpp` 92,
  `app/detail/telemetry_core_impl.hpp` 95, `app/detail/iceoryx2_policy_impl.hpp`
  141, `app/detail/policies_impl.hpp` 129, policy surfaces 7–10,
  `com/event/event_channel.hpp` 37, `com/event/event_producer.hpp` 27,
  `com/field/field.hpp` 11, `com/pubsub/publisher.hpp` 13,
  `com/pubsub/subscriber.hpp` 14, `metrics/meter.hpp` 11,
  `metrics/metric_provider.hpp` 20, `metrics/detail/meter_impl.hpp` 35,
  `runtime/affinity.hpp` 2, `runtime/thread_management.hpp` 2,
  `runtime/worker_thread.hpp` 4, `app/telemetry_core.hpp` 15,
  `synchro/sync_generator.hpp` 50, `synchro/sync_consumer.hpp` 50,
  `synchro/sync_runner.hpp` 50, `synchro/detail/sync_generator_impl.hpp` 103,
  `synchro/detail/sync_consumer_impl.hpp` 92,
  `synchro/detail/sync_runner_impl.hpp` 100.

## Decision

### D1. Metrics — declaration-only JSON and compiled classification helper

- `metrics/metric_record.hpp` switches `nlohmann/json.hpp` to
  `nlohmann/json_fwd.hpp`; its `to_json`/`from_json`/`from_json_sink_record`
  definitions already live in `src/metrics/snapshot_format.cpp`.
- `metrics/instrument_helpers.hpp` keeps `make_record` and
  `append_classification` inline (no parser) and replaces the inline
  `classification_json` constructor with the non-template declaration
  `detail::write_classification_json(nlohmann::json&, MetricKind,
  ConcurrencyPolicy, AccessPolicy, ResetPolicy) noexcept`. The definition is in
  `src/metrics/snapshot_format.cpp` with the exact `kind`, `concurrency`,
  `access`, `reset` string values. The inline `to_json` bodies in
  `counter.hpp`, `gauge.hpp`, `state_gauge.hpp`, `descriptive_statistics.hpp`,
  `explicit_histogram.hpp` and `exponential_histogram.hpp` call the helper;
  the payload field writers are compiled alongside it in the same unit so their
  inline template bodies contain no incomplete-type JSON operations under
  `-Wtemplate-body`. `metrics/composite_metric_sink.hpp` likewise includes
  `json_fwd` and delegates its write-only `to_json` template to
  `detail::write_composite_metric_sink_json` in the same compiled unit (keeping
  standalone public-header compilation parser-free); output stays byte-identical.

### D2. Tracing — compiled enum and diagnostic-template helpers

- `tracing/span_record.hpp` switches to `nlohmann/json_fwd.hpp` and
  `core/enum_engine.hpp`; the `SpanAttributeType` ADL `to_json`/`from_json`
  declarations remain in the header and their definitions move to
  `src/tracing/vocabulary_json.cpp` using `core::mandate::enum_to_json` /
  `enum_from_json`.
- `tracing/tracer.hpp`, `tracing/scoped_span.hpp` and
  `tracing/composite_trace_sink.hpp` switch to `nlohmann/json_fwd.hpp` and keep
  their inline `to_json` templates while delegating to non-template compiled
  writers declared in `nexigen::tracing::detail` and defined in
  `src/tracing/record_format.cpp`:
  - `write_tracer_json(nlohmann::json&, std::string_view scope)` → `{"scope": ...}`;
  - `write_scoped_span_json(nlohmann::json&, std::string_view name, SpanKind,
    SpanStatus, bool active)` → `{"name","kind","status","active"}`;
  - `write_composite_trace_sink_json(nlohmann::json&, std::size_t members)` →
    `{"type":"CompositeTraceSink","members":...}`.
  No `from_json` is added for these factory-bound live handles.

### D3. App settings, logging config and exec include trim

- `app/supervision_settings.hpp` moves `detail::read_supervision_string`,
  `read_claim_interval`, `read_claim` and both `from_json` bodies into
  `src/app/supervision_settings.cpp`, declares the two `from_json` overloads,
  keeps `to_json`/`load_supervision_settings` declarations and switches to
  `nlohmann/json_fwd.hpp`. All-or-nothing merge, unknown-field handling,
  diagnostics, null/typed rejection and non-throwing behavior are unchanged.
- `logging/log_daemon_config.hpp` switches to `nlohmann/json_fwd.hpp`; its JSON
  definitions already live in `src/logging/log_daemon_config.cpp`.
- `exec/instance/detail/instance_stop.hpp` includes
  `exec/resource/resource_metadata.hpp` directly instead of the
  `instance_lifecycle.hpp` umbrella; its `.cpp` keeps the file-I/O include.
- `app/app_settings.hpp`, `app/supervision_channels.hpp`,
  `exec/control/execution_manager_metrics.hpp`,
  `exec/control/execution_manager_metric_sink.hpp`,
  `app/detail/application_impl_definitions.hpp` and
  `app/detail/telemetry_core_impl.hpp` become transitively parser-free; the
  public ones join `cmake/json-free-headers.txt`.

### D4. Budgets, JSON-free list, sampled cost and graph result

No new public header, support header, `.cpp`, module, rank, edge or target is
added (`public_headers` 567, `source_cpp` 249, headers 620 = 567 + 53).

| Metric | Before | After |
|---|---:|---:|
| `json_direct_carriers` | 16 / 567 | 8 / 567 |
| `json_reach_share` | 7.9 % (45 / 567) | 1.8 % (10 / 567) |
| `header_closure_over_50` | 3 | 3 |
| `public_headers` | 567 | 567 |
| `source_cpp` | 249 | 249 |
| `headers_total` | 620 (567 + 53) | 620 (567 + 53) |

The 8 remaining direct JSON carriers are intentional keepers:
`chrono/composite_sink.hpp`, `core/{enum_traits,json_field,pch,settings_io}.hpp`,
`exec/instance/instance_file_io.hpp`,
`runtime/{thread_spec_settings_json,worker_thread_json}.hpp`. The 10 remaining
reachable public headers are those that transitively include
`exec/instance/instance_file_io.hpp` or the runtime JSON helpers; they are the
recorded floor with no exclusion.

## Budget changes

`quality/build-budget.tsv` lowers the two shrink-only JSON rows to the measured
floor, citing this ADR:

- `json_reach_share`: `7.9 / 10.9` → `1.8 / 1.8`
- `json_direct_carriers`: `16 / 16` → `8 / 8`

`public_headers` stays 567, `header_ratio` ceiling 1.422 (measured 1.421),
`header_closure_over_50` stays 3, and the report-only `incremental_p95_ms` row
is unchanged.

New `cmake/header-closure-budget.tsv` rows at the final measured values:
`metrics/metric_record.hpp` 13, `metrics/metric_snapshot.hpp` 17,
`metrics/instrument_helpers.hpp` 18, `tracing/span_record.hpp` 9,
`tracing/tracer.hpp` 15, `tracing/scoped_span.hpp` 13,
`tracing/composite_trace_sink.hpp` 15,
`exec/instance/detail/instance_stop.hpp` 7. (The planning prototype
anticipated 16/14/16 for the three tracing wrappers; the actual measured
closures are lower by one because the moved `SpanAttributeType` ADL bodies also
removed `core/enum_traits.hpp` from the transitive closure. Existing touched
app support rows were lowered from 149 → 148 and 95 → 94.)

`cmake/header-cost-sample.txt` grows 35 → 41 by adding
`tracing/tracer.hpp`, `tracing/scoped_span.hpp`,
`tracing/composite_trace_sink.hpp`, `metrics/instrument_helpers.hpp`,
`app/supervision_settings.hpp` and `logging/log_daemon_config.hpp`.
`cmake/json-free-headers.txt` adds the 35 newly parser-free public headers.

## Residual keepers and floor

- The 8 direct carriers above remain parser-bearing by design; no exclusion
  shrinks the metric.
- The 10 reachable public headers are the measured floor (1.8 % / 10 of 567).
- The three public headers with closure > 50 (`app/application_events.hpp` 55,
  `logging/iceoryx2_logger.hpp` 64, `hw/can/com/virtual_can_driver.hpp` 60) are
  out of scope for this wave and `header_closure_over_50` stays 3.
- Heavy support headers (`app/detail/application_impl_definitions.hpp`,
  `app/detail/telemetry_core_impl.hpp`, `synchro/detail/*_impl.hpp`) remain a
  future wave; residual closures/costs are recorded below.
- Remaining `exec`/`hub` audit headers (`execution_time_monitor.hpp`,
  `suite_runtime_state.hpp`, `hub_tree.hpp`): measured closures/costs recorded
  under Recorded evidence.

## Rejected alternatives

- Keeping `classification_json` inline and forward-declaring JSON: the call
  sites still construct `nlohmann::json` and need the complete parser type.
- Moving the tracing `to_json` template bodies into `.cpp`: templates cannot be
  compiled out of line without losing the public API; delegating only the
  object construction keeps the API and removes the parser.
- Adding `from_json` to `Tracer`, `ScopedSpan`, `CompositeTraceSink` or
  `SpanPasscode`-bound handles: factory-bound live handles stay write-only.
- Adding a new support/companion header or `.cpp`: the owning module library
  already has the compiled unit (`snapshot_format.cpp`, `vocabulary_json.cpp`,
  `record_format.cpp`, `supervision_settings.cpp`).

## Recorded evidence

### Graph and JSON-free verification

After implementation, `check_build_budget.py --root .` measures 567 public
headers (567/399 ratio 1.421), `json_reach_share` **1.8 % (10 of 567)**,
`json_direct_carriers` **8 of 567**, `header_closure_over_50` **3**;
`check_header_closure.py` passes 38 rows; `check_json_free.py` passes 242
headers (207 prior + 35 newly parser-free, no stale entries). Headers stay 620
(567 public + 53 detail), `source_cpp` 249, modules 19 and CLI tools 20.

Touched closure before → after (`cmake/header_graph.py`):

| Header | Before | After |
|---|---:|---:|
| `metrics/metric_record.hpp` | 13 | 13 |
| `metrics/metric_snapshot.hpp` | 17 | 17 |
| `metrics/instrument_helpers.hpp` | 18 | 18 |
| `tracing/span_record.hpp` | 10 | 9 |
| `tracing/tracer.hpp` | 16 | 15 |
| `tracing/scoped_span.hpp` | 14 | 13 |
| `tracing/composite_trace_sink.hpp` | 16 | 15 |
| `exec/instance/detail/instance_stop.hpp` | 14 | 7 |
| `app/detail/application_impl_definitions.hpp` | 149 | 148 |
| `app/detail/telemetry_core_impl.hpp` | 95 | 94 |

### Sampled header cost (release flags, `--runs 3`)

`python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 3
--output quality/header-cost.tsv` ran on 2026-12-19/20 against the full
release COM tree (41 samples). All 41 maxima are below the 5 000 ms hard bound;
the largest median is 2 052.3 ms and the largest p95/max is 2 095.9 ms
(`app/detail/application_impl_definitions.hpp`). Unchanged samples drifted up
by 5.8–38.3 % (host load fluctuation; shared host had background CPU load), while
the converted headers dropped 28–43 %. The six newly sampled headers are
`tracing/tracer.hpp` 570.0/584.8 ms (closure 16→15),
`tracing/scoped_span.hpp` 588.4/600.0 ms (14→13),
`tracing/composite_trace_sink.hpp` 566.7/569.6 ms (16→15),
`metrics/instrument_helpers.hpp` 519.5/593.1 ms (18→18),
`app/supervision_settings.hpp` 552.6/564.1 ms (7→7) and
`logging/log_daemon_config.hpp` 494.8/504.4 ms (12→12).

Full sample before (HEAD) → after (current `quality/header-cost.tsv`):

| Header | Closure before→after | Median before→after (ms) | p95 before→after (ms) | Drift |
|---|---:|---:|---:|---:|
| `core/result.hpp` | 3→3 | 443.4→544.9 | 456.3→562.3 | +22.9 % |
| `runtime/thread_management.hpp` | 2→2 | 148.1→173.8 | 152.8→182.4 | +17.4 % |
| `chrono/timestamp.hpp` | 2→2 | 390.1→447.5 | 391.9→454.2 | +14.7 % |
| `com/pubsub/node.hpp` | 4→4 | 739.5→827.8 | 742.1→868.8 | +11.9 % |
| `contracts/app_state.hpp` | 1→1 | 215.5→239.8 | 216.3→253.4 | +11.3 % |
| `diagnostics/stopwatch_state.hpp` | 1→1 | 436.6→461.9 | 437.1→528.8 | +5.8 % |
| `logging/log_frame.hpp` | 2→2 | 443.7→490.8 | 445.8→504.7 | +10.6 % |
| `metrics/metric_snapshot.hpp` | 17→17 | 796.5→572.8 | 832.4→605.7 | −28.1 % |
| `tracing/span_record.hpp` | 10→9 | 793.4→558.8 | 802.1→578.8 | −29.6 % |
| `recorder/wire_types.hpp` | 11→11 | 459.3→531.3 | 462.0→535.6 | +15.7 % |
| `phm/checkpoint_claim.hpp` | 1→1 | 379.0→479.2 | 382.2→484.7 | +26.4 % |
| `sm/sm_manifest.hpp` | 7→7 | 482.3→585.3 | 486.4→594.3 | +21.4 % |
| `app/application.hpp` | 23→23 | 586.8→723.4 | 587.9→739.1 | +23.3 % |
| `synchro/sync_error.hpp` | 6→6 | 450.0→484.8 | 458.6→487.7 | +7.7 % |
| `exec/suite/suite_manifest.hpp` | 14→14 | 501.1→637.4 | 509.7→652.8 | +27.2 % |
| `wire/can/can_message.hpp` | 9→9 | 457.0→567.6 | 458.8→574.1 | +24.2 % |
| `hub/hub_tree.hpp` | 10→10 | 228.5→267.2 | 237.0→268.0 | +16.9 % |
| `canopen/eds_dictionary.hpp` | 9→9 | 471.6→533.9 | 484.8→543.9 | +13.2 % |
| `app/detail/application_impl_definitions.hpp` | 149→148 | 1713.9→2052.3 | 1944.6→2095.9 | +19.7 % |
| `app/detail/application_impl.hpp` | 24→24 | 520.5→719.6 | 534.7→792.8 | +38.3 % |
| `app/policies/iceoryx2_policy.hpp` | 10→10 | 738.9→841.1 | 749.0→951.4 | +13.8 % |
| `app/telemetry_core.hpp` | 7→7 | 454.2→523.3 | 456.2→544.6 | +15.2 % |
| `metrics/meter.hpp` | 11→11 | 464.6→527.9 | 483.2→566.6 | +13.6 % |
| `metrics/metric_provider.hpp` | 20→20 | 455.2→591.1 | 470.3→595.5 | +29.9 % |
| `app/detail/telemetry_core_impl.hpp` | 95→94 | 1561.3→1107.0 | 1580.5→1131.4 | −29.1 % |
| `exec/instance/detail/instance_stop.hpp` | 14→7 | 910.4→518.7 | 915.1→572.7 | −43.0 % |
| `metrics/metric_provider_config.hpp` | 6→6 | 554.8→672.8 | 560.7→685.0 | +21.3 % |
| `tracing/trace_daemon_config.hpp` | 8→8 | 461.8→576.2 | 465.6→651.2 | +24.8 % |
| `phm/phm_manifest.hpp` | 6→6 | 478.5→577.1 | 479.9→577.2 | +20.6 % |
| `recorder/recorder_daemon_config.hpp` | 0→0 | 456.8→513.0 | 456.9→530.1 | +12.3 % |
| `sm/lightweight_state_machine.hpp` | 5→5 | 460.8→539.9 | 465.0→541.7 | +17.2 % |
| `core/app_id.hpp` | 4→4 | 445.3→491.9 | 446.5→518.4 | +10.5 % |
| `synchro/sync_generator.hpp` | 28→28 | 468.5→549.1 | 473.2→554.9 | +17.2 % |
| `synchro/sync_consumer.hpp` | 34→34 | 815.7→953.8 | 821.9→1025.7 | +16.9 % |
| `synchro/sync_runner.hpp` | 36→36 | 816.8→939.3 | 819.4→963.5 | +15.0 % |
| `tracing/tracer.hpp` | 16→15 | —→570.0 | —→584.8 | new |
| `tracing/scoped_span.hpp` | 14→13 | —→588.4 | —→600.0 | new |
| `tracing/composite_trace_sink.hpp` | 16→15 | —→566.7 | —→569.6 | new |
| `metrics/instrument_helpers.hpp` | 18→18 | —→519.5 | —→593.1 | new |
| `app/supervision_settings.hpp` | 7→7 | —→552.6 | —→564.1 | new |
| `logging/log_daemon_config.hpp` | 12→12 | —→494.8 | —→504.4 | new |

### Residual exec/hub audit (task 3.4)

No structure-only edits were made; these headers are parser-free and their
measured closures/costs are recorded as residual debt:

| Header | Closure | Median / p95 (ms) | Notes |
|---|---:|---:|---|
| `exec/control/detail/execution_time_monitor.hpp` | 55 | 702.4 / 707.1 | audit only; no measurable split payoff in this wave |
| `exec/suite/detail/suite_runtime_state.hpp` | 66 | 771.7 / 776.0 | audit only; support header, future wave |
| `hub/hub_tree.hpp` | 10 | 267.2 / 268.0 | already JSON-free and small |
| `app/detail/application_impl_state.hpp` | 64 | not sampled | transitively parser-free support state |
| `exec/control/execution_manager_metrics.hpp` | 42 | not sampled | new parser-free public header |
| `exec/control/execution_manager_metric_sink.hpp` | 19 | not sampled | new parser-free public header |

### Test and gate evidence

Targeted Debug COM-free (`build-verify`) and Release COM (`build-release-com`)
builds passed and ran all affected suites (tracing, tracing COM, metrics,
metrics COM, app, app runtime COM, logging, logging COM, logging COM daemon,
instance stop, instance I/O): 6/6 Debug tests and 13/13 Release COM checks
(including `nexigen_configure_equivalence` and `nexigen_install_surface_test`).
`tests/packaging/smoke_test.sh build-release-com` passed: all 567 installed
public headers compile standalone, the install surface matches the ownership
sets, and every installed module JSON consumer links and runs.

`scripts/run-quality-gates.sh` is green after the final edits (including
`check_complexity`, `check_layering`, `check_link_graph`, `check_json_free`
242 headers, `check_header_closure` 38 rows, `check_build_budget`,
`check_public_surface` 567 headers, `check_detail_privacy`, `check_rtti_policy`,
`check_architecture_docs`, `check_traceability`, `check_vocabulary` and
`check_docs_links`).

Canonical coverage tiers were run sequentially with `-j 64` on 2026-12-20
(32 cores / 64 threads, GCC 15.2, Ninja/Make, ccache):

- `scripts/validate.sh --tier coverage --j 64`: 50/50 tests passed; total
  **28 072 / 29 065 = 96.6 %** lines, branch **15 871 / 18 680 = 85.0 %**;
  `metrics` 3 089 / 3 199 = 96.6 %, `tracing` 1 939 / 2 031 = 95.5 %,
  `app` 1 108 / 1 145 = 96.8 %, `exec` 4 743 / 4 929 = 96.2 %, `logging`
  1 886 / 1 956 = 96.4 % (ctest 240.88 s, coverage step 266 s).
- `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src scripts/validate.sh
  --tier coverage-com --j 64`: 156/156 tests passed; total
  **54 057 / 56 761 = 95.2 %** lines, branch **27 449 / 33 765 = 81.3 %**;
  `metrics` 3 157 / 3 263 = 96.8 %, `tracing` 2 328 / 2 402 = 96.9 %,
  `app` 1 853 / 1 946 = 95.2 %, `exec` 5 481 / 5 716 = 95.9 %, `com`
  2 672 / 2 750 = 97.2 % (branch 1 092 / 1 249 = 87.4 %), `synchro`
  1 215 / 1 264 = 96.1 %, `canopen` 2 746 / 2 830 = 97.0 %, `tools` 6 445 /
  6 852 = 94.1 % (ctest 461.89 s, coverage step 520 s).
  The first COM coverage pass exposed `metrics` at 96.5 % against its 96.6 %
  floor because the newly compiled `double` gauge and exponential-histogram
  scale writers were not exercised by the existing suite; existing
  `tests/metrics/{gauge,exponential_histogram}_test.cpp` gained assertions for
  those serialization paths and both tiers re-ran green. No exclusion or floor
  was changed.

Full sequential eight-cell `scripts/run-test-matrix.sh -j 64` (`NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src`)
completed all eight cells PASS with zero failures (2026-12-20, revision
`ea36ff4` plus this change's working tree): all cells `configure=PASS`,
`build=PASS`, `ctest=PASS`.

| Cell | Tests passed / total | Skipped | Build s | CTest s | Wall s |
|---|---:|---:|---:|---:|---:|
| `debug-nocom` | 128 / 130 | 2 (`can_vcan_smoke`, `nexigen_install_surface_test`) | 11.9 | 106.1 | 118 |
| `debug-com` | 236 / 237 | 1 (`can_vcan_smoke`) | 19.8 | 292.1 | 312 |
| `release-nocom` | 128 / 130 | 2 (same) | 18.8 | 100.1 | 119 |
| `release-com` | 236 / 237 | 1 (`can_vcan_smoke`) | 33.9 | 278.1 | 312 |
| `tsan-nocom` | 128 / 130 | 2 (same) | 24.5 | 215.9 | 241 |
| `tsan-com` | 236 / 237 | 1 (`can_vcan_smoke`) | 48.1 | 397.0 | 446 |
| `asan-nocom` | 128 / 130 | 2 (same) | 16.5 | 131.7 | 148 |
| `asan-com` | 236 / 237 | 1 (`can_vcan_smoke`) | 28.0 | 367.6 | 396 |

The only skips are the named pre-existing `can_vcan_smoke` (all cells) and
`nexigen_install_surface_test` (COM-free cells, where it is configured as a
skip), matching the baseline pattern in ADR 0058. `git diff --name-status`
shows only existing modified files plus the new ADR 0059 and the archived
change (`openspec/changes/archive/2026-12-20-compile-surface-wave3`); this wave
adds no new header, `.cpp`, fixture, module, edge or target (the sibling
`coverage-debt-wave2` working-tree changes, including
`tools/detail/can_hw_tool.hpp`, belong to ADR 0058). Facts after archive:
requirements 1 522 → 1 523, scenarios 4 339 → 4 342, ADRs 57 → 58 (this wave's
ADR 0059 on top of the sibling archive already at 57/336), archived changes
336 → 337; headers 620 (567 public + 53 detail), `source_cpp` 249, modules 19
and CLI tools 20 unchanged. The generated fact regions were updated with a
clean second `--write`, and `--check-change-facts` / `openspec validate
--archived` are green.
