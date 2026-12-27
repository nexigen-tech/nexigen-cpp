# quality/config-api-retirement Specification

## Purpose

Defines the BREAKING retirement of raw top-level construction config DTOs and
compatibility overloads across logging, metrics, tracing, chrono, com and raw
supervision resolution, their replacement by nested builders, validated JSON
and validated settings factories, the documented loader-DTO exception,
guardrail v2, preserved external/runtime contracts, traceability, ADR 0120 and
final verification.

## Requirements

### Requirement: Raw construction config types and compatibility overloads are removed

Public construction configs in logging, metrics, tracing, chrono and com SHALL expose only immutable validated values, builders and validated JSON. Raw top-level config DTOs and compatibility overloads (raw `initialize`/`open`/constructors, `config_error`/validate wrappers, raw parsers and raw supervision resolution) SHALL be removed without shims; best-effort loader DTOs remain documented exceptions. Retained `initialize(const Settings&)` overloads validate internally, not raw APIs.

#### Scenario: Raw top-level config DTOs are absent from public headers

- **WHEN** public headers under `include/nexigen/{logging,metrics,tracing,chrono,com}` and `supervision_settings.hpp` are inspected
- **THEN** `FileLoggerConfig`, `ConsoleLoggerConfig`, `Iceoryx2LoggerConfig`, `LogDaemonConfig`, `MetricProviderConfig`, `MetricDaemonConfig`, `Iceoryx2MetricSinkConfig`, `TracerProviderConfig`, `TraceDaemonConfig`, `Iceoryx2TraceSinkConfig`, `ProviderConfig`, `TimeBaseDaemonConfig`, `TelemetrySpoolConfig` and raw `SupervisionSettings` construction usage are absent as construction API types

#### Scenario: Compatibility overloads are removed

- **WHEN** logger/provider/sink/daemon/spool headers and supervision_channels are inspected
- **THEN** raw-config `initialize`/constructor/`open`/`resolve_supervision_channels` overloads, `apply_to(Settings, RawConfig&)` functions and `config_error`/raw `validate()` compatibility wrappers are absent, with validated/JSON/builder entry points only

#### Scenario: Best-effort loader result DTOs remain intentionally

- **WHEN** subsystem and app settings loaders are inspected
- **THEN** `logging::Settings`, `metrics::Settings`, `tracing::Settings`, `chrono::Settings`, `app::Settings` and `SupervisionSettings` remain documented best-effort loader result DTOs with diagnostics/partial semantics, registered as `loader-dto` and excluded from construction config API; the retained `initialize(const Settings&)` convenience overloads on file/console/iceoryx2 loggers and `TelemetryCore` (plus the internal `ApplicationSupervision` detail overload) are documented best-effort conveniences that map/validate internally through builders or settings factories before construction

#### Scenario: In-repo callers migrate without compatibility shims

- **WHEN** sources, tools, examples and tests are searched for removed raw config types/overloads
- **THEN** no reference remains, no alias/shim header exists, and all compiled targets use validated types/builders/JSON paths

#### Scenario: No public surface growth

- **WHEN** public-surface, layering and build-budget gates run
- **THEN** public headers remain 577 (630 total), no new module/target/CLI/`source_cpp` is added and all gates pass

### Requirement: Builders and validated JSON/settings factories replace raw construction

Each validated config SHALL be constructible through a nested `Builder` in its existing owning header (private fields, fluent setters, `build() -> core::Result<Validated...>`) and through validated JSON/settings factories; `to_json` on validated values and static `from_json` factories SHALL preserve the registered JSON dialects, legacy keys and atomic failure semantics.

#### Scenario: Nested builders cover every validated config

- **WHEN** public headers are inspected for validated configs
- **THEN** each `Validated*Config`/`Validated*Settings` exposes a nested `Builder` with fluent setters for its fields and `build()` validating through the single private invariant unit

#### Scenario: Builders preserve defaults and field tokens

- **WHEN** builders are default-constructed, partially set, built with valid/invalid values
- **THEN** defaults, nested policy values, error codes and field-token precedence match the pre-change factories/validators

#### Scenario: Validated JSON parsing/serialization preserves contracts

- **WHEN** validated configs round-trip through `to_json`/static `from_json` JSON factories, legacy placement keys and malformed documents
- **THEN** external JSON keys/types/legacy acceptance/atomic rejection match the registered 28-schema contract; raw JSON examples and conformance coverage stay valid

#### Scenario: Settings mapping produces validated configs directly

- **WHEN** settings loaders/apply mapping construct logger/provider/sink/spool/supervision configs
- **THEN** `make_validated_*_config(const Settings&)`/validated loaders return validated values directly with unchanged defaults, diagnostics and redaction

#### Scenario: App/supervision startup uses validated construction only

- **WHEN** `Application`/`ApplicationSupervision`/`TelemetryCore`/`settings_bootstrap` and `cli` construct configs
- **THEN** only builders/validated JSON/settings factories are used; raw settings DTOs remain loader outputs and `suite_telemetry_profile` keeps its documented best-effort exception

### Requirement: Config API guardrail v2 pins builders and forbids raw config reintroduction

`quality/config-api.tsv` SHALL bump to `# config_api 2` with rows for validated types and builder public methods (and retained policy/loader-DTO types), raw top-level config rows removed; `cmake/check_config_api.py` SHALL extract builder methods, verify validated immutability, forbid raw construction config types/overloads and update module rules/fixture tests.

#### Scenario: Registry v2 records builder/validated surface

- **WHEN** `quality/config-api.tsv` is inspected
- **THEN** version is `# config_api 2`, validated types have `member=-`/role `validated-config`, builder public setters/builders have unique rows with ADR 0120, and removed raw top-level config rows are gone

#### Scenario: Gate validates builder methods exactly

- **WHEN** `check_config_api.py --root . --report` runs
- **THEN** it extracts public builder method declarations safely and rejects extra/missing/renamed/stale rows naming module/type/method

#### Scenario: Reintroduced raw config API fails closed

- **WHEN** a fixture reintroduces a raw top-level config struct, raw overload or shim or adds a public field to validated/builder types
- **THEN** the gate fixture test fails naming the offending declaration

#### Scenario: Retained policy/loader DTO rows stay governed

- **WHEN** policy value types (`LoggerPolicyConfig`, `FileLogPolicy`, `MetricCapacityConfig`, `HardwareDomainConfig`, etc.) and loader result DTOs are inspected
- **THEN** their public fields/roles remain registered with explicit `policy-option`/`loader-dto` roles and are not accepted as validated config values without builder/validated conversion; only documented best-effort settings convenience overloads accept loader DTOs and they validate internally through builders/settings factories (or preserve the documented degraded startup) before constructing

### Requirement: Behavior, external schemas and runtime contracts stay unchanged

Removing raw construction APIs SHALL keep logger/provider/sink/daemon/spool runtime behavior, defaults, error codes, diagnostics, hot paths, registered JSON schemas, platform contracts and stored formats unchanged.

#### Scenario: Existing runtime behavior is preserved

- **WHEN** logging/metrics/tracing/chrono/com spool/app runtime, rotation, retention, placement, replay and degraded-path tests run
- **THEN** outputs, formats, errors and diagnostics match pre-change results

#### Scenario: JSON schema catalog stays compatible

- **WHEN** `check_json_schema_compatibility.py --report`, generated/field-coverage/enforcement gates run
- **THEN** all 28 schemas remain at `schemas_version 1` with `migration_candidates=0`, 24 config schemas unchanged in keys/bounds/examples, and generated validators/profiles/coverage stay current

#### Scenario: No runtime or platform-contract drift

- **WHEN** contract compatibility, headers/JSON-free/layering and latency/allocation checks run
- **THEN** 13 platform contracts, public API budgets, JSON-free header properties and real-time hot paths remain unchanged

### Requirement: Traceability, ADR and final verification record the retirement

Capability `quality/config-api-retirement` SHALL bind all 20 scenarios with floor 100.0; ADR 0120 SHALL record the BREAKING removal, prior ADR 0112-0119 compatibility period as deprecation window, migration guide and verification; docs/rules/AGENTS/facts/amendments and the final full eight-cell matrix SHALL be updated.

#### Scenario: Traceability and scenario map bind retirement capability

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/config-api-retirement` has risk floor 100.0 (20/20), all 238 capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR, rules and docs record deprecation-window removal

- **WHEN** ADR 0120, `docs/agents/config-api.md`, `logging-config-api.md`, `validated-logger-config.md`, metrics/tracing/chrono/com/app docs, architecture-rules, AGENTS and CHANGELOG are inspected
- **THEN** raw API removal, builders/JSON migration, best-effort loader-DTO exception, deprecation window and review checklist are documented and linked

#### Scenario: Final canonical verification and full matrix pass sequentially

- **WHEN** quality gates, targeted tests, CI tier, both coverage tiers and the full eight-cell `scripts/run-test-matrix.sh -j 64` run sequentially in this final wave
- **THEN** all cells/steps pass with zero failures and only existing named skips, facts are current and clean records/amendments are produced
