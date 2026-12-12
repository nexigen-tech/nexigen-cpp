# ADR 0033 — Out-of-line JSON wave 2: tracing, metrics, synchro, app

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/{tracing,metrics,synchro,app}/**`,
  `src/tracing/*_json.cpp`, `src/metrics/*_json.cpp`,
  `src/synchro/*_json.cpp`, `src/app/*_json.cpp`,
  `cmake/json-free-headers.txt`, `cmake/check_build_budget.py`,
  `quality/build-budget.tsv`, `cmake/header-cost-sample.txt`,
  `quality/header-cost.tsv`, `TODO.md`, `CHANGELOG.md`,
  `docs/agents/quality-gates.md`, `scripts/validate.sh`,
  `cmake/coverage-exclusions.tsv`, `AGENTS.md`,
  `tests/tools/can_tool_common_test.cpp`
- **Change:** `openspec/changes/json-out-of-line-wave-2`
- **Spec:** `quality/json-out-of-line`
- **Gates:** `cmake/check_json_free.py`, `cmake/check_build_budget.py`,
  `cmake/audit_json_carriers.py`, `cmake/measure_header_cost.py`,
  `cmake/coverage_report.py`, `tests/packaging/smoke_test.sh` (installed
  consumer)

## Context

Wave 1 (ADR 0032, change `json-out-of-line-modules`) converted `exec`, `chrono`
and `canopen`: `json_direct_carriers` 222 → 155 and `json_reach_share`
67.2 % → 50.9 % (290 of 570). The recipe is fixed: a public header declares its
non-template `to_json`/`from_json` pair with `<nlohmann/json_fwd.hpp>`, the
definition compiles in the module library, the header replaces
`core/enum_traits.hpp` with the JSON-free `core/enum_engine.hpp` when it only
needs the vocabulary names, and the header joins `cmake/json-free-headers.txt`
when its closure allows it.

Wave 2 is the next four modules by convertible count. It is also the wave that
crosses the 40 % ambition: `tracing`, `metrics`, `synchro` and `app` hold 73
direct carriers, 65 of them convertible.

## Baseline

Measured 2026-12-12 on the change tree, reproduced with
`python3 cmake/audit_json_carriers.py --root .` and
`python3 cmake/check_build_budget.py`.

| Fact | Measured |
|---|---|
| Public headers (`public_headers`) | 570 |
| Public headers reaching `nlohmann/json.hpp` | 290 of 570 = **50.9 %** |
| Public headers including the parser directly | **155** |
| Direct carriers in the four wave modules | **73** |
| Convertible non-template pair headers in the wave | **65** |
| Direct carriers that keep the parser in the wave | **8** |

Per module, exactly as `audit_json_carriers.py --table` reports:

| Module | Public | Direct | Convertible | Keepers |
|---|---:|---:|---:|---:|
| `tracing` | 31 | 24 | 20 | 4 |
| `metrics` | 43 | 18 | 16 | 2 |
| `synchro` | 23 | 15 | 15 | 0 |
| `app` | 29 | 16 | 14 | 2 |

### Non-convertible direct carriers (keepers)

| Header | Why the parser stays |
|---|---|
| `tracing/composite_trace_sink.hpp` | Template pair. |
| `tracing/scoped_span.hpp` | Template pair. |
| `tracing/span_record.hpp` | Span-attribute document reader (`parse_attribute`). |
| `tracing/tracer.hpp` | Template pair. |
| `metrics/instrument_helpers.hpp` | Returns `nlohmann::json`. |
| `metrics/metric_record.hpp` | Sink-record document reader (`from_json_sink_record`). |
| `app/policies/iceoryx2_policy.hpp` | Template pair. |
| `app/supervision_settings.hpp` | Supervision settings readers. |

The proposal named `tracer_provider` as the fourth `tracing` keeper. The
committed analysis disagrees: `tracer_provider.hpp` has no pair at all and
includes the parser only as an unused include, while `span_record.hpp` keeps a
document reader. The measured keeper set above is the one this wave preserves;
the proposal's parenthetical is superseded here rather than carried forward.

### Simulated outcome

Two simulations over the include graph (`audit_json_carriers.py --ladder`):

| Model | Result | Reproduces |
|---|---|---|
| Conservative: only the parser include leaves the converted header | 46.7 % (266 reaching) | yes |
| Design recipe: also `enum_traits` → `enum_engine` | **41.8 % (238 reaching), direct 90** | yes |
| Proposal's projection for the design recipe | 40.5 % (231 reaching) | **no** |

The 40.5 % projection is superseded by the measured 41.8 %. The difference is
7 headers that reach the parser through project headers which this wave does
not touch: `tracing/span_record.hpp` (keeper) and the later-wave carriers
`core/app_id.hpp`, `core/settings_diagnostic.hpp`, `logging/settings.hpp`.
The design treats a ceiling as measurement-driven (D4), so the ceiling is set
from the achieved number, not from the projection.

### Expected non-listable headers

A converted header can join `cmake/json-free-headers.txt` only when its
post-conversion closure reaches no parser carrier. The simulation above finds
**22** converted headers that cannot be listed yet (the proposal expected 15;
the carriers differ from the ones it named):

| Converted header | Carrier that still keeps it off the list |
|---|---|
| `tracing/chrome_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/concepts/tracer_concept.hpp` | `tracing/span_record.hpp` |
| `tracing/console_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/iceoryx2_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/json_file_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/null_trace_sink.hpp` | `tracing/span_record.hpp` |
| `tracing/span_frame.hpp` | `tracing/span_record.hpp` |
| `tracing/tracer_provider.hpp` | `tracing/scoped_span.hpp` |
| `tracing/iceoryx2_trace_sink_config.hpp` | `core/app_id.hpp` |
| `tracing/tracing_settings.hpp` | `core/settings_diagnostic.hpp` |
| `metrics/iceoryx2_metric_sink_config.hpp` | `core/app_id.hpp` |
| `metrics/metric_batch_snapshot.hpp` | `metrics/metric_record.hpp` |
| `metrics/metric_frame.hpp` | `metrics/metric_record.hpp` |
| `metrics/metric_provider.hpp` | `metrics/instrument_helpers.hpp` |
| `metrics/metrics_settings.hpp` | `core/settings_diagnostic.hpp` |
| `app/app_settings.hpp` | `app/supervision_settings.hpp` |
| `app/app_settings_paths.hpp` | `core/settings_paths.hpp` |
| `app/policies/console_policy.hpp` | `logging/settings.hpp` |
| `app/policies/file_policy.hpp` | `logging/settings.hpp` |
| `app/policies/null_policy.hpp` | `logging/settings.hpp` |
| `app/telemetry_identity.hpp` | `core/app_id.hpp` |
| `app/telemetry_layout.hpp` | `app/app_settings.hpp` → `app/supervision_settings.hpp` |

All 65 conversions still count for `json_direct_carriers`; the 22 join the
JSON-free list in the wave that converts their carrier (wave 3 for `logging`,
wave 4 for `core`, plus the keepers that the parser program targets).

## Decision

### D1. `enum_traits` → `enum_engine` is part of every conversion

Same as ADR 0032. A converted header that needs the vocabulary names includes
`core/enum_engine.hpp`; only the unit that defines the pair includes
`core/enum_traits.hpp`.

### D2. Per-module commits with their own ceilings

Order: `tracing` (20), `metrics` (16), `synchro` (15), `app` (14). Each commit
converts the module, adds its unit(s), runs its suite, lowers both ceilings and
records the value.

### D3. Converted-but-not-listable headers are recorded, not hidden

The 21 rows in the table above are the wave's honest record. They are updated
here if the measurement after conversion differs.

### D4. Ceilings follow measurement, not the projection

The measured values replace the projection: the share ceiling is set from
`check_build_budget.py` after the four commits, the direct-carrier ceiling from
the same run. A deviation from 41.8 % / 90 is explained here.

### D5. Sample and tests

- `header-cost` sample: the two heaviest converted headers of the wave.
- Tests: each module's suite passes unchanged; the JSON round trips stay covered
  by the existing tests; coverage keeps the module floors (`tracing` 95.3,
  `metrics` 95.8, `synchro` 95.0, `app` 96.7 line, and their branch floors).
- Coverage: the new units are scored in their module; the existing round-trip
  tests cover them; floors are re-measured, never lowered. `synchro` compiles
  only in the COM build, so its floor is enforced by
  `scripts/validate.sh --tier coverage-com` (the same gate as the CI
  `coverage-com` job); the COM-only units are scored there, not in the plain
  `--tier coverage` tree.
- Packaging: one installed consumer per module calls a converted pair and links
  against the prefix.

## Per-module commits

Each module was converted, added to the list, and had its ceilings lowered in
one step, in the order below. The direct-carrier and share figures are
`check_build_budget.py` after that step.

| Step | Module | Converted | New units | Direct carriers | Share |
|---|---|---:|---|---:|---:|
| baseline | — | 0 | — | 155 | 50.9 % |
| 1 | `tracing` | 20 | `vocabulary_json.cpp`, `null_tracer_json.cpp`, `com/iceoryx2_trace_sink_json.cpp` | 135 | 48.4 % |
| 2 | `metrics` | 16 (+ `null_metric_sink` transitively) | `vocabulary_json.cpp`, `null_metric_sink_json.cpp` | 119 | 46.5 % |
| 3 | `synchro` | 15 | `vocabulary_json.cpp` | 104 | 43.2 % |
| 4 | `app` | 14 | `vocabulary_json.cpp`, `policies_json.cpp` | **90** | **41.8 %** |

`tracing/iceoryx2_trace_sink.hpp` is COM-facing, so its definition compiles in
the COM-gated unit and `nexigen_tracing_com` became a compiled static library
(it was header-only INTERFACE). `metrics/null_metric_sink.hpp` is not a direct
carrier but its inline pair reached the parser through the converted umbrella
`metric_snapshot.hpp`, so it moved too; that is the same transitive effect wave
1 saw with three headers.

## The 40 % milestone

The proposal expected 40.5 % and concluded that the 40 % ambition would be
crossed one wave earlier than ADR 0032 projected. The measured **41.8 %** does
not support that conclusion: the milestone stays in wave 3, exactly where ADR
0032 placed it. The projection was optimistic by seven headers
(`span_record` plus the later-wave carriers listed above); it is corrected here
rather than carried into the milestone record. The pair program still reaches
the 40 % ambition in wave 3, and the 12.6 % floor remains wave 4.

## Consequences

- Wave 2 converts 65 direct headers (plus `null_metric_sink` transitively),
  taking direct carriers 155 → 90 and the share 50.9 % → 41.8 %. The 60 %
  milestone remains a wave-1 outcome; the 40 % milestone remains a wave-3
  outcome.
- The 22 converted-but-not-listable headers stay counted as converted and join
  `cmake/json-free-headers.txt` when their carrier moves (wave 3 for
  `logging/settings.hpp`, wave 4 for the `core` carriers, the parser program for
  the keepers).
- A consumer of a converted header no longer compiles the parser; a consumer
  that serialises resolves the definition from the module archive unchanged.
- `nexigen_tracing_com` is now a compiled archive, so a COM consumer that
  serialises the iceoryx2 trace sink links its definition from that archive.

## Non-Goals

- Converting the eight keepers (template pairs, document readers).
- Waves 3–4.
- Changing `core/enum_traits.hpp` itself.
- Any output, type, namespace or runtime behaviour change.


## Measurements after wave 2

`cmake/check_build_budget.py` on the change tree,
`cmake/measure_header_cost.py --build-dir build-release-com` (three runs per
header), 2026-12-12:

| Fact | Before | After |
|---|---:|---:|
| `json_direct_carriers` | 155 | **90** |
| `json_reach_share` | 290 / 570 = 50.9 % | **238 / 570 = 41.8 %** |
| `public_headers` | 570 | 570 |
| `header_ratio` | 1.579 | 1.545 (eight new units) |
| `header_closure_over_50` | 23 | 23 |
| `metrics/metric_provider_config.hpp` standalone (wave-2 sample) | not sampled | **509.6 ms** |
| `tracing/trace_daemon_config.hpp` standalone (wave-2 sample) | not sampled | **473.8 ms** |
| COM coverage `synchro` (fresh `--tier coverage-com` tree) | 90.9 % (stale-note tree) | **95.0 % (1112/1171)** |

The projection held for the direct carriers (90) and missed the share by 1.3
points (41.8 % versus 40.5 %); the simulation in the baseline section predicts
the measured value exactly, so the projection was the outlier, not the tree.
Both wave-2 samples land inside the design's 0.1–0.6 s band, unlike wave 1:
they are the two heaviest headers whose conversion actually removed the parser
from the closure (the two heaviest converted headers overall,
`app/app_settings.hpp` and `app/telemetry_layout.hpp`, still measure about
3.9 s because they carry the app settings family's wide closure through
`supervision_settings.hpp`). The sample rule is therefore recorded as
"heaviest *JSON-free* converted header", which is the cost the change targets.

The COM coverage lane was repaired as part of this wave: the two include-only
app units (`src/app/application.cpp`, `src/app/application_null.cpp`) are now
declared in `cmake/coverage-exclusions.tsv` (gcov attributes no line of their
own to score), and `scripts/validate.sh --tier coverage-com` runs the CI
`coverage-com` gate from a fresh tree. On that run `synchro` measures **95.0 %**
(1112/1171), meeting its floor, alongside `metrics` 96.1, `tracing` 96.9,
`app` 94.7 and aggregate 94.8. The stale-note tree that reported 90.9 % has
been removed; the report globs every `.gcno`, so a tree left by an older
generator is not a valid measurement.
