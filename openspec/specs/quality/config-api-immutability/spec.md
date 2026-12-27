# quality/config-api-immutability Specification

## Purpose
Pin the immutable policy and loader configuration surface across nexigen modules: private-storage policy/loader classes, nested builders and JSON factories, module-private best-effort staging, module-owned mutation boundaries, and the v3 config API guardrail.

## Requirements

### Requirement: Policy option types become immutable builder-backed values

`LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`, `SpamProtectionConfig`, `MetricCapacityConfig` and `HardwareDomainConfig` SHALL become immutable classes in existing headers with private storage, read-only accessors, nested `Builder`s, static validated JSON factories and `to_json`, eliminating public mutable fields while preserving defaults, JSON dialects and validation tokens.

#### Scenario: Policy types stay in existing headers

- **WHEN** public logging/metrics/chrono headers are inspected
- **THEN** the seven policy types are immutable classes in existing headers, no new public header is added and public header count stays 577

#### Scenario: Policy types expose no public data fields

- **WHEN** the unified config API gate scans policy types
- **THEN** each has zero public data members, private storage, no setters and read-only accessors for every former field

#### Scenario: Policy builders preserve defaults and validation

- **WHEN** default or partially configured policy builders build valid/invalid values
- **THEN** defaults, nested values, error codes and field-token precedence match the removed raw structs

#### Scenario: Policy JSON contracts stay unchanged

- **WHEN** policy values round-trip through `to_json`/static validated `from_json`, legacy keys and malformed documents
- **THEN** registered schema keys/types/atomic rejection match the 28-schema contract and examples stay valid

#### Scenario: Policy values are immutable

- **WHEN** a built policy is copied/shared and the builder is reused or mutated afterward
- **THEN** the immutable policy retains its validated state with no public mutation API

### Requirement: Loader result DTOs become immutable best-effort snapshots

`logging::Settings`/`Sinks`/`LoggerOptions`, `metrics::Settings`/`Options`/`Sinks`, `tracing::Settings`/`Options`/`Sinks`, `chrono::Settings`/`Options`, `app::Settings` and `SupervisionSettings`/`Claim` SHALL become immutable classes with private storage, read-only accessors, nested `Builder`s and JSON serialization; best-effort loaders SHALL populate partial values/diagnostics through private staging/friend access without public mutable fields.

#### Scenario: Loader types expose no public data fields

- **WHEN** loader-related public headers and the config API gate are inspected
- **THEN** all loader result types expose read-only accessors only, with private fields/no public setters and no mutable DTO exposure

#### Scenario: Best-effort loaders keep partial/diagnostic semantics

- **WHEN** subsystem/app loaders receive malformed/unreadable files or fields
- **THEN** cleaned/partial values and all diagnostics are preserved exactly as current specs/tests require, exposed through immutable accessors

#### Scenario: Loader snapshots serialize and format compatibly

- **WHEN** `to_json`, `to_string`, `std::format` and static JSON parse factories run on loader snapshots
- **THEN** JSON keys/shapes, diagnostics arrays, loaded/flags and formatter outputs match pre-change behavior

#### Scenario: Strict boundary still composes over immutable snapshots

- **WHEN** `load_validated_app_settings`/`load_validated_supervision_settings` and validated factories consume loader output
- **THEN** diagnostics rejection, fail-closed behavior and `suite_telemetry_profile` best-effort exception remain unchanged

#### Scenario: Loader builders support tests and overrides

- **WHEN** tests/overrides need modified settings snapshots
- **THEN** nested builders or module-owned immutable update APIs replace direct field mutation while preserving all defaults and validation

### Requirement: Private staging and module-owned mutation boundary

Best-effort loaders SHALL use module-private staging/friend access to produce immutable snapshots; cross-module overrides, CLI application, snapshot sink-path updates and startup policies SHALL use module-owned builders/apply functions instead of mutable public fields, with no new public mutable DTO reintroduced.

#### Scenario: Loaders populate through private staging

- **WHEN** logging/metrics/tracing/chrono/com/app loaders merge defaults, file and environment sources
- **THEN** they write through private staging/friend helpers and return/assign only immutable snapshots with identical precedence and diagnostics

#### Scenario: Cross-module overrides use module APIs

- **WHEN** `app::command_line`, `settings_bootstrap`, `execution_manager`, `TelemetryCore` or policy setup apply CLI/identity/background/sink-path overrides
- **THEN** they use module-owned builder/apply APIs with identical resulting values and error behavior; no mutable field access remains

#### Scenario: App tracing storage and supervision updates stay controlled

- **WHEN** app settings publish/replace tracing settings or supervision settings change
- **THEN** replacement happens through immutable builder/factory APIs with shared-storage semantics preserved and no public field/setter leak

#### Scenario: No accidental mutation path remains

- **WHEN** sources/headers are searched/gated for public data members or setters on policy/loader types
- **THEN** none exist, and external modules cannot mutate snapshots in place

### Requirement: Guardrail v3 pins immutable policy/loader builders and rejects mutable fields

`quality/config-api.tsv` SHALL bump to `# config_api 3` (no `policy-option`/`loader-dto` raw member rows), register immutable policy/loader types and builder methods, and `cmake/check_config_api.py` SHALL enforce zero public data members/setters, exact builder methods, qualified nested types and absence of removed raw member rows; schema/runtime/public-surface contracts stay unchanged.

#### Scenario: Registry v3 contains no raw policy/loader member rows

- **WHEN** `quality/config-api.tsv` is inspected
- **THEN** version is `# config_api 3`, policy/loader types have `member=-` immutable rows, nested builder method rows replace former field rows and old `policy-option`/`loader-dto` member rows are gone

#### Scenario: Gate validates immutable classes and builders exactly

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** it reports modules/types/validated/policy/loader/builders/methods with zero public data members and exact builder method sets

#### Scenario: Reintroduced mutable field or setter fails closed

- **WHEN** a fixture adds a public data member or public setter to a policy/loader type or drops/renames a builder method
- **THEN** the gate fixture test fails naming module/type/member

#### Scenario: Schemas, contracts and surface budgets stay unchanged

- **WHEN** JSON schema compatibility/generated/field-coverage/enforcement, platform-contract, public-surface, build-budget and layering gates run
- **THEN** 28 schemas/24 config remain with `migration_candidates=0`, 13 contracts, headers 577/630, `source_cpp` 274 and all gates pass

### Requirement: Traceability, ADR and final verification record the immutable surface

Capability `quality/config-api-immutability` SHALL bind all 20 scenarios with floor 100.0; ADR 0121 SHALL record the BREAKING conversion, private staging and module-owned mutation APIs, preserved best-effort/strict contracts and verification; docs/rules/AGENTS/facts/amendments and the final full eight-cell matrix SHALL be updated.

#### Scenario: Traceability and scenario map bind immutability capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/config-api-immutability` has floor 100.0 (20/20), all 239 capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, rules and docs record the conversion and final verification passes

- **WHEN** ADR 0121, `docs/agents/config-api.md` and all module config docs, architecture rules/AGENTS, CHANGELOG, facts and sequential quality/CI/coverage plus full eight-cell `scripts/run-test-matrix.sh -j 64` runs are inspected
- **THEN** immutable policy/loader API, private staging, module-owned mutation, preserved behavior and final matrix results are documented and all steps/cells pass with only existing skips
