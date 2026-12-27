# Proposal

## Why

`app::Settings` and `SupervisionSettings` are the top-level settings boundary
for every application, but currently they are mutable aggregates produced by
best-effort subsystem loaders; `SupervisionSettings` also carries `loaded` and
`diagnostics` fields alongside overrides, and `resolve_supervision_channels`
validates overrides only later during channel resolution. There is no
immutable validated application/supervision settings value, and startup
consumers rely on loader status/diagnostics rather than a single typed
validated boundary.

At the same time, **globally tightening the existing best-effort loaders is not
the right move**:

- `logging`, `metrics`, `tracing`, `chrono`, `supervision` and application
  settings specs explicitly define best-effort partial merge with
  `SettingsDiagnostic` reporting; `Application`/`settings_bootstrap` already
  fails fast when diagnostics exist;
- `suite_telemetry_profile` deliberately uses best-effort `load_app_settings`
  (ignores status) to write partial/default snapshot profiles; tests pin
  partial/diagnostic behavior across all loaders;
- making loaders fail-closed/no-partial-output would break documented
  contracts, diagnostics tooling and tests, and is orthogonal to config
  encapsulation.

This change therefore completes the validated-config series with a **strict
validated boundary layered on top of the preserved best-effort loaders**:

- immutable `ValidatedSupervisionSettings` (`supervision_settings.hpp`) and
  `ValidatedAppSettings` (`app_settings.hpp`) with factories and read-only
  accessors; factories reject non-empty diagnostics and validate fields;
- strict fail-closed wrappers `load_validated_supervision_settings` /
  `load_validated_app_settings` (no partial output on error) alongside the
  unchanged best-effort loaders;
- `resolve_supervision_channels(const ValidatedSupervisionSettings&)` and
  application startup (`Application`, `ApplicationSupervision`,
  `settings_bootstrap`) consume validated values while preserving raw overloads
  and error/diagnostic behavior;
- unified guardrail rows for `app::Settings`, `SupervisionSettings`,
  `SupervisionSettings::Claim` (gate nested-type support) and validated types;
  existing `application-config`/`supervision-config` schemas unchanged.

This is the last change in the series and is the only wave that runs the full
eight-cell `scripts/run-test-matrix.sh -j 64`.

Baseline on clean `HEAD 57dc2372`: 19 modules, 630 headers (577 public + 53
detail), 274 `source_cpp`, 23 CLI, 231 capabilities, 1 848 requirements, 5 584
scenarios, 112 ADRs, 404 archived changes; 13 platform contracts; 19 JSON
schemas; scenario map 2 746/5 584=49.18 %.

## What Changes

- **Immutable validated types/factories in existing headers:**
  `ValidatedSupervisionSettings` (private copies of checkpoint/health/claim/
  function_group/trigger overrides + read-only accessors/`to_string`),
  `ValidatedAppSettings` (private app_name/app_id/background_cpus/subsystem
  settings/tracing shared storage/validated supervision, read-only accessors/
  `to_string`); factories `make_validated_supervision_settings` /
  `make_validated_app_settings` return `core::Result` and optional
  failure field/source token; no new public headers.
- **Strict validation boundary:** `validate_app_settings(const Settings&)`
  rejects any non-empty subsystem diagnostics (logging/metrics/tracing/chrono/
  supervision/application) and invalid aggregate fields; supervision factory
  rejects non-empty diagnostics and invalid override/claim bounds; strict
  loaders load best-effort into locals then validate, returning `SystemError`/
  `InvalidArgument` without partial validated output; existing best-effort
  loaders stay exactly as documented/tested (no global behavior break).
- **Startup integration and compatibility:** `resolve_supervision_channels`
  validated overload preserves convention/override/run-scope/claim semantics;
  `Application`, `ApplicationSupervision` and `settings_bootstrap` use
  validated settings before constructing policies/supervision while preserving
  error codes/diagnostic messages; raw overloads remain compatible;
  `suite_telemetry_profile` intentionally keeps best-effort `load_app_settings`
  and its exception is documented/tested; CLI identity/pool/level overrides
  apply before strict validation.
- **Guardrail extension:** add module `app` rows to unified
  `quality/config-api.tsv` (`Settings` 8 raw fields, `SupervisionSettings` 7,
  nested `SupervisionSettings::Claim` 3; validated types 2 `member=-`/role
  `validated-config`); extend `check_config_api.py` to extract qualified nested
  types (`Outer::Inner`) and app module rules; fixture tests updated.
- **Existing JSON schemas/coverage preserved:** `application-config` and
  `supervision-config` stay registered with unchanged examples/profiles/field
  coverage and generated validators; strict factories validate the same
  semantic contract without adding a new schema row.
- **Capability/traceability/docs:** capability `app/validated-settings` (5
  requirements, 20 scenarios), traceability/risk row (`standard`, floor 100.0),
  ADR 0119 (`0119-app-settings-validation.md`), docs/agents/
  app-settings-validation.md, updates to app/settings and subsystem settings
  docs/specs, architecture-rules/AGENTS, quality-gates, architecture,
  glossaries, CHANGELOG, facts/overview/Russian doc/amendments.
- **No runtime/hot-path/public-surface change:** no new public header/module/
  target/CLI/`source_cpp`; spool/settings schemas and platform contracts
  unchanged; final wave runs full matrix once.

## Capabilities

### New Capabilities

- `app/validated-settings`: immutable validated app/supervision settings,
  strict fail-closed loaders over preserved best-effort loaders, validated
  channel resolution/startup consumption, nested-type guardrail support and
  final full-matrix verification (5 requirements, 20 scenarios).

### Modified Capabilities

_None in the new-capability delta; existing app/settings and loader specs are
updated in place to reference the additive strict boundary and documented
best-effort preservation._

## Impact

- **Performance/latency/memory:** cold startup/settings only; no hot-path or
  steady-state behavior/allocation change.
- **Code/build:** existing `include/nexigen/app/{supervision_settings,
  app_settings, supervision_channels}.hpp`, `src/app/{app_settings,
  supervision_settings, supervision_channels, settings_bootstrap}.cpp`,
  `Application`/`TelemetryCore` startup paths, `src/exec/suite/
  suite_telemetry_profile.cpp` exception/test, callers/tests; no new public
  header or `source_cpp`.
- **Guardrail/traceability:** `quality/config-api.tsv` app rows/rules,
  `check_config_api.py` nested-type extraction/fixtures, traceability/risk rows,
  scenario map/floors, ADR 0119/docs/facts/amendments.
- **Gates:** `openspec validate app-settings-validation --strict`;
  `check_config_api --report`; JSON schema compatibility/generated/field-
  coverage/enforcement gates; app/command-line/runtime/supervision tests;
  quality gates; sequential CI tier; both coverage tiers; **final full
  eight-cell `scripts/run-test-matrix.sh -j 64`**; temp-copy negative tests
  (diagnosed settings accepted by strict factory, partial output on strict
  failure, best-effort regression, nested guardrail row mismatch, startup
  error drift) fail closed.
- **Expected facts after archive (cumulative final series):** modules 19;
  headers 630 (577+53); `source_cpp` 274; CLI 23; capabilities **231 -> 237**;
  requirements **1 848 -> 1 876**; scenarios **5 584 -> 5 696**; ADRs
  **112 -> 118**; archived changes **404 -> 410**; contracts 13; JSON schemas
  19 -> +12 across waves (measured; app wave adds none).
