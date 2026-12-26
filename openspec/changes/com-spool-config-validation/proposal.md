# Proposal

## Why

`com::TelemetrySpoolConfig` is the remaining small public construction config
outside the validated-config/schema discipline used by logging and the planned
metrics/tracing/chrono waves. It has only 3 public fields (`path`, `max_bytes`,
`worker_thread`) and a `validate()` method, but:

- it is mutable; callers can pass invalid path/budget/ThreadSpec into
  `TelemetrySpool::open`, which validates only at open time;
- `validate()` and `from_json` checks are separate (JSON parser validates only
  worker spec and types, not path/budget); behavior is duplicated/inconsistent
  with validated configs elsewhere;
- its public `to_json`/`from_json` dialect is not in `quality/json-schemas.tsv`
  and has no generated validation/field coverage;
- it is used by logging/metrics/tracing sinks, metrics bridge, chronod, phmd,
  sm and tests, so one validated type/factory gives uniform construction across
  all spool consumers.

Earlier we deferred a dedicated spool wave as too small; for uniform public
construction-config architecture across modules it is now a compact,
low-risk change executed after the main subsystem waves and guardrail.

Baseline on clean `HEAD 57dc2372`: 19 modules, 630 headers (577 public + 53
detail), 274 `source_cpp`, 23 CLI tools, 231 capabilities, 1 848 requirements,
5 584 scenarios, 112 ADRs, 404 archived changes; 13 platform contracts; 19
JSON schemas; scenario map 2 746 / 5 584 = 49.18 %.

## What Changes

- **Immutable validated spool config in existing header:** add
  `ValidatedTelemetrySpoolConfig` in `telemetry_spool_config.hpp` with private
  storage, read-only accessors (`path()`, `max_bytes()`, `worker_thread()`,
  `to_string()`), private constructor and
  `make_validated_telemetry_spool_config(const TelemetrySpoolConfig&,
  std::string_view* failure_field = nullptr) -> core::Result<ValidatedTelemetrySpoolConfig>`;
  no new public header.
- **Centralized invariants:** single private validation unit in
  `src/com/telemetry_spool_config.cpp`/header for path non-empty,
  `max_bytes >= 128` (header+record minimum) and `worker_thread.validate()`;
  legacy `validate()` and factory share rules/order; preserve `from_json` /
  `to_json` behavior (types, optional worker_thread, unknown/non-object,
  atomic) and keep semantic validation (path/budget) in factory/open rather
  than changing JSON parser acceptance.
- **Validated open/integration:** add
  `TelemetrySpool::open(const ValidatedTelemetrySpoolConfig&)` overload using
  accessors without re-running config invariants; raw `TelemetrySpoolConfig`
  overload validates through factory and preserves existing errors; migrate
  logging/metrics/tracing sink builders, metrics bridge, chronod/phmd/sm and
  tests to validate through factory/validated open where natural.
- **Register `telemetry-spool-config` JSON schema:** add catalog row
  (owner `com`, kind `config`, version 1, ADR 0118), schema file/examples,
  `partial` profile, generated validator under `src/com/generated/` (owner
  `com`), production manifests, field coverage emitter/parser/parser-partial
  rows/probes/fixtures, conformance/parity tests; `migration_candidates=0`.
- **Unified guardrail rows:** extend `quality/config-api.tsv`/`check_config_api.py`
  (from `config-api-guardrail`) with module `com` rules: `TelemetrySpoolConfig`
  3 raw members and `ValidatedTelemetrySpoolConfig` (`member=-`, role
  `validated-config`, ADR 0118) with zero-public-field/factory checks.
- **Capability/traceability/docs:** capability `com/spool-config-api` (4
  requirements, 16 scenarios), traceability/risk row (`standard`, floor 100.0),
  ADR 0118 (`0118-com-spool-config-api.md`), docs/agents/com-spool-config-api.md,
  updates to com/logging/metrics/tracing/bridge docs, architecture, quality-
  gates, glossaries, CHANGELOG, facts/overview/Russian doc/amendments.
- No runtime/spool format/behavior/default/hot-path change; no new public
  header/module/target/CLI/`source_cpp`; contracts 13.

## Capabilities

### New Capabilities

- `com/spool-config-api`: immutable validated `TelemetrySpoolConfig`, shared
  invariants, validated spool open/callers, registered spool JSON schema with
  generated validation/coverage and unified guardrail/docs (4 requirements, 16
  scenarios).

### Modified Capabilities

_None in the new-capability delta; affected com/telemetry-spool specs are
updated in place for validated construction/schema as recorded in ADR 0118._

## Impact

- **Performance/latency/memory:** cold config construction/open only; no
  hot-path change or steady-state behavior change.
- **Code/build:** existing `include/nexigen/com/telemetry_spool_config.hpp`,
  `include/nexigen/com/telemetry_spool.hpp`,
  `src/com/telemetry_spool_config.cpp`,
  `src/com/generated/json_schema_validation.hpp` (new private generated
  header), callers in logging/metrics/tracing sinks, tools/bridge, tests; no
  new public header or `source_cpp` (new `src/com/generated/` header only).
- **JSON schemas/gates:** `quality/json-schemas.tsv` (+1 row, 19 -> 20 on
  current baseline; cumulative +1), schema/examples, profiles (+1 partial),
  field coverage + probes/fixtures, generated validators/manifests,
  `quality/config-api.tsv` com rows/rules, fixture tests, traceability/risk,
  scenario map/floors.
- **Specs/docs:** new `com/spool-config-api` spec; ADR 0118; docs updates;
  facts/overview/Russian doc/amendments.
- **Gates:** `openspec validate com-spool-config-validation --strict`;
  `check_config_api`; JSON schema compatibility/generated/field-coverage/
  enforcement gates; spool tests; quality gates; sequential CI/coverage; full
  eight-cell matrix remains deferred to the final `app-settings-validation`
  wave.
- **Expected facts after archive (cumulative after guardrail + metrics +
  tracing + chrono + spool):** modules 19; headers 630 (577+53); `source_cpp`
  274; CLI 23; capabilities **231 -> 236**; requirements **1 848 -> 1 871**;
  scenarios **5 584 -> 5 676**; ADRs **112 -> 117**; archived changes
  **404 -> 409**; contracts 13.
