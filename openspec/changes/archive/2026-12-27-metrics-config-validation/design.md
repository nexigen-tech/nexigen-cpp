# Design

## Context

See `proposal.md` — Why. Baseline facts on `HEAD 57dc2372`: 19 modules, 630
headers (577+53), 274 `source_cpp`, 23 CLI, 231 capabilities, 1 848
requirements, 5 584 scenarios, 112 ADRs, 404 archived changes; 19 JSON schemas
(15 config), 13 platform contracts; 70 ratchet gates / 231 risk floors;
`quality/scenario-map.tsv` 2 746 / 5 584 = 49.18 %.

Current metrics config surface:

- `MetricProviderConfig` (`include/nexigen/metrics/metric_provider_config.hpp`,
  ~150 lines): `collect_interval`, `background_cpus`, 8 flat `max_*` capacity
  fields, `publish_unchanged`; `validate()` out-of-line in
  `src/metrics/metric_provider_config.cpp` using
  `detail::registry_block_bytes`/kind table; JSON keys `collect_interval_ns`,
  `background_cpus`, `max_*`, `publish_unchanged`; consumed by
  `MetricProvider` template/private constructors (`metric_provider.hpp`),
  bridge `derive_provider_config`, tests/tools.
- `MetricDaemonConfig` (`metric_daemon_config.hpp`): service_name,
  storage_directory, max_storage_mb, batch_flush_interval_ms, max_metrics,
  `ThreadSpec bg_cpu_affinity`; inline `validate()`; JSON
  `to_json/from_json` in `metric_daemon_config.cpp` (defaults assembled first,
  missing/wrong fields keep defaults); consumed by
  `tools/nexigen-metricsd/main.cpp` load_config/run_session.
- `Iceoryx2MetricSinkConfig` (`iceoryx2_metric_sink_config.hpp`): app_id,
  service_name, subscriber_max_buffer_size; inline `validate()` (service
  bounds/run-scope, app id); JSON cpp; passed to
  `Iceoryx2MetricSink(const Iceoryx2MetricSinkConfig&, com::Node*, ...)`.
- `JsonFileMetricSinkConfig` (`json_file_metric_sink_config.hpp`): path,
  app_name, append — no invariants, settings DTO; left raw.
- Existing schema `metrics-config` (`schemas/config/metrics-config.schema.json`)
  describes `metrics.json` settings (`loaded`, `collect_interval_ns`,
  `max_meters`, `max_counters`, `max_gauges`, `max_statistics`,
  `max_explicit_histograms`, `max_exponential_histograms`, `sinks`,
  `diagnostics`); provider struct also has `background_cpus`,
  `max_states`, `max_observable_counters`, `publish_unchanged` outside that
  settings dialect. Its generated validator covers settings loaders in
  `src/metrics/metrics_settings.cpp`; daemon/sink/provider standalone JSON
  dialects are not separately schematized.
- Unified guardrail `quality/config-api.tsv`/`check_config_api.py` (change
  `config-api-guardrail`, ADR 0114) is the prerequisite; metrics rows/rules
  extend it.
- JSON schema tooling (ADR 0109-0111, 0113): `quality/json-schemas.tsv`,
  `json-schema-profiles.tsv`, `json-schema-field-coverage.tsv`, generator
  `cmake/generate_json_schema_contracts.py`, owner validator header
  `src/metrics/generated/json_schema_validation.hpp` for `metrics-config`.

## Goals / Non-Goals

**Goals:**

- Immutable `ValidatedMetricProviderConfig`, `ValidatedMetricDaemonConfig`,
  `ValidatedIceoryx2MetricSinkConfig` with factories and private centralized
  invariant unit; raw DTOs retained as input/compat; provider/daemon/sink
  consume validated values.
- Group provider capacities into `MetricCapacityConfig` while preserving JSON
  key names/defaults/diagnostics.
- Register the three standalone external metrics config JSON dialects with
  schemas/examples/profiles/generated validators/field coverage/conformance.
- Preserve provider/sink/daemon behavior, settings `metrics.json` contract,
  errors/defaults/hot paths; no public header count growth.

**Non-Goals:**

- No `JsonFileMetricSinkConfig` validated type (no invariants; settings DTO);
  no change to `metrics-config`/`metrics.json` schema or config semantics.
- No new public header/module/rank/CLI/`source_cpp`; no runtime schema/Python
  dependency; no hot-path changes; no placement field rename on metrics
  daemon/provider (`background_cpus`/`bg_cpu_affinity` remain as existing
  single fields).
- No removal of raw config DTOs/overloads in this wave (compat retained; future
  deprecation would be separate ADR under rule 8.4).

## Decisions

### D1. Validated types and factories

- In `metric_provider_config.hpp`:
  - `struct MetricCapacityConfig { uint32 max_meters{16}; max_counters{64};
    max_gauges{64}; max_states{16}; max_statistics{32};
    max_explicit_histograms{16}; max_exponential_histograms{8};
    max_observable_counters{64}; to_string(); };`
  - `MetricProviderConfig{collect_interval, background_cpus,
    MetricCapacityConfig capacity{}, bool publish_unchanged{true}}` (no
    duplicate flat capacities); `validate()` compatibility method retained
    delegating to validation unit.
  - `class ValidatedMetricProviderConfig` private copy of fields/accessors
    (`collect_interval()`, `background_cpus()`, `capacity()`,
    `publish_unchanged()`, `to_string()`), private constructor/friend factory;
    `core::Result<ValidatedMetricProviderConfig>
    make_validated_metric_provider_config(const MetricProviderConfig&,
    std::string_view* failure_field = nullptr) noexcept`.
- In `metric_daemon_config.hpp`: `class ValidatedMetricDaemonConfig` with
  accessors for service/storage/max_storage_mb/flush_interval/max_metrics/
  bg_cpu_affinity and factory; validation delegates to shared unit.
- In `iceoryx2_metric_sink_config.hpp`: `class
  ValidatedIceoryx2MetricSinkConfig` accessors app_id/service_name/
  subscriber_max_buffer_size and factory.
- All validated types live in existing owner headers (no new public headers);
  private fields/constructors, copyable/movable, `to_string()` diagnostics
  matching raw; JSON serialization stays on raw config types.

### D2. Centralized private validation

`src/metrics/metric_config_validation.hpp` (private, included by existing
`src/metrics/*.cpp` and factory definitions; no new `source_cpp`) provides
inline rules matching current logic/order:
- provider: per-kind capacity ≤ `max_instruments_per_kind`, total record count
  fits `uint32`, `detail::registry_block_bytes(cfg)` ≤ `max_registry_block_bytes`
  (reusing provider kind table), placement `background_cpus` validity if
  required by current behavior; exact error `InvalidArgument`;
- daemon: service_name required/bounded (≤511), storage_directory absolute/
  bounded, bg_cpu_affinity.validate when has_requests; preserve current error
  behavior;
- iceoryx2 sink: service_name bounds/run-scope check (`env_scope_accepts_service`),
  app_id non-empty;
- factories set optional `failure_field` token on failure (order matching
  current `validate()`/tests; provider field tokens capacity/interval etc as
  existing tests/logs imply). Legacy `validate()` methods delegate; `from_json`
  uses generated schema structural validation (partial/full as appropriate)
  before projection; settings loader behavior unchanged.
- Provider capacity grouping maps JSON keys flat (`max_meters`...) <-> nested
  `capacity.max_*`; `to_string()` and diagnostics preserve order/spelling;
  tests cover.

### D3. Provider/daemon/sink integration

- `MetricProvider` (`metric_provider.hpp`):
  - public template constructors accept `const ValidatedMetricProviderConfig&`
    in addition to raw `MetricProviderConfig`; validated constructors pass
    validated accessors to private `MetricProvider(const Validated..., SinkBinding, DiagnosticBinding)`.
  - raw overloads call `make_validated_metric_provider_config`; on failure
    preserve existing behavior (how currently `validate()` failure handled?
    provider constructor asserts/logs? Keep exact path; validated overload
    skips revalidation). No new allocation/hot-path impact.
  - private constructor stores validated/copy of config fields as needed.
- `nexigen-metricsd` load_config: parse JSON -> call factory -> return
  validated config/Status; run_session/session takes `ValidatedMetricDaemonConfig`;
  preserve error returns (`SystemError` missing file, `InvalidArgument` parse/
  validate) and `flush_interval_of`/banner semantics.
- `Iceoryx2MetricSink`: add validated constructor overload
  `Iceoryx2MetricSink(const ValidatedIceoryx2MetricSinkConfig&, com::Node*, ...)`;
  raw constructor delegates through factory; existing runtime validation calls
  replaced/relegated consistently.
- Bridge `derive_provider_config` returns raw MetricProviderConfig then caller
  validates through factory before constructing provider; preserve fallback
  behavior/errors.
- `JsonFileMetricSinkConfig` untouched; `metrics-config` settings schema
  unchanged.

### D4. JSON schema registration and coverage

- Add catalog rows (`quality/json-schemas.tsv`, `schemas_version 1`, kind
  `config`, owner `metrics`, version 1, status `stable`, consumers
  `metrics,clients`, ADR `0115-metrics-config-api.md`):
  - `metric-provider-config` -> `schemas/config/metric-provider-config.schema.json`
  - `metric-daemon-config` -> `schemas/config/metric-daemon-config.schema.json`
  - `iceoryx2-metric-sink-config` -> `schemas/config/iceoryx2-metric-sink-config.schema.json`
  Catalog 19 -> 22 (config 15 -> 18); `json-schema-catalog` row unchanged.
- Schema files matching current JSON dialect (draft 2020-12, object,
  additionalProperties true for lenient unknown keys, keys/bounds/types enums
  as parsers accept); valid/invalid golden examples (including capacity bounds,
  daemon paths, sink service/app id; legacy keys if any).
- Add `partial` profile rows for three config schemas in
  `quality/json-schema-profiles.tsv`; regenerate descriptors/manifests so
  `src/metrics/generated/json_schema_validation.hpp` includes validators/
  profiles for the three schemas; integrate generated validation in metrics
  config `.cpp`/daemon loader before projection/factory with consumed result.
- Extend `quality/json-schema-field-coverage.tsv`, probe registry and fixtures
  with emitter/parser/parser-partial rows for all properties; extend parity/
  conformance tests with metrics config fixtures; extend metrics settings tests
  if needed. Exact paths/rows/probes measured/recorded in ADR 0115.

### D5. Unified guardrail, capability, traceability, docs

- Prerequisite `config-api-guardrail` must land first; add metrics rows to
  `quality/config-api.tsv` (raw `MetricProviderConfig` 4 members including
  `capacity`, `MetricCapacityConfig` 8 members, `MetricDaemonConfig` 6,
  `Iceoryx2MetricSinkConfig` 3; validated types 3 with `member=-` role
  `validated-config`, ADR 0115) and metrics module rules in
  `check_config_api.py` (required nested capacity policy, forbidden flat
  capacity fields, removed headers if any, validated factory checks); update
  fixture tests.
- Capability `metrics/config-api` 5 requirements/20 scenarios; traceability
  row/test ids + risk row (`standard`, floor 100.0, 20/20); ADR 0115
  (`0115-metrics-config-api.md`) recording capacity grouping, validated
  provider/daemon/sink configs, schemas/coverage, rejected alternatives
  (per-sink validated types, new headers, renaming placement fields, removing
  raw DTOs) and verification; docs/agents/metrics-config-api.md + updates to
  metrics docs/specs, quality-gates, architecture, thread-management,
  glossaries, CHANGELOG, facts/overview/Russian doc/amendments.
- Expected facts after archive (cumulative): capabilities 231 -> 233,
  requirements 1 848 -> 1 857, scenarios 5 584 -> 5 620, ADRs 112 -> 114,
  archived 404 -> 406; headers 630 (577+53), source_cpp 274, CLI 23 unchanged.
