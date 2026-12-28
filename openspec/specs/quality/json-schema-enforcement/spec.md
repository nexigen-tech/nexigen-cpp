# quality/json-schema-enforcement Specification

## Purpose

Declare validation profiles and generated normalizers, ensure every production JSON loader consumes generated validation results with structured diagnostics, remove hand-coded parser special cases, add partial field coverage and parity probes, and gate the model without changing schemas, contracts or public surface.

## Requirements

### Requirement: Validation profiles and normalizers are declared and generated

`quality/json-schema-profiles.tsv` SHALL declare named validation profiles for
config schemas (partial/override, manifest context, normalizer paths,
allowed-empty paths) as versioned platform contract `json-schema-profiles`,
validated by the generator/gate; owner generated headers SHALL declare full,
partial and profile-specific validators plus normalization helpers, while
compiled generated units provide tables/wrappers calling the shared runtime.

#### Scenario: Profiles registry is strict and complete

- **WHEN** `quality/json-schema-profiles.tsv` is parsed
- **THEN** it has `# schema_profiles N` matching the version/marker/source/ADR of the `json-schema-profiles` platform-contract row, strict columns, every `config` schema has a `partial` profile, and every declared path resolves to an existing schema property

#### Scenario: Generator emits profile validators and normalizers

- **WHEN** `generate_json_schema_contracts.py --write` runs
- **THEN** each owner header declares full and partial/profile-specific `validate_<schema>_<profile>` validators and declarative normalizer helpers, its compiled unit defines them with deterministic descriptors and production manifest v3 entries calling the shared core runtime with no inline engine copy

#### Scenario: Partial profile relaxes required checks recursively

- **WHEN** a partial-profile document omits required top-level or nested fields but has valid types/bounds/enums
- **THEN** the generated partial validator accepts it while the full validator rejects the missing required fields

#### Scenario: Partial profile still enforces value constraints

- **WHEN** a partial-profile document contains a wrong type, out-of-range value, invalid enum or disallowed strict key
- **THEN** the generated partial validator rejects it with the same path/keyword semantics as the full validator

#### Scenario: Unsupported profile declaration fails generation

- **WHEN** a profile names an unknown schema, mode, path or normalizer token, a schema cannot support its declared profile, or a profile semantic change lacks a higher version/ADR-backed contract row
- **THEN** generator/gate exits non-zero naming schema, profile and problem without rewriting generated files

### Requirement: Every production JSON loader consumes generated validation results

All production inbound JSON loaders SHALL call their owner's generated full/partial/profile validator and use the returned result: strict/atomic parsers keep their false/Status failure path, best-effort settings loaders record structured validation diagnostics through their existing diagnostics stream, and no call site may discard or cast away the validator result.

#### Scenario: Strict parsers enforce full validation

- **WHEN** `ObserveConfig`, probe config, metrics-bridge section, recorder daemon config, suite manifest load or application settings receive invalid full documents
- **THEN** generated validation failure returns the parser's existing failure/error behavior without mutating outputs

#### Scenario: Best-effort settings loaders no longer discard validation

- **WHEN** logging, metrics, tracing, chrono or supervision settings loaders validate a document
- **THEN** the generated validator result is inspected and a failure records path/keyword/source diagnostics instead of being ignored

#### Scenario: Partial override documents remain accepted

- **WHEN** a partial override/profile document with a subset of fields is loaded into settings
- **THEN** partial validation passes and legacy merge/default/diagnostic behavior applies as before

#### Scenario: Invalid values are diagnosed or rejected

- **WHEN** a partial document contains a wrong type, bound violation or invalid enum
- **THEN** the loader records the structured validation diagnostic or rejects per its existing contract, and existing tests/diagnostics remain compatible

#### Scenario: Static enforcement gate rejects ignored validators

- **WHEN** `check_json_schema_enforcement.py` scans production parser sources
- **THEN** a `validate_*` call whose return is discarded, negated incorrectly or missing in an owner parser fails naming file, schema and call site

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
- **THEN** public headers stay 500/553 (detail 53), modules 19, CLI 23, `source_cpp` is 283 (shared core runtime plus eight compiled owner units), 10 header/unit pairs remain private, 28 schemas/24 config and 14 platform contracts stay valid, and no runtime schema/python dependency or new public header is added

### Requirement: Parser special-case normalization moves into declarative generated helpers

Schema-specific parser bridges (case-insensitive dependency-state normalization in suite manifest/manifest accessor and empty `session_root` allowance in the manifest recorder context) SHALL move to declarative profile/normalizer declarations and generated helpers; production parser code SHALL call generated normalizers instead of hand-coded special cases.

#### Scenario: Suite manifest dependency normalization is generated

- **WHEN** suite manifest documents contain uppercase dependency states
- **THEN** the parser calls the generated normalizer before validation and accepts the same inputs as before without local lowercase-loop helpers

#### Scenario: Recorder manifest context uses declared profile

- **WHEN** suite manifest parses a recorder section with empty `session_root`
- **THEN** the generated manifest profile allows the documented empty value while the recorder daemon full profile still enforces `minLength`

#### Scenario: Removal of hand-coded special cases is gated

- **WHEN** the enforcement gate scans owner parser sources
- **THEN** legacy ad-hoc normalization/allow-empty implementations or missing generated normalizer calls fail naming file and schema

#### Scenario: Normalizer and profile behavior is parity-tested

- **WHEN** conformance/parity tests run normalization and allow-empty fixtures for their schemas
- **THEN** generated normalizers and profile validators match the expected accept/reject/path/keyword in both Python and C++ checks

### Requirement: Partial field coverage, gates and records bind enforcement

Field coverage SHALL add `parser-partial` paths/probes for all config schemas;
enforcement, profile-contract and paired shared-runtime checks SHALL run in
quality gates/CTest/traceability; capability `quality/json-schema-enforcement`
SHALL bind all 23 scenarios; ADR 0111, ADR 0123, ADR 0126, docs, rule
8.7/AGENTS and generated facts/amendments SHALL record the change.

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

- **WHEN** ADR 0111, ADR 0123, ADR 0126, `docs/agents/json-schema-enforcement.md`, production-validation/conformance/schemas and platform-contracts docs, rule 8.7, AGENTS, architecture docs and CHANGELOG are inspected
- **THEN** profile contract versioning, paired generated declaration/compiled-unit delegation, generated validators/normalizers, manifest v3 source paths, diagnostics mapping, coverage rules and review checklist are documented and linked

#### Scenario: Canonical verification passes sequentially

- **WHEN** quality gates, targeted schema/enforcement tests, CI tier, both coverage tiers and the eight-cell matrix run sequentially with `-j 64`
- **THEN** all cells pass with zero failures and only existing named skips, and profiles/generated outputs/coverage/facts stay current
