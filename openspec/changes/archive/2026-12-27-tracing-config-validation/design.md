# Design

## Context

See `proposal.md` — Why. Baseline facts on `HEAD 57dc2372`: 19 modules, 630
headers (577+53), 274 `source_cpp`, 23 CLI, 231 capabilities, 1 848
requirements, 5 584 scenarios, 112 ADRs, 404 archived changes; 19 schemas
(15 config), 13 contracts; 2 746/5 584=49.18 % scenario map; 70 gates/231
risk floors.

Current tracing config surface:

- `TracerProviderConfig` (`include/nexigen/tracing/tracer_provider_config.hpp`):
  `background_cpus` CpuSet, `max_tracers` (default 16, limit
  `max_tracers_limit` 64), `max_spans_per_window`, `window_ns`,
  `worker_poll_interval_us`; no `validate()`; to_string/to_json/from_json in
  `src/tracing/record_format.cpp`; constructed into `TracerProvider`
  templates/private ctor (`tracer_provider.hpp`), app telemetry core copies
  `settings.tracing().options`; tracing settings loader validates
  `max_tracers`/bounds (see `src/tracing/tracing_settings.cpp` table)
  best-effort.
- `TraceDaemonConfig` (`trace_daemon_config.hpp`): 12 fields (service/
  recovery/event names, subscriber depth, drain interval 5..1000, ring
  capacity >0, dump dir absolute, max_dump_files >0, trigger flag, app name
  ≤63, time-base segment, bg_cpu_affinity ThreadSpec); inline
  `validate()`/private `validate_names()`; JSON cpp; loaded/validated by
  `tools/nexigen-traced/main.cpp` then passed to `TraceDaemonSession`.
- `Iceoryx2TraceSinkConfig` (`iceoryx2_trace_sink_config.hpp`): service_name
  ≤250/run-scope, app_id non-empty, subscriber depth; inline `validate()`;
  JSON cpp; passed to `Iceoryx2TraceSink`.
- `JsonFileTraceSinkConfig` (path/app_name/rotation/rate limit) and
  `ChromeTraceSinkConfig` (path) have no `validate()`; remain settings/
  construction DTOs and are not targets for validated types this wave.
- Existing schema `tracing-config` describes `tracing.json` settings
  (`loaded`, `max_tracers`, `max_spans_per_window`, `window_ns`,
  `worker_poll_interval_us`, `sinks`, `diagnostics`); generated
  `src/tracing/generated/json_schema_validation.hpp` validates partial settings
  documents in `src/tracing/tracing_settings.cpp`. Provider/daemon/sink
  standalone JSON dialects are not separately registered.
- Unified guardrail from `config-api-guardrail` (ADR 0114) is prerequisite;
  tracing rows/rules add to `quality/config-api.tsv`/`check_config_api.py`.

## Goals / Non-Goals

**Goals:**

- Immutable validated tracer provider/daemon/iceoryx2 sink configs with
  factories in existing headers; centralized private invariants including
  explicit provider validation; validated provider/daemon/sink paths while raw
  DTOs/overloads delegate compatibly.
- Register three standalone tracing config JSON dialects with schemas/
  examples/profiles/generated validators/field coverage/conformance.
- Keep tracing settings `tracing.json` schema, output behavior, errors/defaults
  and hot paths unchanged; no new public headers.

**Non-Goals:**

- No validated types for `JsonFileTraceSinkConfig`/`ChromeTraceSinkConfig`
  (no invariants; DTOs) and no changes to their constructors.
- No placement-field rename (`background_cpus`/`bg_cpu_affinity` remain;
  `TracerProviderConfig` uses CpuSet and daemon uses ThreadSpec as today), no
  removal of raw configs/overloads.
- No new public header/module/rank/target/CLI/`source_cpp`; no runtime schema/
  Python dependency; no changes to `tracing-config` schema/platform contracts.

## Decisions

### D1. Validated types/factories

- `tracer_provider_config.hpp`: `class ValidatedTracerProviderConfig` private
  fields/accessors (`background_cpus()`, `max_tracers()`,
  `max_spans_per_window()`, `window_ns()`, `worker_poll_interval_us()`,
  `to_string()`), private ctor/friend factory:
  `core::Result<ValidatedTracerProviderConfig>
  make_validated_tracer_provider_config(const TracerProviderConfig&,
  std::string_view* failure_field = nullptr) noexcept`.
- `trace_daemon_config.hpp`: `ValidatedTraceDaemonConfig` with read-only
  accessors for all 12 fields + factory.
- `iceoryx2_trace_sink_config.hpp`: `ValidatedIceoryx2TraceSinkConfig`
  with service/app-id/buffer accessors + factory.
- Existing headers only; no new public headers/header count change; no JSON on
  validated types (serialization on raw DTOs); immutable copy/move values.

### D2. Centralized invariants

`src/tracing/tracing_config_validation.hpp` (private, inline helpers included
by existing `src/tracing/*_config.cpp`/`record_format.cpp`; no new
`source_cpp`):
- Provider rules extracted from current settings/provider behavior:
  `max_tracers` in [1, `max_tracers_limit`]; rate budget either both zero
  (unlimited) or `max_spans_per_window > 0 && window_ns > 0` (reject a
  half-zero pair with the zero field token rather than silently disabling the
  budget); poll interval strictly within the shared
  `[WorkerTuning::min_poll_interval_us, WorkerTuning::max_poll_interval_us]`
  range rather than relying on runtime clamping; placement `background_cpus`
  valid CPU-set (validate via ThreadSpec CPU-only). This strictness is
  intentional: a validated config must never silently differ from the caller's
  declared policy, and the factory/legacy `validate()` share the same accepted
  boundary. Failure field tokens
  `max_tracers`/`max_spans_per_window`/`window_ns`/`worker_poll_interval_us`/
  `background_cpus`.
- Daemon rules match inline `TraceDaemonConfig::validate()` exactly:
  names bounds 255/63, time-base segment absolute/≤255, drain interval
  [5,1000], ring capacity >0, dump dir absolute/non-empty, max_dump_files >0,
  bg_cpu_affinity.validate() behavior as existing (if current validate doesn't
  check bg spec, factory must preserve acceptance; document in tests).
- Sink rules match `Iceoryx2TraceSinkConfig::validate()`: service non-empty
  ≤250 (`255-"Event"`), app_id non-empty, run-scope check.
- Legacy `validate()` methods delegate; factory optional `failure_field`
  returns canonical token; existing status/errors preserved; equivalence tests
  over valid/invalid corpus.

### D3. Provider/daemon/sink integration

- `TracerProvider`: add `const ValidatedTracerProviderConfig&` constructor
  overloads matching current template/private `SinkBinding` constructors;
  validated path uses accessors and skips config revalidation; raw
  `TracerProviderConfig` overloads validate through factory and preserve the
  `noexcept` constructor signature (no Status return). An invalid raw config
  atomically degrades to the validated default configuration rather than
  exposing invalid storage, partially clamping fields, or terminating; a valid
  raw config copies every field unchanged. This fallback is the explicit
  compatibility policy for the raw overloads and is pinned by parity tests;
  the validated path cannot fail config validation. Store needed fields/copy;
  behavior for valid configs remains unchanged.
- `nexigen-traced/main.cpp`: `load_config` parses JSON and returns
  `ValidatedTraceDaemonConfig` via factory (preserve missing/malformed/invalid
  exit code 1 and messages); `TraceDaemonSession` takes/reads validated config
  accessors or a validated wrapper preserving public/tested session API;
  compatibility raw config path in tests if needed delegates.
- `Iceoryx2TraceSink`: add validated constructor overload; raw overload
  delegates through factory; preserve validation/status behavior and sink
  start.
- `JsonFileTraceSinkConfig`/`ChromeTraceSinkConfig` untouched; settings
  `apply_to`/loaders unchanged except mapping/validated consumption where
  immediately constructed.

### D4. JSON schema registration and coverage

Add catalog rows (`quality/json-schemas.tsv`, `schemas_version 1`, kind
`config`, owner `tracing`, version 1, status `stable`, consumers
`tracing,clients`, ADR `0116-tracing-config-api.md`):
- `tracer-provider-config` -> `schemas/config/tracer-provider-config.schema.json`
- `trace-daemon-config` -> `schemas/config/trace-daemon-config.schema.json`
- `iceoryx2-trace-sink-config` -> `schemas/config/iceoryx2-trace-sink-config.schema.json`

+3 catalog rows (config +3), examples matching current JSON dialects (legacy
placement/alias keys retained where from_json accepts them; additionalProperties
true where parser ignores unknown keys), partial profiles (+3), generated
validators in existing `src/tracing/generated/json_schema_validation.hpp`
(+3 validators, profiles), production manifests/drift/enforcement updated;
field coverage manifest/probes/fixtures add emitter/parser/parser-partial paths
for all properties; conformance/parity fixtures; `tracing-config` schema
unchanged and `migration_candidates=0`.

### D5. Guardrail, capability, traceability, docs

- Prerequisite `config-api-guardrail`; add tracing rows to
  `quality/config-api.tsv`: raw `TracerProviderConfig` 5 members,
  `TraceDaemonConfig` 12 members, `Iceoryx2TraceSinkConfig` 3 members +
  3 validated `member=-`/role `validated-config` rows with ADR 0116; add
  tracing module rules in `check_config_api.py` (validated factory checks/any
  forbidden/removed rules, no new nested policies needed) + fixture tests.
- Capability `tracing/config-api` (5 requirements/20 scenarios), traceability
  row/test ids/risk row (`standard`, floor 100.0, 20/20), ADR 0116
  (`0116-tracing-config-api.md`) recording validated types, explicit provider
  validation, schema coverage, rejected alternatives (new headers, validated
  file/chrome sink DTOs, removing raw overloads, changing tracing-config
  schema) and verification; docs/agents/tracing-config-api.md + tracing specs/
  docs/quality-gates/architecture/glossaries/CHANGELOG/facts/overview/Russian
  doc/amendments.
- Expected facts after archive (cumulative): capabilities 231 -> 234,
  requirements 1 848 -> 1 862, scenarios 5 584 -> 5 640, ADRs 112 -> 115,
  archived 404 -> 407; headers 630 (577+53), `source_cpp` 274, CLI 23
  unchanged.
