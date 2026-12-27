# Spec Delta

## MODIFIED Requirements

### Requirement: Validation profiles and normalizers are declared and generated

`quality/json-schema-profiles.tsv` SHALL declare named validation profiles for
config schemas (partial/override, manifest context, normalizer paths,
allowed-empty paths) as versioned platform contract `json-schema-profiles`,
validated by the generator/gate; owner headers SHALL emit full, partial and
profile-specific validators plus normalization helpers as tables/wrappers
calling the shared core runtime.

#### Scenario: Profiles registry is strict and complete

- **WHEN** `quality/json-schema-profiles.tsv` is parsed
- **THEN** it has `# schema_profiles N` matching the version/marker/source/ADR of the `json-schema-profiles` platform-contract row, strict columns, every `config` schema has a `partial` profile, and every declared path resolves to an existing schema property

#### Scenario: Generator emits profile validators and normalizers

- **WHEN** `generate_json_schema_contracts.py --write` runs
- **THEN** each owner header exposes full and partial/profile-specific `validate_<schema>_<profile>` wrappers and declarative normalizer/allow-empty helpers with deterministic descriptors and production manifest entries, calling the shared core runtime with no inline engine copy

#### Scenario: Partial profile relaxes required checks recursively

- **WHEN** a partial-profile document omits required top-level or nested fields but has valid types/bounds/enums
- **THEN** the generated partial validator accepts it while the full validator rejects the missing required fields

#### Scenario: Partial profile still enforces value constraints

- **WHEN** a partial-profile document contains a wrong type, out-of-range value, invalid enum or disallowed strict key
- **THEN** the generated partial validator rejects it with the same path/keyword semantics as the full validator

#### Scenario: Unsupported profile declaration fails generation

- **WHEN** a profile names an unknown schema, mode, path or normalizer token, a schema cannot support its declared profile, or a profile semantic change lacks a higher version/ADR-backed contract row
- **THEN** generator/gate exits non-zero naming schema, profile and problem without rewriting generated files

### Requirement: Structured validation diagnostics preserve existing behavior

Validation failures SHALL expose bounded path/keyword/source data mapped into
existing parser/error/diagnostic contracts; previously accepted valid
documents, partial best-effort profiles, defaults, redaction, error codes and
diagnostics not related to validation remain unchanged.

#### Scenario: Structured failure fields reach diagnostics and errors

- **WHEN** generated validation fails on a hostile document in strict and lenient loaders
- **THEN** consumers see bounded JSON path, keyword and source (or existing error code) with no allocation or exception escaping

#### Scenario: Existing config and parser suites stay green

- **WHEN** existing logging/metrics/tracing/chrono/supervision/exec/observe/probe config tests and golden diagnostics run
- **THEN** previously accepted documents remain accepted, previously rejected remain rejected, and existing diagnostics/error codes are preserved

#### Scenario: Validation diagnostics are non-duplicative and bounded

- **WHEN** one invalid document triggers generated validation and legacy per-field checks
- **THEN** diagnostics are deterministic, bounded and avoid duplicate messages for the same path/keyword

#### Scenario: No public or runtime surface change

- **WHEN** public-surface, layering, header, build-budget and install gates run
- **THEN** public headers stay 500/553 (detail 53), modules 19, CLI 23, `source_cpp` is 275 for the shared core runtime, 28 schemas/24 config and 14 platform contracts stay valid, and no runtime schema/python dependency or new public header is added

### Requirement: Partial field coverage, gates and records bind enforcement

Field coverage SHALL add `parser-partial` paths/probes for all config schemas;
enforcement, profile-contract and shared-runtime checks SHALL run in quality
gates/CTest/traceability; capability `quality/json-schema-enforcement` SHALL
bind all 23 scenarios; ADR 0111, ADR 0123, docs, rule 8.7/AGENTS and generated
facts/amendments SHALL record the change.

#### Scenario: Partial coverage manifest covers every config schema property

- **WHEN** `quality/json-schema-field-coverage.tsv` and probe registry are validated
- **THEN** every property path of all 24 config schemas has emitter, parser and parser-partial rows with valid probe ids and fixtures

#### Scenario: Enforcement gate runs in runner and CTest

- **WHEN** `cmake/quality_gate_runner.py` and both Python branches of `tests/CMakeLists.txt` are inspected
- **THEN** `check_json_schema_enforcement` is registered, and `nexigen_json_schema_enforcement_gate` plus `nexigen_json_schema_enforcement_gate_selftest` handle skip-return-77 behavior

#### Scenario: Traceability and scenario map bind enforcement

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/json-schema-enforcement` is bound with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR and docs record profiles, diagnostics and enforcement

- **WHEN** ADR 0111, ADR 0123, `docs/agents/json-schema-enforcement.md`, production-validation/conformance/schemas and platform-contracts docs, rule 8.7, AGENTS, architecture docs and CHANGELOG are inspected
- **THEN** profile contract versioning, shared-runtime delegation, generated validators/normalizers, diagnostics mapping, coverage rules and review checklist are documented and linked

#### Scenario: Canonical verification passes sequentially

- **WHEN** quality gates, targeted schema/enforcement tests, CI tier, both coverage tiers and the eight-cell matrix run sequentially with `-j 64`
- **THEN** all cells pass with zero failures and only existing named skips, and profiles/generated outputs/coverage/facts stay current
