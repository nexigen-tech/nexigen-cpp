# ADR 0120: Retire the raw construction config API

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `retire-raw-config-api`
- **Specs:** `quality/config-api-retirement`, `quality/config-api`, `logging/config-api`, `logging/validated-config`, `metrics/config-api`, `tracing/config-api`, `chrono/config-api`, `com/spool-config-api`, `app/validated-settings`
- **Decision:** Remove the mutable raw top-level construction config DTOs
  (`FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`,
  `LogDaemonConfig`, `MetricProviderConfig`, `MetricDaemonConfig`,
  `Iceoryx2MetricSinkConfig`, `TracerProviderConfig`, `TraceDaemonConfig`,
  `Iceoryx2TraceSinkConfig`, `ProviderConfig`, `TimeBaseDaemonConfig`,
  `TelemetrySpoolConfig`) and their raw compatibility overloads, parsers and
  factories without shims or aliases. Replace construction with nested
  `Validated*::Builder` APIs, validated JSON `to_json`/static `from_json`
  factories, and `make_validated_*_config(const Settings&)` / validated loader
  factories. Keep the best-effort loader result DTOs (`logging::Settings`,
  `metrics::Settings`, `tracing::Settings`, `chrono::Settings`, `app::Settings`
  and `SupervisionSettings`) as documented exceptions and bump the guardrail to
  `quality/config-api.tsv` (`# config_api 2`).

## Context

ADRs 0112–0119 introduced immutable `Validated*Config` values and parse-don't-
validate construction while deliberately retaining the mutable raw config DTOs
and raw compatibility overloads as a transitional dual API. That deprecation
window ran from 2026-12-26 to 2026-12-27. Keeping two construction paths made it
possible to bypass validation in new code and kept the public API permanently
wider than the validated model, so this change retires the raw path with no
compatibility shims.

## Decisions

- **Builders replace raw construction:** every validated config/settings type
  exposes a nested `Builder` with private staged fields, fluent setters and
  `build(std::string_view* failure_field = nullptr) -> core::Result<Validated*>`
  backed by the existing single private invariant unit; defaults and error
  tokens/precedence match the removed DTOs.
- **Validated JSON and settings factories:** validated configs own `to_json`
  and static `from_json` factories preserving registered JSON dialects, legacy
  placement keys (`background_cpus`, `bg_cpu_affinity`, `core_mask`) and atomic
  rejection. Settings mapping functions return validated values directly.
- **Loader-DTO exception:** `logging::Settings`, `metrics::Settings`,
  `tracing::Settings`, `chrono::Settings`, `app::Settings` and
  `SupervisionSettings` remain best-effort loader result aggregates with
  `loaded`/diagnostics/partial semantics; their nested provider options and
  `suite_telemetry_profile` keep their documented best-effort behavior. They
  are registered as `loader-dto` rows and are not accepted by construction
  APIs without builder/validated conversion.
- **Guardrail v2:** `quality/config-api.tsv` uses `# config_api 2` with
  `validated-config`, `builder-setter`, `builder-build`, `policy-option` and
  `loader-dto` roles; `cmake/check_config_api.py` extracts builder public
  methods including qualified `Outer::Builder` types, verifies validated
  immutability and builder factories, and rejects removed raw type tokens,
  raw compatibility methods, shims and unexpected public fields.
- **No external/runtime change:** the 28 registered JSON schemas (24 config),
  13 platform contracts, runtime outputs/defaults/error codes, hot paths,
  public header counts (577/630), `source_cpp` (274), CLI (23) and module count
  (19) stay unchanged.

## Rejected alternatives

- Keeping raw and validated APIs side by side forever preserves the bypass and
  dual-maintenance surface that this change exists to remove.
- Compatibility shim/alias headers would keep the removed names alive and make
  the retirement fail closed; the guardrail rejects them.
- Converting retained policy option value types and best-effort loader DTOs in
  the same change would widen scope beyond construction and break loader
  diagnostics/partial semantics.
- Changing external JSON schemas, legacy key acceptance or runtime formats is
  unnecessary; the registered `json-schema-contracts` and platform contracts
  stay compatible.

## Verification

- `openspec validate retire-raw-config-api --strict` and
  `openspec validate --specs --strict`.
- `python3 cmake/check_config_api.py --root . --report` (v2) and
  `python3 tests/quality/config_api_gate_test.py`; negative fixtures reject a
  reintroduced raw type/overload/shim, builder drift, a validated public field
  and the raw supervision overload.
- JSON schema compatibility/generated/field-coverage/enforcement gates:
  28 schemas, config 24, `migration_candidates=0`; platform contracts 13.
- Tests for logging/metrics/tracing/chrono/com/app/bridge/tools/examples,
  quality gates, `scripts/validate.sh --tier ci --j 64`, both coverage tiers and
  the canonical sequential `scripts/run-test-matrix.sh -j 64`.
