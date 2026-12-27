# Tracing config API

Public tracing construction configurations are cold-path value aggregates in
their owning tracing headers. The authoritative registry is the module
`tracing` rows of the unified `quality/config-api.tsv`; the deterministic gate
is `cmake/check_config_api.py`; rule 7.9 in
`docs/agents/architecture-rules.md`, **ADR 0116** and **ADR 0114** record the
policy. See `docs/agents/config-api.md` for the cross-module schema and
`MODULE_RULES` extension workflow.

## Validated types and factories

Each raw tracing config with real invariants has an immutable counterpart in
its existing owning header (no new public header):

| Raw DTO | Validated type | Factory | Owning header |
|---|---|---|---|
| `TracerProviderConfig` | `ValidatedTracerProviderConfig` | `make_validated_tracer_provider_config` | `tracing/tracer_provider_config.hpp` |
| `TraceDaemonConfig` | `ValidatedTraceDaemonConfig` | `make_validated_trace_daemon_config` | `tracing/trace_daemon_config.hpp` |
| `Iceoryx2TraceSinkConfig` | `ValidatedIceoryx2TraceSinkConfig` | `make_validated_iceoryx2_trace_sink_config` | `tracing/iceoryx2_trace_sink_config.hpp` |

Each validated class has private immutable storage, a private default
constructor, copy/move value semantics, read-only accessors
(`background_cpus()`, `max_tracers()`, `max_spans_per_window()`, `window_ns()`,
`worker_poll_interval_us()`, the twelve daemon field accessors,
`service_name()`, `app_id()`, `subscriber_max_buffer_depth()`) and `to_string()`
plus free `to_string` and `std::formatter`. Factories return
`core::Result<Validated*Config>` and accept an optional
`std::string_view* failure_field` sink: success preserves every field and
default; failure returns `ErrorCode::InvalidArgument`, writes the canonical
field token and produces no partial value. `JsonFileTraceSinkConfig` and
`ChromeTraceSinkConfig` have no invariants and remain settings/construction
DTOs.

## Single invariant unit

`src/tracing/tracing_config_validation.hpp` is private to
`src/tracing/*.cpp` (not installed, never included by a public header, no new
`source_cpp`) and is the single definition of tracing config invariants:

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

Raw `validate()` methods delegate to this unit (including the explicit
`TracerProviderConfig::validate()`). Factory equivalence tests pin valid,
invalid, boundary, precedence, atomicity and diagnostics behavior.

### Provider strictness and raw-overload fallback policy

Provider validation is intentionally stricter than the old implicit
settings/constructor behavior: the previous loader accepted any `uint32_t`
poll interval and any one-sided rate-budget pair and left the worker to clamp
or disable them at runtime. The validated contract rejects
`worker_poll_interval_us` outside
`[WorkerTuning::min_poll_interval_us, WorkerTuning::max_poll_interval_us]` and
a half-zero rate-budget pair (`max_spans_per_window`/`window_ns` tokens), so a
validated value always matches the declared runtime range and the two rate
fields stay an atomic policy pair. `TracerProviderConfig::validate()` and the
factory expose the same decision.

Raw `TracerProviderConfig` constructors retain the historical `noexcept`
signature and cannot return a `Status`. To avoid exposing invalid storage or a
partially clamped configuration, they validate through the factory and
atomically fall back to the validated default configuration on failure; valid
raw configs are copied through unchanged. This degradation is intentional and
pinned by parity tests in `tests/tracing/tracer_provider_test.cpp`; the
settings loader still records its own diagnostics and `tracing.json` remains
unchanged.

For the daemon, a malformed `bg_cpu_affinity` `ThreadSpec` is intentionally
not rejected by `TraceDaemonConfig::validate()` or its validated factory,
preserving the pre-existing best-effort startup behavior; tests pin that
acceptance and document the boundary.

## Provider, daemon and sink integration

- `TracerProvider` exposes validated-config constructor overloads (public
  template and private `SinkBinding` paths) that copy validated accessors
  without re-running config invariants. Raw `TracerProviderConfig` overloads
  validate through the factory and keep their `noexcept` signature; an invalid
  raw config degrades to the validated default configuration instead of
  exposing invalid storage.
- `tools/nexigen-traced` parses JSON and returns
  `ValidatedTraceDaemonConfig` through the factory before creating the session,
  ring, directory, ports or thread. Missing/malformed files keep the
  `failed to load config` diagnostic; invariant failures keep `invalid config`
  and exit code 1. `TraceDaemonSession` consumes validated accessors and keeps a
  raw compatibility constructor that reports `InvalidArgument` on invalid input.
- `Iceoryx2TraceSink` accepts a validated constructor overload and keeps the raw
  compatibility overload delegating through the factory; valid configs skip
  config revalidation in `start()` and invalid raw configs still fail
  `start()` with `InvalidArgument`. `JsonFileTraceSinkConfig` and
  `ChromeTraceSinkConfig` remain DTOs; `tracing.json` semantics are unchanged.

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
emitted in `src/tracing/generated/json_schema_validation.hpp` and consumed by
the three config `from_json` functions before projection.
`quality/json-schema-field-coverage.tsv`,
`tests/contracts/fixtures/field-coverage-probes.tsv` and conformance/parity
tests cover every property path with `emitter`, `parser` and `parser-partial`
directions. `tracing-config` (`tracing.json`) stays unchanged.

## Spool tap configuration

Tracing configs do not own a spool builder; when a tracing consumer shares a
`com::TelemetrySpool`, it opens the spool from the separate validated
`ValidatedTelemetrySpoolConfig` / `make_validated_telemetry_spool_config`
contract documented in `docs/agents/com-spool-config-api.md` (ADR 0118).
Tracing config ownership stays unchanged.

## Registry rows and gate

`quality/config-api.tsv` (`# config_api 1`) registers module `tracing`:

- raw `TracerProviderConfig` (5 members), `TraceDaemonConfig` (12 members) and
  `Iceoryx2TraceSinkConfig` (3 members);
- validated types `ValidatedTracerProviderConfig`,
  `ValidatedTraceDaemonConfig`, `ValidatedIceoryx2TraceSinkConfig` with
  `member = -`, role `validated-config`, ADR `0116-tracing-config-api.md`.

`cmake/check_config_api.py` `MODULE_RULES["tracing"]` forbids flattened
placement duplicate fields (`bg_cpu_affinity` on the provider;
`background_cpus`/`worker_thread`/`main_thread` on daemon/sink structs); the
shared validated-type checks enforce private immutable storage, zero public
fields, no setters and matching factory declarations. Fixture tests cover the
tracing rules and failure modes.

## Review checklist

- [ ] New/changed tracing config fields go through raw DTO + validated factory;
      invariants live only in `src/tracing/tracing_config_validation.hpp`.
- [ ] Raw configs keep JSON keys/defaults/diagnostics; validated types stay
      private-storage, public-data/setter-free and declare their factories in
      the owning headers; registry rows use `member = -`.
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

- `docs/adr/0116-tracing-config-api.md`
- `docs/adr/0114-config-api-guardrail.md`
- `docs/agents/architecture-rules.md` rules 7.9 and 8.7
- `docs/agents/config-api.md`
- `docs/agents/json-schemas.md`, `docs/agents/json-schema-production-validation.md`,
  `docs/agents/json-schema-enforcement.md`
- `openspec/specs/tracing/config-api/spec.md`
- `quality/config-api.tsv` (module `tracing` rows)
