# app/validated-settings Specification

## Purpose

Defines the immutable validated application and supervision settings values, their factories and strict fail-closed loaders layered additively over the preserved best-effort settings loaders, validated channel resolution and application startup consumption, and the unified config API guardrail and verification for the final validated-config wave.

## Requirements

### Requirement: App and supervision settings get immutable validated values

`app::SupervisionSettings` and `app::Settings` SHALL have immutable `ValidatedSupervisionSettings` and `ValidatedAppSettings` counterparts in existing `supervision_settings.hpp`/`app_settings.hpp` with private storage, read-only accessors and factories returning `core::Result`, without new public headers.

#### Scenario: Validated app/supervision types live in existing headers

- **WHEN** app public headers are inspected
- **THEN** `ValidatedSupervisionSettings`, `ValidatedAppSettings` and factories are declared in existing headers and public header count stays 577

#### Scenario: Validated types expose no public data fields

- **WHEN** the unified config API gate scans validated app types
- **THEN** each has zero public data members, private storage/ctor, no setters and read-only accessors for overrides/claim/app fields/subsystem settings

#### Scenario: Valid factories preserve clean settings

- **WHEN** factories receive diagnostic-free supervision settings and app settings
- **THEN** validated values preserve fields, tracing storage/accessor semantics and `to_string()`/JSON rendering

#### Scenario: Invalid or diagnosed settings fail atomically

- **WHEN** supervision settings carry diagnostics/invalid override bounds/claim data or app settings carry any subsystem diagnostics
- **THEN** factory returns `InvalidArgument` with canonical field/source token and no partial validated value

#### Scenario: Validated values are immutable

- **WHEN** validated settings are copied/shared and the source builder or immutable snapshot is updated/reused
- **THEN** immutable values retain their validated state with no public mutation API

### Requirement: Strict validation boundary sits on top of best-effort loaders

Strict factories/loaders SHALL add an opt-in fail-closed boundary — `validate_app_settings`, `make_validated_app_settings`, `load_validated_supervision_settings` and `load_validated_app_settings` — that reject unreadable/malformed/diagnosed settings without returning partial values, while existing best-effort loaders keep their documented diagnostics/partial contracts unchanged.

#### Scenario: Strict supervision load fails closed

- **WHEN** `load_validated_supervision_settings` encounters missing/unreadable/malformed or diagnosed files
- **THEN** it returns the appropriate error (`SystemError`/`InvalidArgument`/`NotFound` per contract) and produces no validated value (missing file yields valid defaults or documented NotFound semantics)

#### Scenario: Strict app load rejects any subsystem diagnostics

- **WHEN** any of the six subsystem loaders records a diagnostic or file read fails
- **THEN** `load_validated_app_settings` returns `InvalidArgument`/`SystemError` and no partial `ValidatedAppSettings`

#### Scenario: Best-effort loaders stay compatible

- **WHEN** existing `load_supervision_settings`/`load_app_settings` run with malformed fields/files
- **THEN** they record diagnostics and return best-effort partial settings exactly as current specs/tests require

#### Scenario: Suite profile generation keeps documented best-effort exception

- **WHEN** `generate_suite_telemetry_profile` loads settings to write partial/default profiles
- **THEN** it continues using best-effort loading (notified/guarded) and the exception is documented/tested

### Requirement: Startup supervision/application consume validated settings

`resolve_supervision_channels` SHALL expose only the `ValidatedSupervisionSettings` overload (raw overload removed, ADR 0120), preserving convention/override/run-scope validation; `Application`, `ApplicationSupervision` and `settings_bootstrap` SHALL consume validated app/supervision settings on startup with unchanged errors and diagnostics. Retained best-effort settings conveniences validate internally through `make_validated_supervision_settings`/validated app factories before delegating.

#### Scenario: Validated channel resolution preserves rules

- **WHEN** `resolve_supervision_channels(const ValidatedSupervisionSettings&, ...)` resolves convention names, explicit overrides, claim channels and out-of-scope failures
- **THEN** outputs and `InvalidArgument` semantics match the former raw resolver behavior for diagnostic-free settings

#### Scenario: Validated resolution preserves historical behavior

- **WHEN** callers map best-effort `SupervisionSettings` through `make_validated_supervision_settings` and call `resolve_supervision_channels(const ValidatedSupervisionSettings&, ...)`
- **THEN** convention, override, run-scope, claim and error behavior is preserved and the removed raw overload is absent

#### Scenario: Application startup validates before constructing policies

- **WHEN** `Application::create`/`settings_bootstrap` loads settings and applies CLI identity/pool/level overrides
- **THEN** it obtains validated app/supervision settings before constructing supervision/policies, preserving existing error codes/diagnostic text for failures

#### Scenario: Existing app/settings behavior and schemas stay unchanged

- **WHEN** app settings, command line, application runtime, supervision channels and schema compatibility tests run
- **THEN** existing application-config/supervision-config schemas, serialization, defaults and valid behavior match pre-change results

### Requirement: Guardrail and schema coverage include app settings types

`quality/config-api.tsv` (`# config_api 3`)/`check_config_api.py` SHALL register app `Settings`, `SupervisionSettings`, nested `SupervisionSettings::Claim` as immutable `validated-loader` rows with nested builders and validated types/builders with module rules; the gate SHALL support qualified nested type extraction, reject old member rows and raw supervision resolution, and existing `application-config`/`supervision-config` schema/field coverage must remain valid (ADR 0120/0121).

#### Scenario: Guardrail registers app raw and validated types

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** immutable validated-loader rows (`Settings`, `SupervisionSettings`, `SupervisionSettings::Claim`) and validated types/builders are registered with immutability/private-storage/builder checks and all prior modules remain valid

#### Scenario: Nested qualified type extraction works

- **WHEN** gate extracts members from `SupervisionSettings::Claim`
- **THEN** it locates the nested type safely with comments/strings masked and rejects mismatch/stale rows

#### Scenario: Existing app JSON schemas stay registered

- **WHEN** `check_json_schema_compatibility.py --report` and field-coverage/enforcement gates run
- **THEN** `application-config`/`supervision-config` remain unchanged with `migration_candidates=0`, generated validators/profiles/coverage are current, and strict validation uses the same schema contract

#### Scenario: No public surface/runtime drift

- **WHEN** public-surface, layering, header-size/closure and source checks run
- **THEN** public headers stay 577/630, `source_cpp` stays 274, no new header/target/CLI/module is added and hot paths are untouched

### Requirement: Best-effort policy decision, records and final verification

The change SHALL document why best-effort loaders remain and strict validation is layered at the startup boundary; traceability, ADR 0119, docs, facts and the final full eight-cell matrix verification SHALL record the completed series.

#### Scenario: Traceability and scenario map bind app capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `app/validated-settings` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR and docs record strict boundary and best-effort rationale

- **WHEN** ADR 0119, `docs/agents/app-settings-validation.md`, app/settings and settings-loader docs, architecture-rules, AGENTS, CHANGELOG and generated records are inspected
- **THEN** why best-effort loaders remain, strict wrapper/factory API, startup integration, `suite_telemetry_profile` exception and verification are documented

#### Scenario: Final canonical verification and full matrix pass sequentially

- **WHEN** quality gates, targeted tests, CI tier, coverage tiers and the canonical full eight-cell `scripts/run-test-matrix.sh -j 64` run sequentially in this final wave
- **THEN** all cells/steps pass with zero failures and only existing named skips, facts match cumulative expectations and generated artifacts stay current
