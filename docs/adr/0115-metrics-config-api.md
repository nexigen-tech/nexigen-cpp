# ADR 0115: Metrics config API — validated construction, capacity policy and registered schemas

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `metrics-config-validation`
- **Specs:** `metrics/config-api`, `metrics/metric-provider`,
  `metrics/metrics-daemon`, `metrics/iceoryx2-metric-sink`,
  `metrics/metrics-settings`, `metrics/snapshot-format`
- **Decision:** Apply parse-don't-validate to metrics construction: add
  immutable `ValidatedMetricProviderConfig`, `ValidatedMetricDaemonConfig` and
  `ValidatedIceoryx2MetricSinkConfig` values plus `make_validated_*_config`
  factories in the existing owning headers (`metric_provider_config.hpp`,
  `metric_daemon_config.hpp`, `iceoryx2_metric_sink_config.hpp`) backed by one
  private invariant unit `src/metrics/metric_config_validation.hpp`. Group the
  eight provider capacities into `MetricCapacityConfig capacity` in
  `metric_provider_config.hpp` while preserving flat JSON keys (`max_meters` …
  `max_observable_counters`), defaults, bounds and diagnostics. `MetricProvider`,
  `Iceoryx2MetricSink` and `nexigen-metricsd` accept validated configs through
  validated constructor/load paths while raw DTOs and overloads delegate
  through the factories; `JsonFileMetricSinkConfig` remains a settings DTO.
  Register the three standalone metrics config JSON dialects as
  `metric-provider-config`, `metric-daemon-config` and
  `iceoryx2-metric-sink-config` in `quality/json-schemas.tsv` under
  `json-schema-contracts` with golden examples, partial profiles, generated
  validators in `src/metrics/generated/json_schema_validation.hpp`, field
  coverage and conformance/parity tests. Extend `quality/config-api.tsv` and
  `cmake/check_config_api.py` with the metrics raw/validated rows and module
  rules (required nested `capacity`, forbidden flat capacity fields, validated
  factory checks) without growing public headers, `source_cpp`, modules, CLI
  tools, platform contracts or contracts; runtime output, defaults, diagnostics
  and hot paths stay unchanged. This record names `metrics/config-api`,
  `metrics/metric-provider`, `metrics/metrics-daemon`,
  `metrics/iceoryx2-metric-sink`, `metrics/metrics-settings`,
  `metrics/snapshot-format`, `metric-provider-config`, `metric-daemon-config`,
  `iceoryx2-metric-sink-config`, `json-schema-contracts`, `config-api`,
  `public_headers` and `header_ratio`.
- **Gates:** `openspec validate metrics-config-validation --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`,
  `python3 cmake/check_config_api.py --root . --report`,
  `python3 tests/quality/config_api_gate_test.py`,
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 cmake/check_json_contract_generated.py --root . --report`,
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
  `python3 cmake/check_json_schema_enforcement.py --root . --report`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64` and both coverage tiers; the full eight-cell matrix is deferred to
  the final `app-settings-validation` wave.
- **Follows:** ADR 0098, ADR 0100, ADR 0101, ADR 0103, ADR 0104, ADR 0107,
  ADR 0109, ADR 0110, ADR 0111, ADR 0112, ADR 0113, ADR 0114

## Context

Before this change, metrics construction configs repeated the pre-ADR-0113
logging pattern:

- `MetricProviderConfig` was a mutable public aggregate with ten flat capacity
  fields (`max_meters`, `max_counters`, `max_gauges`, `max_states`,
  `max_statistics`, `max_explicit_histograms`, `max_exponential_histograms`,
  `max_observable_counters`) plus `collect_interval`, `background_cpus` and
  `publish_unchanged`; its `validate()` rule lived out of line in
  `src/metrics/metric_provider_config.cpp` and was only consulted at provider
  construction.
- `MetricDaemonConfig` validated service/storage/thread rules inline in its
  header at daemon startup; `Iceoryx2MetricSinkConfig` validated
  service/app-id/run-scope rules inline before sink start; `JsonFileMetricSinkConfig`
  had no invariants and remains a settings DTO.
- Invalid variants of the provider/daemon/sink config structs were
  representable through public data members and could reach provider, sink or
  daemon paths before validation rejected them.
- The provider/daemon/sink JSON dialects (`MetricProviderConfig::to_json/from_json`,
  `MetricDaemonConfig`, `Iceoryx2MetricSinkConfig`) were public external
  surfaces, but only the `metrics-config` (`metrics.json`) settings schema was
  registered in `quality/json-schemas.tsv`; structural validation and semantic
  invariants lived in different places.
- The unified config guardrail from ADR 0114 existed, but had only the migrated
  `logging` rows and rules.

## Decision

### D1. Immutable validated types and factories in existing headers

`metric_provider_config.hpp` adds `MetricCapacityConfig` grouping the eight
provider capacity fields and carries one `MetricCapacityConfig capacity{}`
member in `MetricProviderConfig` with no duplicate flat capacity members.
`MetricProviderConfig::to_string()`, JSON keys and defaults are unchanged.

The three existing owner headers also declare immutable validated classes:

- `ValidatedMetricProviderConfig` in `metric_provider_config.hpp` with read-only
  accessors `collect_interval()`, `background_cpus()`, `capacity()`,
  `publish_unchanged()` and `to_string()`;
- `ValidatedMetricDaemonConfig` in `metric_daemon_config.hpp` with accessors
  `service_name()`, `storage_directory()`, `max_storage_mb()`,
  `batch_flush_interval_ms()`, `max_metrics()`, `bg_cpu_affinity()` and
  `to_string()`;
- `ValidatedIceoryx2MetricSinkConfig` in `iceoryx2_metric_sink_config.hpp` with
  accessors `app_id()`, `service_name()`, `subscriber_max_buffer_size()` and
  `to_string()`.

Each validated type has private immutable storage, a private default
constructor, copy/move value semantics, no public data members and no setters.
`make_validated_metric_provider_config`,
`make_validated_metric_daemon_config` and
`make_validated_iceoryx2_metric_sink_config` return `core::Result<Validated*Config>`
and accept an optional `std::string_view* failure_field` sink. On success every
field value is preserved; on failure `ErrorCode::InvalidArgument` (or the
propagated `bg_cpu_affinity` validation error) is returned with the canonical
field token (`"capacity"`, `"service_name"`, `"storage_directory"`,
`"bg_cpu_affinity"`, `"app_id"`) and no partially validated value is produced.
No new public header is added; public headers stay 577 / 630.

### D2. One private invariant unit and legacy compatibility

`src/metrics/metric_config_validation.hpp` is private to `src/metrics/*.cpp`
(not installed, never included from public headers, no new `source_cpp`) and is
the single source for provider capacity bounds/total/block ceiling, daemon
service-name/storage-directory/affinity rules and sink service-name/run-scope/
app-id rules. Rule order and failure precedence match the pre-change
`MetricProviderConfig::validate()`, inline `MetricDaemonConfig::validate()` and
inline `Iceoryx2MetricSinkConfig::validate()` bodies. The legacy `validate()`
methods delegate to the shared unit, and factory equivalence tests pin valid,
invalid, precedence and atomicity behavior.

### D3. Provider, daemon and sink integration

`MetricProvider` gains public template validated-config constructor overloads
and a private validated `SinkBinding`/`DiagnosticBinding` constructor; the
validated path copies accessors without re-running config invariants, while the
raw `MetricProviderConfig` overloads validate through the factory and preserve
the historical failed-startup provider state (`InvalidArgument` reported by
`startup_status()`, methods returning `NotInitialized`). The bridge
`derive_provider_config` caller validates through the factory before constructing
the provider. `tools/nexigen-metricsd` parses JSON and obtains
`ValidatedMetricDaemonConfig` through the factory before creating the storage
directory, node, subscriber, listener or timers; session/banner/flush logic uses
the accessors and preserves missing-file `SystemError`,
malformed/invalid `InvalidArgument` and exit behavior. `Iceoryx2MetricSink`
adds a validated constructor overload; raw construction validates through the
factory, skips revalidation for valid configs and preserves the historical
`start()` `InvalidArgument` behavior for invalid raw configs. `JsonFileMetricSinkConfig`
remains a settings DTO and `metrics-config` (`metrics.json`) stays unchanged.
No hot path or `source_cpp` count changes.

### D4. Registered metrics JSON schemas, validators and coverage

`quality/json-schemas.tsv` gains three config rows under owner `metrics`,
version 1, status `stable`, consumers `metrics,clients`, ADR
`0115-metrics-config-api.md`:

- `metric-provider-config` → `schemas/config/metric-provider-config.schema.json`
- `metric-daemon-config` → `schemas/config/metric-daemon-config.schema.json`
- `iceoryx2-metric-sink-config` → `schemas/config/iceoryx2-metric-sink-config.schema.json`

Catalog counts move 19 → 22 schemas (config 15 → 18); `json-schema-catalog` and
`platform-contracts` stay at 13 contracts. The draft 2020-12 schemas describe
the current flat keys, types, bounds and `additionalProperties: true` lenient
parsers; golden valid/invalid examples live under `schemas/examples/<schema>/`.
`quality/json-schema-profiles.tsv` adds a `partial` (`required=relaxed`)
profile for each schema (17 → 20). `generate_json_schema_contracts.py` emits
validators/profile functions for the three schemas into the existing private
owner header `src/metrics/generated/json_schema_validation.hpp` (production
validators 15 → 18, profiles 17 → 20); each `from_json` consumes the generated
partial validator before projection. `quality/json-schema-field-coverage.tsv`,
the probe registry and fixtures cover every property path with `emitter`,
`parser` and `parser-partial` directions; conformance/parity tests cover valid,
invalid and partial documents. `migration_candidates=0` and `schemas_version 1`
stay unchanged.

### D5. Unified guardrail, capability, traceability, docs and facts

`quality/config-api.tsv` (`# config_api 1`) adds module `metrics` rows:
`MetricProviderConfig` 4 raw members including `capacity`, `MetricCapacityConfig`
8 members, `MetricDaemonConfig` 6, `Iceoryx2MetricSinkConfig` 3 and the three
validated types with `member = -`, role `validated-config`, ADR 0115.
`cmake/check_config_api.py` `MODULE_RULES["metrics"]` requires nested
`capacity` on `MetricProviderConfig`, forbids flattened capacity and placement
duplicate fields on the metrics raw structs, and verifies validated-type
storage/setters/factories; fixture tests cover the new module rules and failure
modes.

New capability `metrics/config-api` has 5 requirements / 20 scenarios with a
traceability row and risk row (`standard`, floor `100.0`, 20/20).
`docs/agents/metrics-config-api.md`, metrics specs/docs, quality-gates,
architecture/thread-management/observability docs, `GLOSSARY.md`,
`GLOSSARY_RUS.md`, `CHANGELOG.md`, facts/overviews, Russian `.doc` and
archive amendments are updated.

Expected final facts after archive: 19 modules; 630 headers (577 public + 53
detail); 274 `source_cpp`; 23 CLI tools; capabilities 232 → **233**;
requirements 1 852 → **1 857**; scenarios 5 600 → **5 620**; ADRs 113 → **114**;
archived changes 405 → **406**; 13 platform contracts; 22 JSON schemas.

## Rejected alternatives

- Adding per-sink validated types (including `JsonFileMetricSinkConfig`) or new
  public headers would grow the public surface and add validation where no
  invariants exist; only the three configs with real invariants get validated
  counterparts in their existing headers.
- Removing raw config DTOs or compatibility overloads in this wave would break
  callers and tests; raw DTOs remain input-only compatibility values that
  delegate through the factories while new paths consume validated values.
- Renaming placement fields (`background_cpus`, `bg_cpu_affinity`) or changing
  `metrics.json` keys/schema would alter existing external contracts and
  runtime behavior without validation benefit; capacity grouping keeps flat
  JSON keys and placement fields unchanged.
- Hand-coded JSON validators or loading schemas at runtime would duplicate the
  registered dialects and bypass generated descriptor/profile/coverage/
  enforcement gates; generated private owner validators from the catalog keep
  one source and deterministic drift checks.

## Verification

- `check_config_api.py --root . --report` reports module `metrics` with 7
  types, 21 raw members, 3 validated types and 3 headers alongside the migrated
  logging rows; fixture tests cover nested-capacity requirements, forbidden flat
  capacity fields and validated-type failures.
- `check_json_schema_compatibility.py --root . --report` accepts 22 schemas
  (config 18, `migration_candidates=0`); generated descriptors/headers/manifests
  are fresh; field coverage reports 1 065 paths / 2 137 rows / 58 probes /
  config=18; enforcement reports 20 profiles / 18 config schemas with consumed
  validators.
- Metrics provider/daemon/sink/settings/serialization tests, bridge/daemon
  tests, metrics schema conformance/parity tests and the sequential quality
  pipeline pass with zero runtime behavior drift, unchanged public header,
  `source_cpp` and CLI counts, and only existing named skips.
