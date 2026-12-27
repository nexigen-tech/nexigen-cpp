# COM spool config API

Public spool construction configuration is a cold-path value aggregate in
`include/nexigen/com/telemetry_spool_config.hpp`. The authoritative registry is
the module `com` rows of the unified `quality/config-api.tsv`; the deterministic
gate is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0118** and **ADR 0114** record the
policy. See `docs/agents/config-api.md` for the cross-module schema and
`MODULE_RULES` extension workflow.

## Validated type and factory

The raw `TelemetrySpoolConfig` (`path`, `max_bytes`, `worker_thread`) remains
the untrusted construction DTO and JSON carrier. Its immutable counterpart
`ValidatedTelemetrySpoolConfig` lives in the same existing header (no new
public header) with private storage, a private default constructor, copy/move
value semantics, read-only accessors (`path()`, `max_bytes()`,
`worker_thread()`) and `to_string()` plus free `to_string` and
`std::formatter`. `make_validated_telemetry_spool_config` returns
`core::Result<ValidatedTelemetrySpoolConfig>` and accepts an optional
`std::string_view* failure_field` sink: success preserves every field and
diagnostic text; failure returns `ErrorCode::InvalidArgument`, writes the
canonical field token and produces no partial value.

## Single invariant unit

`src/com/telemetry_spool_config_validation.hpp` is private to `src/com` (not
installed, never included from a public header, no new `source_cpp`) and is the
single definition of spool config invariants, in the historical order:

- non-empty `path` (token `path`);
- `max_bytes >= 128` (file header plus one record header, token `max_bytes`);
- `worker_thread.validate()` (empty/CPU-only placement valid, token
  `worker_thread`).

`TelemetrySpoolConfig::validate()` and
`make_validated_telemetry_spool_config()` delegate to this unit and accept or
reject identically with the same `ErrorCode` and field precedence.

## Validated open and caller integration

- `TelemetrySpool::open(const ValidatedTelemetrySpoolConfig&)` consumes the
  accessors directly without re-running config invariants and preserves
  open/scan/worker-start/degraded behavior.
- `TelemetrySpool::open(const TelemetrySpoolConfig&)` validates through the
  factory first, closes and returns `InvalidArgument` on failure, and otherwise
  delegates to the validated overload, preserving existing error/degraded
  behavior.
- Internal builders in execution-manager telemetry, logging/metrics sinks, the
  metrics bridge, `nexigen-chronod`, `nexigen-phmd`, `nexigen-sm` and tests
  validate through the factory and use the validated overload where natural;
  raw compatibility remains for tests and legacy inputs.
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
- golden valid/invalid examples live under
  `schemas/examples/telemetry-spool-config/`;
- the schema has a `partial` profile in `quality/json-schema-profiles.tsv`;
- generated validators/profile functions are emitted in
  `src/com/generated/json_schema_validation.hpp` and consumed by `from_json`
  before projection with `failure.path`/`failure.keyword` diagnostics;
- `quality/json-schema-field-coverage.tsv`,
  `tests/contracts/fixtures/field-coverage-probes.tsv`, field-coverage fixtures,
  parity fixtures and conformance tests cover every property path with
  `emitter`, `parser` and `parser-partial` directions.

The schema is structural only. Missing path and zero budget remain accepted by
JSON parsing and are rejected semantically by the factory and `open()`,
preserving the previous parser/open boundary. The catalog has 28 schemas
(config=24), 62 valid / 114 invalid examples, `migration_candidates=0` and 13
unchanged platform contracts.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 1`) registers module `com`:

- raw `TelemetrySpoolConfig` (3 members: `path` path, `max_bytes` retention,
  `worker_thread` placement);
- validated `ValidatedTelemetrySpoolConfig` with `member = -`, role
  `validated-config`, ADR `0118-com-spool-config-api.md`.

`cmake/check_config_api.py` `MODULE_RULES["com"]` names the explicit
`make_validated_telemetry_spool_config` factory; the shared validated-type
checks enforce private immutable storage, zero public fields, no setters and
matching factory declarations. Fixture tests cover the com rows/rules and
public-field/factory failure modes.

## Review checklist

- [ ] New/changed spool config fields go through raw DTO + validated factory;
      invariants live only in `src/com/telemetry_spool_config_validation.hpp`.
- [ ] Raw configs keep JSON keys/defaults/diagnostics; semantic path/budget
      rejection stays in factory/open rather than `from_json`.
- [ ] Validated types stay private-storage, public-data/setter-free and declare
      their factories in the owning header; registry rows use `member = -`.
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
- `openspec/specs/com/spool-config-api/spec.md` (after archive)
- `quality/config-api.tsv` (module `com` rows)
