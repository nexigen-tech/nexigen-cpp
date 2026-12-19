# Proposal

## Why

`app-compile-surface-wave2` (ADR 0047), `metrics-meter-compile-surface`
(ADR 0050) and `synchro-header-compile-surface` (ADR 0053) removed the largest
public declaration/template surfaces from the compile path. The remaining top
sampled headers are still expensive because they transitively include the full
`nlohmann/json.hpp` parser even though their JSON surfaces are declaration-only
or diagnostic-only:

| Header | Median / p95 (ms) | Closure | Current role / why parser is pulled |
|---|---:|---:|---|
| `app/detail/application_impl_definitions.hpp` | 1713.9 / 1944.6 | 149 | custom-policy core definitions; reaches parser via `app/supervision_settings.hpp` and tracing/metrics support |
| `app/detail/telemetry_core_impl.hpp` | 1561.3 / 1580.5 | 95 | TelemetryCore definitions; reaches parser via `tracing/tracer.hpp` and metrics snapshot |
| `exec/instance/detail/instance_stop.hpp` | 910.4 / 915.1 | 14 | stop-path declarations; includes `instance_lifecycle.hpp`, which drags `instance_file_io.hpp` and the parser (sample comment still says closure 109) |
| `metrics/metric_snapshot.hpp` | 796.5 / 832.4 | 17 | record/snapshot umbrella; reaches parser only through `metrics/metric_record.hpp` |
| `tracing/span_record.hpp` | 793.4 / 802.1 | 10 | public span record; includes `nlohmann/json.hpp` and `core/enum_traits.hpp` for an inline enum pair |
| `synchro/sync_runner.hpp` | 816.8 / 819.4 | 36 | already a declaration surface (ADR 0053); remains sampled |
| `com/pubsub/node.hpp` | 739.5 / 742.1 | 4 | representative sample; no parser |
| `metrics/metric_provider_config.hpp` | 554.8 / 560.7 | 6 | converted JSON-free sample; cost is its remaining closure |
| `app/application.hpp` | 586.8 / 587.9 | 23 | declaration surface |

Build-budget baseline on clean `HEAD` `ea36ff4` (2026-12-19):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 522 requirements, 4 339 scenarios, 56 ADRs,
  335 archived changes.
- `public_headers` 567; `header_ratio` 1.421 measured / 1.422 ceiling;
  `json_reach_share` 7.9 % (45 of 567 public headers);
  `json_direct_carriers` 16 of 567; `header_closure_over_50` 3 (the three
  remaining public headers `app/application_events.hpp` 55,
  `logging/iceoryx2_logger.hpp` 64 and `hw/can/com/virtual_can_driver.hpp` 60).
- `quality/header-cost.tsv` sample has 35 headers; the JSON direct-carrier keepers include
  `app/supervision_settings.hpp`, `logging/log_daemon_config.hpp`,
  `metrics/metric_record.hpp`, `metrics/instrument_helpers.hpp`, and the four
  tracing headers `span_record.hpp`, `scoped_span.hpp`, `tracer.hpp`,
  `composite_trace_sink.hpp`.

The parser reach is unnecessary in these headers: diagnostics can be written by
non-template helpers compiled into the existing module libraries, while ADL
`to_json` templates in headers remain the same API and still omit `from_json`
for factory-bound live handles. This also removes the parser from the
`application_impl_definitions`/`telemetry_core_impl` compile path without
adding a new module, header, support header, or `.cpp` file.

## What Changes

- **Stop pulling `nlohmann/json.hpp` through declaration/helper headers without
  adding surface.** Switch the owning headers to `nlohmann/json_fwd.hpp`:
  - `metrics/metric_record.hpp` (all JSON declarations are already out-of-line
    in `src/metrics/snapshot_format.cpp`);
  - `metrics/instrument_helpers.hpp` and the six concrete instrument headers:
    replace the inline `classification_json` construction with a declaration
    of a non-template writer helper taking `nlohmann::json&`; define it in the
    existing `src/metrics/snapshot_format.cpp` and update the six inline
    `to_json` bodies to call it. Exact output/keys/types stay unchanged;
  - `tracing/span_record.hpp`: use `json_fwd` and `core/enum_engine.hpp`; move
    the `SpanAttributeType` ADL `to_json`/`from_json` bodies into the existing
    `src/tracing/vocabulary_json.cpp` (declarations remain in the header);
  - `tracing/tracer.hpp`, `tracing/scoped_span.hpp` and
    `tracing/composite_trace_sink.hpp`: keep the inline `to_json` templates
    but delegate to non-template compiled helpers (declared with `json_fwd`,
    defined in existing `src/tracing/record_format.cpp`); do not add
    `from_json` to these factory-bound types;
  - `app/supervision_settings.hpp`: move the inline JSON readers and
    `from_json` bodies into the existing `src/app/supervision_settings.cpp`;
    keep exact partial-field/non-throwing behavior and diagnostics;
  - `logging/log_daemon_config.hpp`: switch to `json_fwd` (its JSON bodies
    already live in `src/logging/log_daemon_config.cpp`);
  - `exec/instance/detail/instance_stop.hpp`: include
    `exec/resource/resource_metadata.hpp` directly instead of the
    `instance_lifecycle.hpp` umbrella (the `.cpp` still includes the file-I/O
    header it needs).
- **Record and ratchet the compile-surface win.** Update
  `cmake/json-free-headers.txt` with the newly parser-free public headers;
  lower `quality/build-budget.tsv` shrink-only ceilings and targets for
  `json_reach_share` (7.9 → measured, prototype 1.8 % = 10/567) and
  `json_direct_carriers` (16 → measured, prototype 8); add/lower
  `cmake/header-closure-budget.tsv` rows for touched headers; add the newly
  measured helper headers to `cmake/header-cost-sample.txt` (35 → 41) and
  re-measure `quality/header-cost.tsv` on release flags. `public_headers`
  stays 567, `header_ratio` 1.421 (567/399), `header_closure_over_50` stays 3
  (the three public >50 headers are out of scope), `source_cpp` stays 249.
- **Spec/decision and docs.** Add a `quality/json-out-of-line` spec delta for
  compiled diagnostic/template JSON delegation and the revised non-convertible
  floor; write `docs/adr/0059-compile-surface-wave3.md` with baseline,
  prototype measured graph counts, sampled cost before/after and residual
  floors; update `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md` refinement log, `docs/architecture.md`,
  architecture/project overviews, traceability, `CHANGELOG.md` and Russian
  paired exports if changed.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/json-out-of-line`: adds the rule that a public header whose inline
  template or diagnostic helper serializes to `nlohmann::json` delegates the
  construction to a compiled non-template helper in the owning module's
  existing unit, includes only `json_fwd.hpp`, preserves exact JSON output and
  omits `from_json` for factory-bound live handles; the JSON-free list and
  budget ceilings/targets are lowered to the measured floor.

## Impact

- **Files:** `include/nexigen/metrics/{metric_record,instrument_helpers,
  counter,gauge,state_gauge,descriptive_statistics,explicit_histogram,
  exponential_histogram}.hpp`, `src/metrics/snapshot_format.cpp`,
  `include/nexigen/tracing/{span_record,tracer,scoped_span,
  composite_trace_sink}.hpp`, `src/tracing/{vocabulary_json,record_format}.cpp`,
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
  `CHANGELOG.md`, generated facts/doc pairs and
  `openspec/changes/compile-surface-wave3/specs/quality/json-out-of-line/spec.md`.
  No new public or support header, no new `.cpp`, module, rank, edge or target.
- **Behavior / performance / memory:** diagnostics JSON and formatter output
  are byte-identical; no runtime hot-path, allocation, lock, latency or
  behavior change. Compile-time front-end cost drops by removing parser
  includes; measured targets are recorded in ADR 0059 (all sampled maxima must
  stay below the 5 000 ms hard bound; no other sample may regress beyond run
  drift).
- **Gates:** `check_json_free.py`, `check_build_budget.py`,
  `check_header_closure.py`, `check_public_surface.py`,
  `check_detail_privacy.py`, `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py`, `check_architecture_docs.py`,
  `check_traceability.py`, `check_vocabulary.py`, `scripts/run-quality-gates.sh`,
  `nexigen_json_free_gate`, tracing/metrics/app/logging/exec tests, coverage
  tiers (sequential), and full eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** capabilities 198, requirements 1 522 → 1 523,
  scenarios 4 339 → 4 342, ADRs 56 → 57, archived changes 335 → 336; headers
  620 (567 public + 53 detail), `source_cpp` 249, modules 19, CLI tools 20
  unchanged.
  _Historical planning projection: this predates the sibling
  `coverage-debt-wave2` archive (ADR 0058) landing in the shared tree before
  this change was archived. The final recorded facts are ADRs 57 → 58 and
  archived changes 336 → 337 (see archived `expected-facts.tsv` and ADR 0059);
  requirements/scenarios and all other counts are unchanged._
