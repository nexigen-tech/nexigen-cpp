# ADR 0118: COM spool config API — validated construction, centralized invariants and registered schema

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `com-spool-config-validation`
- **Specs:** `com/spool-config-api`, `com/telemetry-spool`,
  `logging/iceoryx2-logger`, `metrics/iceoryx2-metric-sink`,
  `tracing/iceoryx2-trace-sink`, `tools/nexigen-metrics-bridge`
- **Decision:** Apply parse-don't-validate to the remaining COM construction
  config: add the immutable `ValidatedTelemetrySpoolConfig` value and
  `make_validated_telemetry_spool_config` factory in the existing
  `include/nexigen/com/telemetry_spool_config.hpp`, backed by one private
  invariant unit `src/com/telemetry_spool_config_validation.hpp`. The unit owns
  non-empty `path`, `max_bytes >= 128` (header plus one record header), then
  `worker_thread.validate()` in the historical order. `TelemetrySpool::open`
  gains a validated-config overload consuming accessors without re-running
  invariants; the raw overload validates through the factory first and
  delegates while preserving existing error codes and degraded-flag behavior.
  Logging/metrics sinks, the metrics bridge, `nexigen-chronod`,
  `nexigen-phmd`, `nexigen-sm`, execution-manager telemetry and tests migrate
  to validated factory/open paths where natural. Register the existing
  `TelemetrySpoolConfig` JSON dialect as `telemetry-spool-config` in
  `quality/json-schemas.tsv` with golden examples, a `partial` profile,
  generated validator in `src/com/generated/json_schema_validation.hpp`,
  field coverage and conformance/parity probes; preserve parser acceptance
  (unknown keys/non-object ignored, partial documents accepted, semantic
  path/budget invariants enforced by factory/open rather than parser).
  Extend `quality/config-api.tsv` and `cmake/check_config_api.py` with the COM
  raw/validated rows and module rules. No new public header, module, target,
  CLI tool, `source_cpp`, platform contract or spool format change; runtime
  output, defaults, diagnostics and hot paths stay unchanged. This record
  names `com/spool-config-api`, `com/telemetry-spool`,
  `telemetry-spool-config`, `json-schema-contracts`, `config-api`,
  `public_headers` and `header_ratio`.
- **Gates:** `openspec validate com-spool-config-validation --strict`,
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
  ADR 0109, ADR 0110, ADR 0111, ADR 0112, ADR 0113, ADR 0114, ADR 0115,
  ADR 0116, ADR 0117

## Context

`com::TelemetrySpoolConfig` was the last small public construction config
outside the validated-config/schema discipline:

- it exposed three mutable fields (`path`, `max_bytes`, `worker_thread`) with a
  late `validate()` method; callers could pass invalid values into
  `TelemetrySpool::open`, which validated only at open time;
- `from_json` validated worker spec shape/types but intentionally did not
  enforce semantic path/budget rules, so parser and construction acceptance
  differed;
- the public `to_json`/`from_json` dialect was not registered in
  `quality/json-schemas.tsv` and had no generated validation or field
  coverage;
- spool configs were built inline in logging/metrics sinks, metrics bridge,
  chronod, phmd, sm, execution-manager telemetry and tests.

## Decision

### D1. Immutable validated type and factory in the existing header

`telemetry_spool_config.hpp` declares `ValidatedTelemetrySpoolConfig` with
private immutable storage, copy/move value semantics, read-only accessors
`path()`, `max_bytes()`, `worker_thread()` and `to_string()`, a private default
constructor, no public data members or setters and a `std::formatter`
specialization. `make_validated_telemetry_spool_config` returns
`core::Result<ValidatedTelemetrySpoolConfig>` and accepts an optional
`std::string_view* failure_field` sink. Success preserves path, budget, worker
spec and diagnostic text; failure returns `ErrorCode::InvalidArgument`, writes
the canonical field token (`path`, `max_bytes`, `worker_thread`) and produces
no partial value. No new public header is added; public headers stay 577 / 630.

### D2. One private invariant unit and JSON compatibility

`src/com/telemetry_spool_config_validation.hpp` is private to `src/com` (not
installed, never included from a public header, no new `source_cpp`) and is the
single authority for non-empty path, `max_bytes >= 128`, then
`worker_thread.validate()` in the historical order. `TelemetrySpoolConfig::validate()`
and the factory delegate to it. `to_json`/`from_json` stay externally
compatible: partial objects and unknown keys are accepted, non-objects and
wrong-typed known fields leave the target unchanged, `worker_thread` is emitted
only when it has requests, and semantic path/budget checks remain in the
factory/open rather than the parser. Generated partial-schema validation runs
in `from_json` before projection with consumed `failure.path`/`failure.keyword`
diagnostics; missing path and zero budget documents still parse structurally
and fail semantically in the factory or open.

### D3. Validated spool open and caller integration

`TelemetrySpool::open(const ValidatedTelemetrySpoolConfig&)` consumes the
accessors directly without re-running config invariants and preserves
open/scan/worker-start/degraded behavior. The raw
`open(const TelemetrySpoolConfig&)` overload delegates through the factory,
closing and returning `InvalidArgument` on invalid configs exactly as before.
Internal builders in execution-manager telemetry, logging/metrics sinks, the
metrics bridge, `nexigen-chronod`, `nexigen-phmd`, `nexigen-sm` and tests
validate through the factory and call the validated overload where natural;
no spool JSONL/binary format, worker scheduling semantics or defaults change.

### D4. Registered spool schema, generated validation and coverage

`quality/json-schemas.tsv` gains one config row under owner `com`, version 1,
status `stable`, consumers `com,logging,metrics,tracing,tools`, ADR
`0118-com-spool-config-api.md`: `telemetry-spool-config` →
`schemas/config/telemetry-spool-config.schema.json` (keys `path` string,
`max_bytes` non-negative integer, optional `worker_thread` thread spec;
`additionalProperties: true`, no required fields). The catalog grows 27 → 28
schemas (config 23 → 24); `json-schema-catalog` and `platform-contracts` stay
at 13 contracts. Golden valid/invalid examples live under
`schemas/examples/telemetry-spool-config/`; the schema has a `partial` profile
in `quality/json-schema-profiles.tsv`; generated validators/profile functions
are emitted in `src/com/generated/json_schema_validation.hpp` and the generated
manifests/descriptors are refreshed. `quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv`, parity fixtures and
conformance tests cover every property path with emitter, parser and
parser-partial directions. Measured: 28 schemas (config 24), 62 valid / 114
invalid examples, `telemetry-spool-config` descriptor nodes=12/fields=8/
required=0, field coverage paths=8/rows=24/probes=3, `migration_candidates=0`,
and 13 platform contracts unchanged.

### D5. Guardrail, traceability and docs

`quality/config-api.tsv` registers `TelemetrySpoolConfig` (3 raw members) and
`ValidatedTelemetrySpoolConfig` (`member = -`, role `validated-config`, ADR
0118). `cmake/check_config_api.py` gains a `com` module rule table/factory
check. Traceability and risk rows bind `com/spool-config-api` at 16/16
scenarios with floor 100.0;
`docs/agents/com-spool-config-api.md`, COM/logging/metrics/tracing/bridge
docs, architecture, quality-gates, glossaries, CHANGELOG, facts and amendments
record the wave.

## Rejected alternatives

- **A new spool config header for the validated type:** rejected; adding a
  public header raises the public-header budget and breaks existing-header
  ownership. The validated value lives beside the raw DTO.
- **Removing the raw DTO/open overload:** rejected; existing callers, legacy
  JSON round-trips and compatibility tests depend on them.
- **Tightening `from_json` to reject missing path or zero budget:** rejected;
  parser acceptance must stay structurally lenient and semantic rejection stays
  at factory/open as today.
- **A separate generated header in `tools/`:** rejected; the owner-local
  private generated header under `src/com/generated/` matches the established
  ADR 0110 production-validation pattern and keeps COM schema validation
  private.

## Verification

Sequential gates listed above, COM spool/config/sink/bridge/chronod/phmd/sm
tests, generated-validator/field-coverage/enforcement gates, guardrail fixture
tests and both coverage tiers verify the decision; the full eight-cell matrix
is deferred to the final `app-settings-validation` wave.
