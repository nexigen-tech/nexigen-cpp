# Proposal

## Why

Tracing construction configuration has the same deferred-validation/mutable-DTO
shape as pre-ADR-0113 logging and metrics, with tracing-specific gaps:

- `TracerProviderConfig` is a mutable 5-field aggregate with **no
  `validate()` method**; invariants (`max_tracers` ∈ [1, `max_tracers_limit`],
  zero/nonzero span-rate window pair, poll bounds, placement) live implicitly
  in settings/provider tests and constructor code; `TracerProvider` accepts the
  raw config directly;
- `TraceDaemonConfig` is a 12-field aggregate with an inline `validate()`;
  `tools/nexigen-traced/main.cpp` parses JSON, calls `config.validate()` and
  passes the raw DTO into `TraceDaemonSession`;
- `Iceoryx2TraceSinkConfig` validates inline; `JsonFileTraceSinkConfig` and
  `ChromeTraceSinkConfig` have no invariants and remain settings/construction
  DTOs;
- provider/daemon/sink JSON dialects are public `to_json`/`from_json` surfaces
  but only the `tracing-config` (`tracing.json`) settings schema is registered;
  `tracing-config` does not cover `background_cpus`, legacy placement keys,
  daemon fields or sink dialect;
- mutable configs can reach `TracerProvider`/daemon/sink invalid and fail late.

Tracing is the natural second validation wave after metrics: it needs
immutable `Validated*Config` values/factories, one private invariant unit
(including explicit provider validation), validated provider/daemon/sink
paths, three registered JSON dialects with schema/generated validation/field
coverage, and rows in the unified guardrail from `config-api-guardrail`.

Baseline on clean `HEAD 57dc2372` (after `validated-logger-config`): 19
modules, 630 headers (577 public + 53 detail), 274 `source_cpp`, 23 CLI tools,
231 capabilities, 1 848 requirements, 5 584 scenarios, 112 ADRs, 404 archived
changes; scenario map 2 746 / 5 584 = 49.18 %; 13 contracts; 19 JSON schemas.

## What Changes

- **Immutable validated tracing configs in existing headers:**
  `ValidatedTracerProviderConfig` (`tracer_provider_config.hpp`),
  `ValidatedTraceDaemonConfig` (`trace_daemon_config.hpp`),
  `ValidatedIceoryx2TraceSinkConfig` (`iceoryx2_trace_sink_config.hpp`) with
  private storage/read-only accessors/factories `make_validated_*_config`;
  no new public headers.
- **Centralized private invariants:** `src/tracing/tracing_config_validation.hpp`
  extracts existing daemon/sink rules and explicitly defines provider rules
  matching current settings/provider behavior (`max_tracers` bounds, rate
  window both-zero-or-valid-pair, poll interval, background_cpus thread spec
  compatibility), preserving error/status behavior; legacy `validate()`
  methods delegate.
- **Production integration:** `TracerProvider` validated-config constructor
  overloads (template + internal `SinkBinding` path), raw overloads delegate
  through factories; `nexigen-traced` loads JSON → validated
  `ValidatedTraceDaemonConfig` before session/start; `Iceoryx2TraceSink`
  validated constructor overload; raw compatibility retained; settings mapping
  unchanged; `JsonFileTraceSinkConfig`/`ChromeTraceSinkConfig` stay DTOs.
- **JSON schema registration:** add `tracer-provider-config`,
  `trace-daemon-config`, `iceoryx2-trace-sink-config` config schemas (catalog
  19 -> 22 relative; relative count +3, measured at implementation) with ADR
  0116, examples, `partial` profiles, generated validators in existing
  `src/tracing/generated/`, production manifest updates, field coverage
  emitter/parser/parser-partial rows/probes/fixtures, conformance/parity tests;
  `tracing-config` unchanged.
- **Guardrail/traceability/docs:** add tracing raw/validated rows and module
  rules to `quality/config-api.tsv`/`check_config_api.py` (depends
  `config-api-guardrail`); capability `tracing/config-api` (5 req/20
  scenarios), traceability/risk row, ADR 0116, docs/agents/tracing-config-api,
  updates to tracing docs/specs/architecture/quality-gates/glossaries/
  CHANGELOG/facts/amendments.
- No runtime output/behavior/default/hot-path change; no new public header/
  module/target/CLI/`source_cpp`; contracts 13.

## Capabilities

### New Capabilities

- `tracing/config-api`: immutable validated tracing configs/factories,
  centralized invariants, validated provider/daemon/sink paths, three
  registered tracing config JSON schemas and unified guardrail/docs (5
  requirements, 20 scenarios).

### Modified Capabilities

_None in the new-capability delta; affected tracing specs are updated in place
for validated construction/JSON dialects as recorded in ADR 0116._

## Impact

- **Performance/latency/memory:** cold construction/parsing only; no hot-path
  allocation/latency or runtime behavior change.
- **Code/build:** existing `include/nexigen/tracing/{tracer_provider_config,
  trace_daemon_config,iceoryx2_trace_sink_config,tracer_provider}.hpp`,
  `tools/nexigen-traced/{main.cpp,trace_daemon_session.hpp}`,
  `src/tracing/*_config.cpp`/`tracer_provider` files, callers/tests; private
  `src/tracing/tracing_config_validation.hpp`; no new public header or
  `source_cpp`.
- **JSON schemas/gates:** `quality/json-schemas.tsv` (+3),
  `schemas/config/{tracer-provider-config,trace-daemon-config,iceoryx2-trace-sink-config}.schema.json`,
  examples, profiles (+3 partial), field coverage + probes/fixtures, generated
  validators/manifests, `quality/config-api.tsv` + tracing rules in
  `check_config_api.py`/test, traceability/risk rows, scenario map/floors.
- **Specs/docs:** new `tracing/config-api` spec; ADR 0116; tracing specs/docs,
  architecture/thread/obs docs, quality-gates, glossaries, CHANGELOG,
  facts/overview/Russian doc/amendments.
- **Gates:** `openspec validate tracing-config-validation --strict`;
  `check_config_api --report`; JSON schema compatibility/generated/field-
  coverage/enforcement gates; tracing/daemon tests; quality gates; sequential
  CI/coverage (full eight-cell matrix deferred to the final
  `app-settings-validation` wave).
- **Expected facts after archive (cumulative after foundation + metrics +
  tracing):** modules 19; headers 630 (577+53); `source_cpp` 274; CLI 23;
  capabilities **231 -> 234**; requirements **1 848 -> 1 862**; scenarios
  **5 584 -> 5 640**; ADRs **112 -> 115**; archived changes **404 -> 407**;
  contracts 13; schemas 19 -> +3 per wave (measured).
