# Metrics config API

Public metrics construction configurations are cold-path value aggregates in
their owning metrics headers. The authoritative registry is the module
`metrics` rows of the unified `quality/config-api.tsv`; the deterministic gate
is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0115** and **ADR 0114** record the
policy. See `docs/agents/config-api.md` for the cross-module schema and
`MODULE_RULES` extension workflow.

## Composition and validated types

The eight provider capacities are grouped into `MetricCapacityConfig` in
`include/nexigen/metrics/metric_provider_config.hpp`:

- `MetricCapacityConfig` members: `max_meters` (16), `max_counters` (64),
  `max_gauges` (64), `max_states` (16), `max_statistics` (32),
  `max_explicit_histograms` (16), `max_exponential_histograms` (8) and
  `max_observable_counters` (64).

`MetricProviderConfig` carries `MetricCapacityConfig capacity` plus
`collect_interval`, `background_cpus` and `publish_unchanged`; there are no
flattened duplicate capacity fields. `MetricCapacityConfig::to_string()` and
the raw provider diagnostics preserve the historical spelling/order.
`MetricDaemonConfig` and `Iceoryx2MetricSinkConfig` keep their existing fields
and placement members (`bg_cpu_affinity` and `subscriber_max_buffer_size`);
`JsonFileMetricSinkConfig` remains a settings DTO without invariants.

Each raw struct has an immutable counterpart in its existing owning header (no
new public header):

| Raw DTO | Validated type | Factory | Owning header |
|---|---|---|---|
| `MetricProviderConfig` | `ValidatedMetricProviderConfig` | `make_validated_metric_provider_config` | `metrics/metric_provider_config.hpp` |
| `MetricDaemonConfig` | `ValidatedMetricDaemonConfig` | `make_validated_metric_daemon_config` | `metrics/metric_daemon_config.hpp` |
| `Iceoryx2MetricSinkConfig` | `ValidatedIceoryx2MetricSinkConfig` | `make_validated_iceoryx2_metric_sink_config` | `metrics/iceoryx2_metric_sink_config.hpp` |

Each validated class has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors (`collect_interval()`,
`background_cpus()`, `capacity()`, `publish_unchanged()`, `service_name()`,
`storage_directory()`, `max_storage_mb()`, `batch_flush_interval_ms()`,
`max_metrics()`, `bg_cpu_affinity()`, `app_id()`,
`subscriber_max_buffer_size()`) and `to_string()` plus free `to_string`.
Factories return `core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink: success preserves every field and
value; failure returns `ErrorCode::InvalidArgument` (or the propagated
`bg_cpu_affinity` validation error), writes the canonical field token
(`capacity`, `service_name`, `storage_directory`, `bg_cpu_affinity`, `app_id`)
and produces no partial value.

## Single invariant unit

`src/metrics/metric_config_validation.hpp` is private to `src/metrics/*.cpp`
(not installed, never included by a public header, no new `source_cpp`) and is
the single definition of metrics config invariants:

- provider: per-kind capacities in canonical order against
  `MetricProviderConfig::max_instruments_per_kind`, record-total `uint32_t`
  fit and `detail::registry_block_bytes` against the 1 GiB ceiling, preserving
  the pre-change `validate()` order and `InvalidArgument` result;
- daemon: service name required/bounded (≤ 511 B), absolute bounded storage
  directory (≤ 511 B) and `bg_cpu_affinity.validate()` when requests exist;
- sink: service-name bounds and `env_scope_accepts_service`, then non-empty
  `app_id`.

The raw `validate()` methods delegate to this unit. `from_json` functions
consume the generated structural validators before projection; JSON defaults
and diagnostics stay compatible with the pre-change parsers.

## Provider, daemon and sink integration

- `MetricProvider` exposes validated-config constructor overloads (public
  template and private `SinkBinding`/`DiagnosticBinding` paths) that copy the
  validated accessors without re-running config invariants. Raw
  `MetricProviderConfig` overloads validate through the factory and preserve
  the historical failed-startup state (`startup_status()` reports
  `InvalidArgument`, methods return `NotInitialized`). Bridge
  `derive_provider_config` callers validate through the factory before
  constructing the provider.
- `tools/nexigen-metricsd` parses JSON, obtains
  `ValidatedMetricDaemonConfig` through the factory before creating the storage
  directory/node/subscriber/listener/timers, and uses accessors for the banner,
  flush interval and history path. Missing files remain `SystemError`;
  malformed or invalid configs remain `InvalidArgument` with exit 1.
- `Iceoryx2MetricSink` accepts a validated constructor overload and keeps the
  raw compatibility overload delegating through the factory; valid configs skip
  revalidation and invalid raw configs still fail `start()` with
  `InvalidArgument`. `JsonFileMetricSinkConfig` and `metrics.json` semantics
  are unchanged.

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
emitted in `src/metrics/generated/json_schema_validation.hpp`, consumed by the
three config `from_json` functions. `quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv` and conformance/parity
tests cover every property path with `emitter`, `parser` and `parser-partial`
directions. `metrics-config` (`metrics.json`) stays unchanged.

## Spool tap configuration

Metric sink spool taps borrow a `com::TelemetrySpool`; callers open it from the
separate validated spool config (`ValidatedTelemetrySpoolConfig` /
`make_validated_telemetry_spool_config`, registered `telemetry-spool-config`
schema), documented in `docs/agents/com-spool-config-api.md` (ADR 0118). Sink
config ownership stays unchanged.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 1`) registers module `metrics`:

- raw `MetricProviderConfig` (4 members including `capacity`),
  `MetricCapacityConfig` (8 members), `MetricDaemonConfig` (6 members) and
  `Iceoryx2MetricSinkConfig` (3 members);
- validated types `ValidatedMetricProviderConfig`,
  `ValidatedMetricDaemonConfig`, `ValidatedIceoryx2MetricSinkConfig` with
  `member = -`, role `validated-config`, ADR `0115-metrics-config-api.md`.

`cmake/check_config_api.py` `MODULE_RULES["metrics"]` requires nested
`capacity` on `MetricProviderConfig` and forbids flattened capacity members
(`max_meters` … `max_observable_counters`) there; the shared validated-type
checks enforce private immutable storage, zero public fields, no setters and
matching factory declarations. Fixture tests cover the metrics rules and
failure modes.

## Review checklist

- [ ] New/changed metrics config fields go through raw DTO + validated factory;
      invariants live only in `src/metrics/metric_config_validation.hpp`.
- [ ] Raw configs keep flat JSON keys/defaults/diagnostics; `MetricProviderConfig`
      composes `MetricCapacityConfig capacity` with no duplicate flat fields.
- [ ] Validated types stay private-storage, public-data/setter-free and declare
      their factories in the owning headers; registry rows use `member = -`.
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

- `docs/adr/0115-metrics-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`,
  `docs/agents/json-schema-enforcement.md`
- `openspec/specs/metrics/config-api/spec.md`
- `quality/config-api.tsv` (module `metrics` rows)
