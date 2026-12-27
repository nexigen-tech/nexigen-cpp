# ADR 0119: App settings validation — immutable validated app/supervision settings, strict fail-closed boundary and preserved best-effort loaders

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `app-settings-validation`
- **Specs:** `app/validated-settings`, `app/settings`, `app/supervision`,
  `quality/config-api`
- **Decision:** Complete the validated-config series at the application
  boundary. Add immutable `ValidatedSupervisionSettings` and
  `ValidatedAppSettings` values with `make_validated_supervision_settings` /
  `make_validated_app_settings` factories in the existing owning headers
  (`include/nexigen/app/supervision_settings.hpp` and
  `include/nexigen/app/app_settings.hpp`), plus the strict fail-closed
  wrappers `load_validated_supervision_settings` and
  `load_validated_app_settings` layered on top of the preserved best-effort
  loaders. Add `resolve_supervision_channels(const ValidatedSupervisionSettings&,
  ...)` and consume validated app/supervision settings in `settings_bootstrap`,
  `Application`, `TelemetryCore` and `ApplicationSupervision` while raw
  overloads remain compatible. Extend `quality/config-api.tsv` and
  `cmake/check_config_api.py` with module `app` rows/rules and qualified nested
  type extraction (`Outer::Inner`). Keep `load_supervision_settings`,
  `load_app_settings`, `suite_telemetry_profile` and existing
  `application-config`/`supervision-config` schemas unchanged. No new public
  header, module, target, CLI, `source_cpp`, platform contract or schema row;
  hot paths are untouched. This record names `app/validated-settings`,
  `app/settings`, `app/supervision`, `quality/config-api`, `config-api`,
  `json-schema-contracts`, `public_headers` and `header_ratio`.
- **Gates:** `openspec validate app-settings-validation --strict`,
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
  --j 64`, both coverage tiers `-j 64` and the canonical full eight-cell
  `scripts/run-test-matrix.sh -j 64` run once in this final wave.
- **Follows:** ADR 0098, ADR 0100, ADR 0101, ADR 0103, ADR 0104, ADR 0107,
  ADR 0109, ADR 0110, ADR 0111, ADR 0112, ADR 0113, ADR 0114, ADR 0115,
  ADR 0116, ADR 0117, ADR 0118

## Context

`app::Settings` and `app::SupervisionSettings` are the top-level settings
boundary for every application, but before this change they existed only as
mutable aggregates produced by best-effort subsystem loaders. There was no
immutable validated application/supervision value: startup consumers relied on
loader status/diagnostics and validated supervision overrides only later
during channel resolution.

Global tightening of the existing best-effort loaders was rejected. The
logging, metrics, tracing, chrono, supervision and application settings
specifications explicitly define best-effort partial merge with
`SettingsDiagnostic` reporting; `Application`/`settings_bootstrap` already fail
fast on loader diagnostics; `suite_telemetry_profile` deliberately uses
best-effort `load_app_settings` to write partial/default snapshot profiles.
Making loaders fail-closed would break documented contracts, diagnostics
tooling and tests, and is orthogonal to config encapsulation.

## Decision

### D1. Immutable validated types and factories in existing headers

`include/nexigen/app/supervision_settings.hpp` declares
`ValidatedSupervisionSettings` with private copies of the checkpoint, health,
claim, Function Group, trigger and loaded fields, read-only accessors
(`checkpoint_service()`, `health_service()`, `claim()`, `function_group()`,
`trigger_service()`, `loaded()`), `to_string()`, ADL `to_json`, a
`std::formatter` specialization and a private default constructor.
`make_validated_supervision_settings(const SupervisionSettings&,
std::string_view* failure_field = nullptr)` returns
`core::Result<ValidatedSupervisionSettings>`; it rejects non-empty diagnostics
(field token = first non-empty diagnostic field, or `supervision`),
`claim.interval < 0` (`claim.interval`) and `function_group` longer than
`kSmStatusNameBytes` (`function_group`) in canonical order without producing a
partial value. Run-scoped override scope/length validation stays in
`resolve_supervision_channels`, where the suite run id is known; valid
standalone explicit names remain accepted and long overrides still reach their
historical transport error paths.

`include/nexigen/app/app_settings.hpp` declares `ValidatedAppSettings` with
private immutable copies of `app_name`, `logging`, `metrics`, shared
`shared_ptr<const tracing::Settings>` storage, `chrono`, `background_cpus`,
`app_id` and `ValidatedSupervisionSettings supervision`, read-only accessors
(`app_name()`, `app_id()`, `background_cpus()`, `logging()`, `metrics()`,
`tracing()`, `chrono()`, `supervision()`), `to_string()`, ADL `to_json` and a
`std::formatter` specialization. `make_validated_app_settings(const Settings&,
std::string_view* failure_field = nullptr)` rejects any non-empty diagnostics
in logging, metrics, tracing, chrono or supervision and delegates supervision
invariants to the supervision factory; failure returns
`ErrorCode::InvalidArgument` with no partially validated value.
`validate_app_settings(const Settings&) noexcept` is the status-only form.
Copy/move preserve value semantics and tracing copies share immutable storage.
No new public header is added; public headers stay 577 of 630 total.

### D2. Strict fail-closed loaders over preserved best-effort loaders

`load_validated_supervision_settings(const core::SettingsPath&,
ValidatedSupervisionSettings&) noexcept` runs the existing best-effort
`load_supervision_settings()` into a local temporary, preserves missing-file
default/empty/`loaded = false` semantics and loader `SystemError` /
`InvalidArgument` failures, validates through the factory and assigns `out`
only on success (no partial validated output on failure).
`load_validated_app_settings(const AppSettingsPaths&, bool apply_environment =
true) noexcept -> core::Result<ValidatedAppSettings>` runs the existing
`load_app_settings()` into a local temporary, propagates loader failures
(`SystemError`/`InvalidArgument`) and validates through the factory; failure
produces no partial validated value. Existing `load_supervision_settings`,
`load_app_settings` and all subsystem loaders stay byte-for-byte compatible in
their best-effort partial-result/diagnostic contracts.

### D3. Channel resolution and startup integration

`resolve_supervision_channels(const ValidatedSupervisionSettings&, ...)` maps
validated accessors into the existing resolution logic and preserves exact
convention/override/run-scope/claim outputs and `InvalidArgument` semantics
for diagnostic-free settings; the raw `SupervisionSettings` overload remains
compatible. `settings_bootstrap` validates loaded settings after CLI identity
and level overrides and carries the immutable `ValidatedAppSettings` into
`Application`; `Application` consumes its `supervision()` accessor before
`TelemetryCore::initialize` and passes it into
`ApplicationSupervision::initialize` (the raw detail overload builds the
validated value via the factory), and the
`TelemetryCore` command-line initialize path validates after mapping/CLI
overrides while the explicit raw `initialize(const Settings&)` overload keeps
its documented degraded-startup opt-in. `execution_manager` validates the
final snapshot settings while preserving its fail-on-load-status behavior;
`suite_telemetry_profile` intentionally keeps the documented best-effort
exception so an invalid or unreadable settings file still produces a
partial/default telemetry profile. Existing error codes and diagnostic text
for settings failures, supervision failures and transport failures are
preserved.

### D4. Guardrail and schema compatibility

`quality/config-api.tsv` gains module `app` rows: `Settings` (8 raw members),
`SupervisionSettings` (7), nested `SupervisionSettings::Claim` (3) and the two
validated types (`member = -`, role `validated-config`, ADR 0119).
`cmake/check_config_api.py` extracts qualified nested type definitions
(`Outer::Inner`) through comment/string-safe body scanning and adds
`MODULE_RULES["app"]` requiring nested `claim` on `SupervisionSettings`,
forbidding flattened `claim_channel`/`claim_event`/`claim_interval` fields and
naming the validated factories. Existing `application-config` and
`supervision-config` JSON schemas, profiles, generated validators and field
coverage remain unchanged (`migration_candidates=0`); strict validation
consumes the same semantic contract without adding a schema row.

### D5. Traceability, records and verification

Capability `app/validated-settings` has 5 requirements and 20 scenarios,
traceability/risk rows at floor 100.0 (20/20 scenarios bound), this ADR,
`docs/agents/app-settings-validation.md`, updated app/settings and subsystem
settings docs/specs, architecture rules, `AGENTS.md`, quality gates,
architecture and glossary entries, `CHANGELOG.md`, generated facts and
archive amendments. Verification runs openspec strict validations, config API
gate and fixture selftest, JSON schema compatibility/generated/field-coverage/
enforcement gates, app/command-line/runtime/supervision/suite-profile tests,
quality gates, sequential CI tier, both coverage tiers and the final full
eight-cell `scripts/run-test-matrix.sh -j 64`; no logs are committed and the
tree is clean.

## Rejected alternatives

- **Globally fail-closed best-effort loaders:** rejected; documented
  best-effort partial merge/diagnostics contracts, `suite_telemetry_profile`
  snapshot generation and existing loader tests depend on them. The strict
  boundary is additive.
- **Removing `loaded`/`diagnostics` fields or raw aggregates:** rejected;
  existing diagnostics tooling, JSON serialization, positional aggregate
  initialization and compatibility consumers use them.
- **Adding new public headers for validated types:** rejected; the validated
  values live beside their raw DTOs in existing headers and public headers
  stay 577/630.
- **Reimplementing validated subsystem settings inside `ValidatedAppSettings`:**
  rejected; the validated app value wraps clean copies and delegates
  supervision invariants while subsystem validation stays with its owning
  module and schema.
- **Registering a new app JSON schema:** rejected; `application-config` and
  `supervision-config` already cover the raw JSON dialects and remain
  unchanged.

## Verification

`check_config_api.py --report` reports 6 modules, 35 types, 116 raw members,
15 validated types and 17 headers (module `app`: 5 types, 18 raw members, 2
validated types, 2 headers). Current facts after archive are 237 capabilities
(5 requirements / 20 scenarios added), 1 876 requirements, 5 696 scenarios, 118
ADRs and 410 archived changes; modules 19, headers 630 (577 public + 53
detail), `source_cpp` 274, CLI tools 23 and 13 platform contracts stay
unchanged. Targeted app/command-line/runtime/supervision/suite-profile tests,
quality gates, CI tier, both coverage tiers and the canonical full eight-cell
matrix pass with zero failures and only existing named skips.
