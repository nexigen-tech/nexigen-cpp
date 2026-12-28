# COM spool config API

Public spool construction configuration is an immutable validated value in
`include/nexigen/com/telemetry_spool_config.hpp`. The authoritative registry
is the module `com` rows of the unified `quality/config-api.tsv`; the
deterministic gate is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0118**, **ADR 0114**,
**ADR 0120** and **ADR 0121** record the policy; the guardrail v3 immutability
conversion leaves the COM spool validated config and schema unchanged. See `docs/agents/config-api.md` for the
cross-module schema and `MODULE_RULES` extension workflow.

## Validated type and factories

The former raw `TelemetrySpoolConfig` DTO and its raw compatibility overloads
are retired (ADR 0120); no alias or shim header remains.
`ValidatedTelemetrySpoolConfig` lives in the existing header (no new public
header) with private storage, a private default constructor, copy/move value
semantics, read-only accessors (`path()`, `max_bytes()`, `worker_thread()`) and
`to_string()` plus free `to_string` and `std::formatter`. Construction uses the
nested `Builder` (`set_path`/`set_max_bytes`/`set_worker_thread`/`build`) or
static validated `from_json`; `to_json` emits the same registered JSON dialect.
Both builder build and `from_json` return
`core::Result<ValidatedTelemetrySpoolConfig>` and accept an optional
`std::string_view* failure_field` sink: success preserves every field and
diagnostic text; failure returns `ErrorCode::InvalidArgument`, writes the
canonical field token and produces no partial value. Missing path and zero
budget remain structurally accepted by JSON parsing and are rejected
semantically by the builder/`from_json` and `open()`.

## Single invariant unit

`src/com/telemetry_spool_config_validation.hpp` is private to `src/com` (not
installed, never included from a public header; its generated validator pair
is compiled in the owner generated unit) and is the single definition of spool
config invariants, in the historical order:

- non-empty `path` (token `path`);
- `max_bytes >= 128` (file header plus one record header, token `max_bytes`);
- `worker_thread.validate()` (empty/CPU-only placement valid, token
  `worker_thread`).

`ValidatedTelemetrySpoolConfig::Builder::build()` and the validated `from_json`
factory delegate to this unit and accept or reject identically with the same
`ErrorCode` and field precedence.

## Validated open and caller integration

- `TelemetrySpool::open(const ValidatedTelemetrySpoolConfig&)` is the only
  open overload; it consumes the accessors directly without re-running config
  invariants and preserves open/scan/worker-start/degraded behavior.
- Internal builders in execution-manager telemetry, logging/metrics sinks, the
  metrics bridge, `nexigen-chronod`, `nexigen-phmd`, `nexigen-sm` and tools
  construct through the nested builder or validated JSON and pass the validated
  value to `open`; raw compatibility overloads are removed.
- No spool JSONL/binary format, worker scheduling semantics, defaults or
  hot-path behavior changes.

## Registered JSON schema and coverage

`telemetry-spool-config` is registered in `quality/json-schemas.tsv` under
owner `com`, version 1, kind `config`, consumers
`com,logging,metrics,tracing,tools`, ADR `0118-com-spool-config-api.md`:

- `schemas/config/telemetry-spool-config.schema.json` describes `path` string,
  non-negative integer `max_bytes`, optional `worker_thread` thread spec,
  `additionalProperties: true` and no required fields matching the lenient
  parser;
- golden valid/invalid examples live in
  `schemas/examples/telemetry-spool-config/`;
- the schema has a `partial` profile in `quality/json-schema-profiles.tsv`;
- generated validators/profile functions are emitted in the paired private
  `src/com/generated/json_schema_validation.{hpp,cpp}` outputs and consumed by
  validated `from_json` before projection with
  `failure.path`/`failure.keyword` diagnostics;
- `quality/json-schema-field-coverage.tsv`,
  `tests/contracts/fixtures/field-coverage-probes.tsv`, field-coverage fixtures,
  parity fixtures and conformance tests cover every property path with
  `emitter`, `parser` and `parser-partial` directions.

The schema is structural only. Missing path and zero budget remain accepted by
JSON parsing and are rejected semantically by the validated builder/factory and
`open()`, preserving the previous parser/open boundary. The catalog has 28
schemas (config=24), 62 valid / 114 invalid examples,
`migration_candidates=0` and 13 unchanged platform contracts.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 3`) registers module `com`
(2 types, 5 rows, 0 raw rows, 1 header):

- validated `ValidatedTelemetrySpoolConfig` (`member = -`, role
  `validated-config`) and its nested `Builder` setters/build method, all with
  ADR 0120.

`cmake/check_config_api.py` `MODULE_RULES["com"]` requires the validated type
and builder rows; the shared validated-type checks enforce private immutable
storage, zero public fields, no setters, exact builder methods and rejection of
raw config types/overloads/shims. Fixture tests cover the com rules and
public-field/factory failure modes.

## Review checklist

- [ ] New/changed spool config fields are exposed through the validated type's
      nested `Builder`, `from_json` and `to_json`; invariants live only in
      `src/com/telemetry_spool_config_validation.hpp`.
- [ ] JSON keeps existing keys/defaults/diagnostics; semantic path/budget
      rejection stays in the validated builder/`from_json` and `open()`.
- [ ] Validated type stays private-storage, public-data/setter-free; no raw
      `TelemetrySpoolConfig` DTO/overload or shim returns.
- [ ] JSON dialect changes update the catalog row, schema, examples, partial
      profile, generated validators, coverage/probes/fixtures and all schema
      gates; spool format/platform contracts stay untouched unless justified.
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
- `docs/adr/0118-com-spool-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/adr/0113-validated-logger-config.md`
- `docs/adr/0115-metrics-config-api.md`
- `docs/adr/0116-tracing-config-api.md`
- `docs/adr/0117-chrono-config-api.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`,
  `docs/agents/json-schema-enforcement.md`
- `openspec/specs/com/spool-config-api/spec.md`
- `quality/config-api.tsv` (module `com` rows)

## Shared validation runtime (ADR 0123)

The generated validators/profile helpers mentioned above are thin tables,
aliases and wrappers over the single private runtime
`nexigen::core::detail::json_schema` declared in existing
`include/nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner headers are declaration-only and
paired with compiled `src/<owner>/generated/json_schema_validation.cpp` units
(`engine_copies=0`, 390 header lines ≤ 800 and 5 426 unit lines ≤ 8 000;
manifest `# production_descriptors 3`, ADR 0126).
`quality/json-schema-profiles.tsv` is the versioned `json-schema-profiles`
platform contract (14 contracts) with baseline-aware semantic enforcement in
`check_json_schema_enforcement.py`; public headers stay 497/551/54 and
`source_cpp` is 283.
