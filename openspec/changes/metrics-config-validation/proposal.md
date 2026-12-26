# Proposal

## Why

Metrics construction configs repeat the pre-ADR-0113 logging pattern:

- `MetricProviderConfig` is a mutable public aggregate with ten flat capacity
  fields (`max_meters`, `max_counters`, `max_gauges`, `max_states`,
  `max_statistics`, `max_explicit_histograms`, `max_exponential_histograms`,
  `max_observable_counters`, plus interval/placement/publish_unchanged); its
  invariant `validate()` is out-of-line and only called at construction time;
- `MetricDaemonConfig` validates service/storage/thread rules inline at startup
  (`tools/nexigen-metricsd` loads JSON then calls `validate()`);
- `Iceoryx2MetricSinkConfig` validates service/app-id/run-scope inline before
  sink construction; `JsonFileMetricSinkConfig` has no invariants and remains
  a settings DTO;
- provider/daemon/sink JSON dialects (`MetricProviderConfig::to_json/from_json`,
  `MetricDaemonConfig`, `Iceoryx2MetricSinkConfig`) are public API surfaces but
  only the `metrics-config` settings schema is registered; structural JSON
  validation and semantic invariants live in different places;
- 314 references touch metrics config types across modules/tools/tests, and
  invalid capacity/placement/service values can be constructed and passed to
  `MetricProvider`, sinks or the daemon before validation fails.

Metrics is therefore the highest-value first validation wave after the shared
guardrail: it has real cross-field/capacity invariants, duplication between
`validate()`/JSON/parser checks, and an obvious capacity-policy grouping
opportunity (`MetricCapacityConfig`) analogous to logging's nested policies.

This change depends on `config-api-guardrail` (unified
`quality/config-api.tsv` / `check_config_api.py`). It adds immutable
`Validated*Config` values/factories in existing metrics headers, centralizes
invariants in a private unit, groups provider capacity fields, wires validated
paths into provider/daemon/sink while keeping raw overloads compatible, and
registers the three external metrics config JSON dialects with schema
validation/coverage.

Baseline on clean `HEAD 57dc2372` (after `validated-logger-config`): 19
modules, 630 headers (577 public + 53 detail), 274 `source_cpp`, 23 CLI tools,
231 capabilities, 1 848 requirements, 5 584 scenarios, 112 ADRs, 404 archived
changes; scenario map 2 746 / 5 584 = 49.18 % (70 gates + 231 floors); 13
contracts; 19 JSON schemas.

## What Changes

- **Validated types/factories in existing headers:**
  `ValidatedMetricProviderConfig` (`metric_provider_config.hpp`),
  `ValidatedMetricDaemonConfig` (`metric_daemon_config.hpp`),
  `ValidatedIceoryx2MetricSinkConfig` (`iceoryx2_metric_sink_config.hpp`) with
  private storage/read-only accessors and `make_validated_*_config` factories
  returning `core::Result`/optional field token; no new public headers.
- **Group provider capacities:** add `MetricCapacityConfig` in existing
  `metric_provider_config.hpp` grouping the eight capacity fields; raw
  `MetricProviderConfig` carries `MetricCapacityConfig capacity` (no duplicate
  flat fields); JSON keys/defaults/diagnostics stay identical.
- **Private invariant unit:** `src/metrics/metric_config_validation.hpp`
  centralizes provider capacity/interval/placement, daemon service/storage/
  thread and sink service/app-id/run-scope rules, preserving existing
  `validate()`/error behavior; `from_json` structural validation uses generated
  validators, semantic projection uses factories.
- **Production integration:** `MetricProvider` validated constructor overloads
  (template and internal `SinkBinding` paths), raw overloads delegate through
  factories; `nexigen-metricsd` loads and validates `ValidatedMetricDaemonConfig`
  before creating resources; `Iceoryx2MetricSink` validated constructor
  overload; raw compatibility maintained; `JsonFileMetricSinkConfig` remains
  settings DTO. Existing settings/apply_to mapping unchanged.
- **JSON schema registration:** add `metric-provider-config`,
  `metric-daemon-config`, `iceoryx2-metric-sink-config` config schemas
  (catalog 19 -> 22, config 15 -> 18) with ADR 0115, golden valid/invalid
  examples, `partial` profiles, generated validators in existing
  `src/metrics/generated/`, production manifest updates, field coverage
  emitter/parser/parser-partial rows/probes/fixtures, conformance/parity tests;
  `metrics-config` unchanged.
- **Unified guardrail rows/rules:** extend `quality/config-api.tsv` (from
  `config-api-guardrail`) with metrics raw/validated types and rules
  (nested capacity requirement, forbidden flat capacities, validated factory
  checks); update gate fixture test; traceability/risk row
  `metrics/config-api`, ADR 0115, docs, changelog, facts/overview/Russian
  doc/amendments.
- No runtime output/behavior/default/hot-path change; no new public header/
  module/target/CLI/`source_cpp`; contracts 13.

## Capabilities

### New Capabilities

- `metrics/config-api`: immutable validated metrics configs/factories,
  centralized invariants, grouped `MetricCapacityConfig`, validated
  provider/daemon/sink paths, three registered metrics config JSON schemas and
  unified guardrail/docs (5 requirements, 20 scenarios).

### Modified Capabilities

_None in the new-capability delta; affected metrics specs are updated in place
for validated construction/capacity grouping/JSON dialects as recorded in ADR
0115._

## Impact

- **Performance/latency/memory:** cold construction/parsing only; no hot-path
  allocation/latency or runtime behavior change.
- **Code/build:** existing metrics headers/sources (`metric_provider_config.*`,
  `metric_daemon_config.*`, `iceoryx2_metric_sink_config.*`,
  `metric_provider.*`, `iceoryx2_metric_sink.*`,
  `tools/nexigen-metricsd/main.cpp`, bridge config derivation/callers/tests),
  private `src/metrics/metric_config_validation.hpp`; no new public header or
  `source_cpp`.
- **JSON schemas/gates:** `quality/json-schemas.tsv` (+3 rows, 19 -> 22),
  `schemas/config/{metric-provider-config,metric-daemon-config,iceoryx2-metric-sink-config}.schema.json`,
  examples, `quality/json-schema-profiles.tsv` (+3 `partial`),
  `quality/json-schema-field-coverage.tsv` + probes/fixtures, generated
  `src/metrics/generated/json_schema_validation.hpp`/manifests,
  `quality/config-api.tsv` + metrics rules in `check_config_api.py` and fixture
  test, traceability/risk rows, scenario map/floors.
- **Specs/docs:** new `metrics/config-api` spec; ADR 0115; updates to metrics
  specs/docs, architecture, thread/observability docs, quality-gates,
  glossaries, CHANGELOG, facts/overview/Russian doc/amendments.
- **Gates:** `openspec validate metrics-config-validation --strict`;
  `check_config_api --report`; `check_json_schema_compatibility` (22 schemas);
  `check_json_contract_generated`; `check_json_schema_field_coverage`;
  `check_json_schema_enforcement`; metrics/bridge/daemon tests; quality gates,
  sequential CI/coverage (full eight-cell matrix deferred to the final
  `app-settings-validation` wave).
- **Expected facts after archive (cumulative after
  `config-api-guardrail` + this wave):** modules 19; headers 630 (577+53);
  `source_cpp` 274; CLI 23; capabilities **231 -> 233** (includes guardrail
  wave's 232); requirements **1 848 -> 1 857**; scenarios **5 584 -> 5 620**;
  ADRs **112 -> 114**; archived changes **404 -> 406**; contracts 13; schemas
  19 -> 22.
