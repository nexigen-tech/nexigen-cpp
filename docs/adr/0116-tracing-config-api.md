# ADR 0116: Tracing config API — validated construction, centralized invariants and registered schemas

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `tracing-config-validation`
- **Specs:** `tracing/config-api`, `tracing/tracer-provider`,
  `tracing/trace-daemon`, `tracing/iceoryx2-trace-sink`,
  `tracing/tracing-settings`, `tracing/record-format`
- **Decision:** Apply parse-don't-validate to tracing construction: add
  immutable `ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig` and
  `ValidatedIceoryx2TraceSinkConfig` values plus `make_validated_*_config`
  factories in the existing owning headers (`tracer_provider_config.hpp`,
  `trace_daemon_config.hpp`, `iceoryx2_trace_sink_config.hpp`) backed by one
  private invariant unit `src/tracing/tracing_config_validation.hpp`. Define
  explicit provider rules (`max_tracers` in `[1, max_tracers_limit]`, rate
  budget both-zero or both-positive, poll interval within the shared
  `WorkerTuning` bounds, CPU-only placement validation) while extracting the
  existing daemon and sink rules without behavior drift. `TracerProvider`,
  `nexigen-traced` and `Iceoryx2TraceSink` accept validated configs through
  validated constructor/load paths while raw DTOs and overloads delegate
  through the factories; `JsonFileTraceSinkConfig` and
  `ChromeTraceSinkConfig` remain settings/construction DTOs. Register the three
  standalone tracing config JSON dialects as `tracer-provider-config`,
  `trace-daemon-config` and `iceoryx2-trace-sink-config` in
  `quality/json-schemas.tsv` under `json-schema-contracts` with golden
  examples, partial profiles, generated validators in
  `src/tracing/generated/json_schema_validation.hpp`, field coverage and
  conformance/parity tests. Extend `quality/config-api.tsv` and
  `cmake/check_config_api.py` with the tracing raw/validated rows and module
  rules without growing public headers, `source_cpp`, modules, CLI tools,
  platform contracts or contracts; runtime output, defaults, diagnostics and
  hot paths stay unchanged. This record names `tracing/config-api`,
  `tracing/tracer-provider`, `tracing/trace-daemon`,
  `tracing/iceoryx2-trace-sink`, `tracing/tracing-settings`,
  `tracing/record-format`, `tracer-provider-config`, `trace-daemon-config`,
  `iceoryx2-trace-sink-config`, `json-schema-contracts`, `config-api`,
  `public_headers` and `header_ratio`.
- **Gates:** `openspec validate tracing-config-validation --strict`,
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
  ADR 0109, ADR 0110, ADR 0111, ADR 0112, ADR 0113, ADR 0114, ADR 0115

## Context

Before this change, tracing construction configs repeated the earlier
pre-validation pattern with tracing-specific gaps:

- `TracerProviderConfig` was a mutable five-field aggregate with no
  `validate()` method; its pool bound, rate-budget pair and placement rules
  lived implicitly in settings/provider tests and constructor code, and
  `TracerProvider` accepted the raw config directly.
- `TraceDaemonConfig` validated inline in its header; `tools/nexigen-traced`
  parsed JSON, called `validate()` and passed the raw DTO into
  `TraceDaemonSession`.
- `Iceoryx2TraceSinkConfig` validated inline before `Iceoryx2TraceSink` opened a
  publisher; `JsonFileTraceSinkConfig` and `ChromeTraceSinkConfig` have no
  invariants and remain DTOs.
- Provider, daemon and sink JSON dialects were public `to_json`/`from_json`
  surfaces, but only the `tracing-config` (`tracing.json`) settings schema was
  registered; structural validation and semantic invariants lived in different
  places.

## Decision

### D1. Immutable validated types and factories in existing headers

The three existing owner headers declare immutable validated classes:

- `ValidatedTracerProviderConfig` in `tracer_provider_config.hpp` with read-only
  accessors `background_cpus()`, `max_tracers()`, `max_spans_per_window()`,
  `window_ns()`, `worker_poll_interval_us()` and `to_string()`;
- `ValidatedTraceDaemonConfig` in `trace_daemon_config.hpp` with accessors for
  all twelve daemon fields and `to_string()`;
- `ValidatedIceoryx2TraceSinkConfig` in `iceoryx2_trace_sink_config.hpp` with
  `service_name()`, `app_id()`, `subscriber_max_buffer_depth()` and
  `to_string()`.

Each validated type has private immutable storage, a private default
constructor, copy/move value semantics, no public data members and no setters.
`make_validated_tracer_provider_config`,
`make_validated_trace_daemon_config` and
`make_validated_iceoryx2_trace_sink_config` return
`core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink. On success every field/default is
preserved; on failure `ErrorCode::InvalidArgument` is returned with the
canonical field token and no partially validated value is produced. No new
public header is added; public headers stay 577 / 630.

### D2. One private invariant unit and legacy compatibility

`src/tracing/tracing_config_validation.hpp` is private to `src/tracing/*.cpp`
(not installed, never included from public headers, no new `source_cpp`) and is
the single source for:

- provider: `max_tracers` bounds `[1, max_tracers_limit]`, rate budget either
  both zero (unlimited) or both positive, poll interval within
  `[WorkerTuning::min_poll_interval_us, WorkerTuning::max_poll_interval_us]`
  and CPU-only placement validation;
- daemon: service/recovery/event name bounds `≤255` B, app name `≤63` B,
  absolute time-base segment `≤255` B, drain interval `[5,1000]` ms, positive
  ring capacity, absolute non-empty dump directory and positive dump limit in
  the historical validation order; the background affinity spec is not
  rejected (best-effort startup behavior preserved);
- sink: non-empty service name `≤250` B (`255 - "Event"`), non-empty app id and
  active run-scope acceptance in the historical order.

The raw `validate()` methods delegate to the shared unit, including the newly
explicit `TracerProviderConfig::validate()`. Equivalence tests pin valid,
invalid, precedence, atomicity and diagnostics behavior.

### D3. Provider, daemon and sink integration

`TracerProvider` gains validated-config public template constructors and a
private validated `SinkBinding`/diagnostic constructor; the validated path
copies accessors without re-running config invariants, while raw
`TracerProviderConfig` overloads validate through the factory and preserve
their `noexcept` signature by falling back atomically to validated defaults on
failure. Provider validation deliberately requires poll bounds inside the
shared `WorkerTuning` range and rejects a half-zero rate-budget pair instead of
relying on runtime clamping/disablement, so validated values match declared
policy; valid raw configs pass through unchanged.
`tools/nexigen-traced` parses JSON and obtains `ValidatedTraceDaemonConfig`
through the factory before creating the session/ring/directory; the session
consumes validated accessors and keeps a raw compatibility constructor that
reports `InvalidArgument` on invalid input. Missing/malformed/invalid files
keep exit code 1 and their existing diagnostics. `Iceoryx2TraceSink` adds a
validated constructor overload; raw construction routes through the factory,
marks valid configs so `start()` skips revalidation, and still rejects invalid
raw configs with `InvalidArgument`. `JsonFileTraceSinkConfig` and
`ChromeTraceSinkConfig` remain DTOs; `tracing.json` stays unchanged.

### D4. Registered tracing JSON schemas, validators and coverage

`quality/json-schemas.tsv` gains three config rows under owner `tracing`,
version 1, status `stable`, consumers `tracing,clients`, ADR
`0116-tracing-config-api.md`:

- `tracer-provider-config` → `schemas/config/tracer-provider-config.schema.json`
- `trace-daemon-config` → `schemas/config/trace-daemon-config.schema.json`
- `iceoryx2-trace-sink-config` → `schemas/config/iceoryx2-trace-sink-config.schema.json`

Catalog counts move 22 → 25 schemas (config 18 → 21); `json-schema-catalog`
and `platform-contracts` stay at 13 contracts. The draft 2020-12 schemas
describe the current keys, types, bounds and `additionalProperties: true`
lenient parsers; golden valid/invalid examples live under
`schemas/examples/<schema>/`. `quality/json-schema-profiles.tsv` adds a
`partial` (`required=relaxed`) profile for each schema (20 → 23).
`generate_json_schema_contracts.py` emits validators/profile functions for the
three schemas into the existing private owner header
`src/tracing/generated/json_schema_validation.hpp` (production validators
18 → 21, profiles 20 → 23); each `from_json` consumes the generated partial
validator before projection. `quality/json-schema-field-coverage.tsv`, the
probe registry and fixtures cover every property path with `emitter`, `parser`
and `parser-partial` directions; conformance/parity tests cover valid, invalid
and partial documents. `migration_candidates=0` and `schemas_version 1` stay
unchanged.

### D5. Unified guardrail, capability, traceability, docs and facts

`quality/config-api.tsv` (`# config_api 1`) adds module `tracing` rows: raw
`TracerProviderConfig` 5 members, `TraceDaemonConfig` 12,
`Iceoryx2TraceSinkConfig` 3 and the three validated types with `member = -`,
role `validated-config`, ADR 0116. `cmake/check_config_api.py`
`MODULE_RULES["tracing"]` forbids flattened placement duplicates
(`background_cpus` on the daemon and `bg_cpu_affinity` on the provider/daemon
where applicable), removed legacy config headers and verifies validated-type
storage/setters/factories; fixture tests cover the new module rules and failure
modes.

New capability `tracing/config-api` has 5 requirements / 20 scenarios with a
traceability row and risk row (`standard`, floor `100.0`, 20/20).
`docs/agents/tracing-config-api.md`, tracing specs/docs, quality-gates,
architecture/thread-management/observability docs, `GLOSSARY.md`,
`GLOSSARY_RUS.md`, `CHANGELOG.md`, facts/overviews, Russian `.doc` and archive
amendments are updated.

Expected final facts after archive: 19 modules; 630 headers (577 public + 53
detail); 274 `source_cpp`; 23 CLI tools; capabilities 233 → **234**;
requirements 1 857 → **1 862**; scenarios 5 620 → **5 640**; ADRs 114 → **115**;
archived changes 406 → **407**; 13 platform contracts; 25 JSON schemas.

## Rejected alternatives

- Adding validated types for `JsonFileTraceSinkConfig` or
  `ChromeTraceSinkConfig`, or introducing new public headers, would grow the
  public surface without invariants; only configs with real invariants get
  validated counterparts in their existing headers.
- Removing raw config DTOs or compatibility overloads would break existing
  callers and tests; raw DTOs remain input-only compatibility values that route
  through the factories while new paths consume validated values.
- Changing `tracing-config`/`tracing.json`, renaming placement fields
  (`background_cpus`, `bg_cpu_affinity`) or changing provider/daemon/sink
  output would alter existing external contracts without validation benefit.
- Hand-coded JSON validators or loading schemas at runtime would duplicate the
  registered dialects and bypass generated descriptor/profile/coverage/
  enforcement gates; generated private owner validators from the catalog keep
  one source and deterministic drift checks.

## Verification

- `check_config_api.py --root . --report` reports module `tracing` with 6
  types, 20 raw members, 3 validated types and 3 headers alongside logging and
  metrics rows; fixture tests cover the tracing module rules and failure modes.
- `check_json_schema_compatibility.py --root . --report` accepts 25 schemas
  (config 21, `migration_candidates=0`); generated descriptors/headers/manifests
  are fresh; field coverage covers every path for the three schemas;
  enforcement reports 23 profiles / 21 config schemas with consumed
  validators.
- Tracing provider/daemon/sink/settings/record-format tests, `nexigen-traced`
  CLI tests, tracing schema conformance/parity tests and the sequential quality
  pipeline pass with zero runtime behavior drift, unchanged public header,
  `source_cpp` and CLI counts, and only existing named skips.
