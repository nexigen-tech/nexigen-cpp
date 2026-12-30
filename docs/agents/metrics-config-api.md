# Metrics config API

Public metrics construction configurations are immutable validated values in
their owning metrics headers. The authoritative registry is the module
`metrics` rows of the unified `quality/config-api.tsv`; the deterministic gate
is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0115**, **ADR 0114**,
**ADR 0120** and **ADR 0121** record the policy. See `docs/agents/config-api.md` for the
cross-module schema and `MODULE_RULES` extension workflow.

## Composition and validated types

The eight provider capacities are grouped into the immutable policy value
`MetricCapacityConfig` in
`include/nexigen/metrics/metric_provider_config.hpp` (ADR 0121):

- `MetricCapacityConfig` private storage with read-only accessors `max_meters()`
  (16), `max_counters()` (64), `max_gauges()` (64), `max_states()` (16),
  `max_statistics()` (32), `max_explicit_histograms()` (16),
  `max_exponential_histograms()` (8) and `max_observable_counters()` (64),
  nested `Builder`, static `from_json`/`to_json` and `with_*` helpers.

The former raw `MetricProviderConfig`, `MetricDaemonConfig` and
`ComMetricSinkConfig` DTOs and their compatibility overloads are retired
(ADR 0120); no alias or shim header remains. Each validated type lives in its
existing owning header (no new public header):

| Validated type | Construction entry points | Owning header |
|---|---|---|
| `ValidatedMetricProviderConfig` | nested `Builder`, static `from_json`/`to_json`, `make_validated_metric_provider_config(const Settings&, ...)` | `metrics/metric_provider_config.hpp` |
| `ValidatedMetricDaemonConfig` | nested `Builder`, static `from_json`/`to_json` | `metrics/metric_daemon_config.hpp` |
| `ValidatedComMetricSinkConfig` | nested `Builder`, static `from_json`/`to_json` | `metrics/com_metric_sink_config.hpp` |

Each validated class has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors (`collect_interval()`,
`background_cpus()`, `capacity()`, `publish_unchanged()`, `service_name()`,
`storage_directory()`, `max_storage_mb()`, `batch_flush_interval_ms()`,
`max_metrics()`, `bg_cpu_affinity()`, `app_id()`,
`subscriber_max_buffer_size()`) and `to_string()` plus free `to_string`.
`Builder::build(...)`, static `from_json(...)` and the settings factory return
`core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink: success preserves every field and
value; failure returns `ErrorCode::InvalidArgument` (or the propagated
`bg_cpu_affinity` validation error), writes the canonical field token
(`capacity`, `service_name`, `storage_directory`, `bg_cpu_affinity`, `app_id`)
and produces no partial value. `JsonFileMetricSinkConfig` is a plain sink config value; the best-effort
loader result types (`metrics::Settings`, `Settings::Options`, `Settings::Sinks`)
are immutable snapshots with read-only accessors, nested builders and private
`src/metrics/settings_staging.hpp` staging/friend helpers preserving partial
values/diagnostics (ADR 0121).

## Single invariant unit

`src/metrics/metric_config_validation.hpp` is private to `src/metrics/*.cpp`
(not installed, never included by a public header; its generated validator
pair is compiled in the owner generated unit) and is the single definition of
metrics config invariants:

- provider: per-kind capacities in canonical order against
  `ValidatedMetricProviderConfig::max_instruments_per_kind`, record-total
  `uint32_t` fit and `detail::registry_block_bytes` against the 1 GiB ceiling,
  preserving the pre-change `validate()` order and `InvalidArgument` result;
- daemon: service name required/bounded (≤ 511 B), absolute bounded storage
  directory (≤ 511 B) and `bg_cpu_affinity.validate()` when requests exist;
- sink: service-name bounds and `env_scope_accepts_service`, then non-empty
  `app_id`.

Nested builders and validated `from_json` factories delegate to this unit.
Validated `from_json` functions consume the generated structural validators
before projection; JSON defaults and diagnostics stay compatible with the
pre-change parsers.

## Provider, daemon and sink integration

- `MetricProvider` accepts only `const ValidatedMetricProviderConfig&` (public
  template and private `SinkBinding`/`DiagnosticBinding` paths) and copies the
  validated accessors without re-running config invariants. Bridge
  `derive_provider_config` callers build through the nested builder/factory
  before constructing the provider.
- `tools/nexigen-metricsd` parses JSON into `ValidatedMetricDaemonConfig`
  through its validated `from_json` factory before creating the storage
  directory/node/subscriber/listener/timers, and uses accessors for the banner,
  flush interval and history path. Missing files remain `SystemError`;
  malformed or invalid configs remain `InvalidArgument` with exit 1.
- `ComMetricSink` accepts only `const ValidatedComMetricSinkConfig&`;
  builders/factories supply immutable values and invalid inputs fail before
  port creation. `metrics.json` (`metrics-config`) is schema version 2 with
  `sinks.com` (ADR 0139): retired `sinks.iceoryx2` is rejected with a
  diagnostic naming `sinks.com`, never applied, and `sinks.com` wins when both
  keys are present.

## Registered JSON schemas and coverage

The three standalone metrics config dialects are registered in
`quality/json-schemas.tsv` under owner `metrics`, version 1, kind `config`,
consumers `metrics,clients`, ADR `0115-metrics-config-api.md`:

- `metric-provider-config` → `schemas/config/metric-provider-config.schema.json`
- `metric-daemon-config` → `schemas/config/metric-daemon-config.schema.json`
- `iceoryx2-metric-sink-config` → `schemas/config/iceoryx2-metric-sink-config.schema.json`

The provider schema describes flat `max_*` JSON keys mapped to the nested
`capacity` policy; daemon/sink schemas match their parsers and
`additionalProperties: true`. Golden valid/invalid examples live under
`schemas/examples/<schema>/`; each schema has a `partial` profile in
`quality/json-schema-profiles.tsv`. Generated validators/profile functions are
emitted in the paired private
`src/metrics/generated/json_schema_validation.{hpp,cpp}` outputs, consumed by
the three validated `from_json` functions. `quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv` and conformance/parity
tests cover every property path with `emitter`, `parser` and `parser-partial`
directions. `metrics-config` (`metrics.json`) is schema version 2 with `sinks.com`
(`service_name`/`subscriber_max_buffer_size`, ADR 0139); the loader rejects
retired `sinks.iceoryx2` with a diagnostic naming `sinks.com`, ignores its
values, returns failure while applying valid fields, and lets `sinks.com` win
when both keys exist. Serializers and suite profiles emit only `sinks.com`;
the frozen `iceoryx2-metric-sink-config` ID/file keeps its neutral historical
title/description.

## Spool tap configuration

Metric sink spool taps borrow a `com::TelemetrySpool`; callers open it from the
separate validated spool config (`ValidatedTelemetrySpoolConfig` builder or
validated JSON, registered `telemetry-spool-config` schema), documented in
`docs/agents/com-spool-config-api.md` (ADR 0118). Sink config ownership stays
unchanged.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 3`) registers module `metrics`
(14 types, 45 rows, 0 raw rows, 4 headers):

- immutable `validated-loader` snapshots: `Settings`,
  `Settings::Options`, `Sinks` with nested builders (ADR 0121);
- immutable `validated-policy`: `MetricCapacityConfig` with nested builder
  (ADR 0121);
- validated types `ValidatedMetricProviderConfig`,
  `ValidatedMetricDaemonConfig`, `ValidatedComMetricSinkConfig` with
  `member = -`, role `validated-config`, and their nested builders
  (`builder-setter`/`builder-build` rows), ADR 0120.

`cmake/check_config_api.py` `MODULE_RULES["metrics"]` requires validated,
policy and loader types with nested builders and exact methods; the shared
checks enforce private immutable storage, zero public fields, no setters,
exact builder methods and rejection of old raw member rows and raw config
types/overloads/shims. Fixture tests cover the metrics rules and failure modes.

## Review checklist

- [ ] New/changed metrics config fields are exposed through the validated
      type's nested `Builder`, `from_json` and (where applicable) settings
      factory; invariants live only in `src/metrics/metric_config_validation.hpp`.
- [ ] JSON keeps flat `max_*` keys/defaults/diagnostics mapped to
      `MetricCapacityConfig capacity` with no duplicate flattened fields.
- [ ] Validated types stay private-storage, public-data/setter-free; builder
      methods are registered and no raw config DTO/overload/shim returns.
- [ ] JSON dialect changes update the catalog row, schema, examples, partial
      profile, generated validators, coverage/probes/fixtures and all schema
      gates; `metrics.json`/platform contracts stay untouched unless justified.
- [ ] Run `python3 cmake/check_config_api.py --root . --report`,
      `python3 tests/quality/config_api_gate_test.py`,
      `python3 cmake/check_json_schema_compatibility.py --root . --report`,
      `python3 cmake/check_json_contract_generated.py --root . --report`,
      `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
      `python3 cmake/check_json_schema_enforcement.py --root . --report`,
      and `scripts/run-quality-gates.sh`; heavy builds/tests stay sequential
      with `-j 64`.

## Related records

- `docs/adr/0120-retire-raw-config-api.md`
- `docs/adr/0115-metrics-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`,
  `docs/agents/json-schema-enforcement.md`
- `openspec/specs/metrics/config-api/spec.md`
- `quality/config-api.tsv` (module `metrics` rows)

## Shared validation runtime (ADR 0123)

The generated validators/profile helpers mentioned above are thin tables,
aliases and wrappers over the single private runtime
`nexigen::core::json_schema` declared in existing
`include/nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner headers are declaration-only and
paired with compiled `src/<owner>/generated/json_schema_validation.cpp` units
(`engine_copies=0`, 390 header lines ≤ 800 and 5 426 unit lines ≤ 8 000;
manifest `# production_descriptors 3`, ADR 0126).
`quality/json-schema-profiles.tsv` is the versioned `json-schema-profiles`
platform contract (14 contracts) with baseline-aware semantic enforcement in
`check_json_schema_enforcement.py`; public headers stay 480/534/54 and
`source_cpp` is 276.
