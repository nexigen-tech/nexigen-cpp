# Tracing config API

Public tracing construction configurations are immutable validated values in
their owning tracing headers. The authoritative registry is the module
`tracing` rows of the unified `quality/config-api.tsv`; the deterministic gate
is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0116**, **ADR 0114**,
**ADR 0120** and **ADR 0121** record the policy. See `docs/agents/config-api.md` for the
cross-module schema and `MODULE_RULES` extension workflow.

## Validated types and factories

The former raw `TracerProviderConfig`, `TraceDaemonConfig` and
`ComTraceSinkConfig` DTOs and their compatibility overloads are retired
(ADR 0120); no alias or shim header remains. Each validated type lives in its
existing owning header (no new public header):

| Validated type | Construction entry points | Owning header |
|---|---|---|
| `ValidatedTracerProviderConfig` | nested `Builder`, static `from_json`/`to_json`, `make_validated_tracer_provider_config(const Settings&, ...)` | `tracing/tracer_provider_config.hpp` |
| `ValidatedTraceDaemonConfig` | nested `Builder`, static `from_json`/`to_json` | `tracing/trace_daemon_config.hpp` |
| `ValidatedComTraceSinkConfig` | nested `Builder`, static `from_json`/`to_json` | `tracing/com_trace_sink_config.hpp` |

Each validated class has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors
(`background_cpus()`, `max_tracers()`, `max_spans_per_window()`, `window_ns()`,
`worker_poll_interval_us()`, the twelve daemon field accessors,
`service_name()`, `app_id()`, `subscriber_max_buffer_depth()`) and `to_string()`
plus free `to_string` and `std::formatter`. `Builder::build(...)`, static
`from_json(...)` and the provider settings factory return
`core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink: success preserves every field and
default; failure returns `ErrorCode::InvalidArgument`, writes the canonical
field token and produces no partial value. `JsonFileTraceSinkConfig` and
`ChromeTraceSinkConfig` have no invariants and remain plain sink config values;
the best-effort loader result types (`tracing::Settings`, `Settings::Options`,
`Settings::Sinks`) are immutable snapshots with read-only accessors, nested
builders, `to_json` and private `src/tracing/settings_staging.hpp`
staging/friend helpers preserving partial values/diagnostics (ADR 0121).

## Single invariant unit

`src/tracing/tracing_config_validation.hpp` is private to `src/tracing/*.cpp`
(not installed, never included by a public header; its generated validator
pair is compiled in the owner generated unit) and is the single definition of
tracing config invariants:

- provider: `max_tracers` in `[1, max_tracers_limit]`; rate budget either both
  zero (unlimited) or both fields positive (`max_spans_per_window`,
  `window_ns` tokens); `worker_poll_interval_us` within
  `[WorkerTuning::min_poll_interval_us, WorkerTuning::max_poll_interval_us]`;
  CPU-only `ThreadSpec` placement validation of `background_cpus`
  (`background_cpus` token);
- daemon: service/recovery/event names (non-empty, `≤ 255` B), app name
  (`≤ 63` B), absolute time-base segment (`≤ 255` B), drain interval
  `[5, 1000]` ms, positive ring capacity, non-empty absolute dump directory and
  positive dump limit in the historical `validate()` order; the background
  thread spec is applied best-effort at startup and intentionally not rejected;
- sink: non-empty service name `≤ 250` B (`255 - "Event"`), non-empty
  `app_id`, then active run-scope acceptance in the historical order.

Validated builders and `from_json` factories delegate to this unit. Factory
equivalence tests pin valid, invalid, boundary, precedence, atomicity and
diagnostics behavior.

### Provider strictness and daemon thread placement

Provider validation is intentionally stricter than the old implicit
settings/constructor behavior: the previous loader accepted any `uint32_t`
poll interval and any one-sided rate-budget pair and left the worker to clamp
or disable them at runtime. The validated contract rejects
`worker_poll_interval_us` outside
`[WorkerTuning::min_poll_interval_us, WorkerTuning::max_poll_interval_us]` and
a half-zero rate-budget pair (`max_spans_per_window`/`window_ns` tokens), so a
validated value always matches the declared runtime range and the two rate
fields stay an atomic policy pair. The provider builder and settings factory
expose the same decision.

For the daemon, a malformed `bg_cpu_affinity` `ThreadSpec` is intentionally not
rejected by the daemon builder/validated factory, preserving the pre-existing
best-effort startup behavior; tests pin that acceptance and document the
boundary.

## Provider, daemon and sink integration

- `TracerProvider` accepts only validated config values (public template and
  private `SinkBinding` paths) and copies validated accessors without re-running
  config invariants; the former raw-config constructor overloads are removed.
- `tools/nexigen-traced` parses JSON into `ValidatedTraceDaemonConfig` through
  the validated `from_json` factory before creating the session, ring,
  directory, ports or thread. Missing/malformed files keep the
  `failed to load config` diagnostic; invariant failures keep `invalid config`
  and exit code 1. `TraceDaemonSession` consumes validated accessors only; the
  former raw compatibility constructor is removed.
- `ComTraceSink` accepts only `const ValidatedComTraceSinkConfig&`;
  builders/factories supply validated values and invalid inputs fail before
  construction. `JsonFileTraceSinkConfig` and `ChromeTraceSinkConfig` remain
  DTOs; `tracing.json` (`tracing-config`) is schema version 2 with
  `sinks.com` (ADR 0139), rejecting retired `sinks.iceoryx2` with a diagnostic
  naming `sinks.com` while `sinks.com` wins when both keys are present.

## Registered JSON schemas and coverage

The three standalone tracing config dialects are registered in
`quality/json-schemas.tsv` under owner `tracing`, version 1, kind `config`,
consumers `tracing,clients`, ADR `0116-tracing-config-api.md`:

- `tracer-provider-config` → `schemas/config/tracer-provider-config.schema.json`
- `trace-daemon-config` → `schemas/config/trace-daemon-config.schema.json`
- `iceoryx2-trace-sink-config` → `schemas/config/iceoryx2-trace-sink-config.schema.json`

The schemas describe the current keys, types, bounds and
`additionalProperties: true` lenient parsers. Golden valid/invalid examples
live under `schemas/examples/<schema>/`; each schema has a `partial` profile in
`quality/json-schema-profiles.tsv`. Generated validators/profile functions are
emitted in the paired private
`src/tracing/generated/json_schema_validation.{hpp,cpp}` outputs and consumed
by the three validated `from_json` functions before projection.
`quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv` and conformance/parity
tests cover every property path with `emitter`, `parser` and `parser-partial`
directions. `tracing-config` (`tracing.json`) is schema version 2 with `sinks.com`
(`service_name`/`subscriber_max_buffer_depth`, ADR 0139); the loader rejects
retired `sinks.iceoryx2` with a diagnostic naming `sinks.com`, ignores its
values, returns failure while applying valid fields, and lets `sinks.com` win
when both keys exist. Serializers and suite profiles emit only `sinks.com`;
the frozen `iceoryx2-trace-sink-config` ID/file keeps its neutral historical
title/description.

## Spool tap configuration

Tracing configs do not own a spool builder; when a tracing consumer shares a
`com::TelemetrySpool`, it opens the spool from the separate validated
`ValidatedTelemetrySpoolConfig` builder/validated JSON contract documented in
`docs/agents/com-spool-config-api.md` (ADR 0118). Tracing config ownership
stays unchanged.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 3`) registers module `tracing`
(12 types, 43 rows, 0 raw rows, 4 headers):

- immutable `validated-loader` snapshots: `Settings`,
  `Settings::Options`, `Sinks` with nested builders (ADR 0121);
- validated types `ValidatedTracerProviderConfig`,
  `ValidatedTraceDaemonConfig`, `ValidatedComTraceSinkConfig` with
  `member = -`, role `validated-config`, and their nested builders
  (`builder-setter`/`builder-build` rows), ADR 0120.

`cmake/check_config_api.py` `MODULE_RULES["tracing"]` requires validated and
loader types with nested builders and exact methods; the shared checks enforce
private immutable storage, zero public fields, no setters, exact builder
methods and rejection of old raw member rows and raw config
types/overloads/shims. Fixture tests cover the tracing rules and failure
modes.

## Review checklist

- [ ] New/changed tracing config fields are exposed through the validated
      type's nested `Builder`, `from_json` and (where applicable) settings
      factory; invariants live only in
      `src/tracing/tracing_config_validation.hpp`.
- [ ] JSON keeps existing keys/defaults/diagnostics; validated types stay
      private-storage, public-data/setter-free and have no raw config DTO,
      overload or shim.
- [ ] JSON dialect changes update the catalog row, schema, examples, partial
      profile, generated validators, coverage/probes/fixtures and all schema
      gates; `tracing.json`/platform contracts stay untouched unless justified.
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
- `docs/adr/0116-tracing-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`,
  `docs/agents/json-schema-enforcement.md`
- `openspec/specs/tracing/config-api/spec.md`
- `quality/config-api.tsv` (module `tracing` rows)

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
