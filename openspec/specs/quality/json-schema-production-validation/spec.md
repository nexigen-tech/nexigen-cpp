# quality/json-schema-production-validation Specification

## Purpose

Validate inbound production JSON against the registered config schemas through
private owner-generated C++ validators, enforce complete emitter/parser field
coverage across all registered schemas, and keep acceptance, diagnostics,
public surface and hot paths unchanged.

## Requirements

### Requirement: Production JSON validators are generated from registered schemas

A deterministic generator SHALL emit paired private owner-local C++ outputs
for every registered config schema: declaration-only headers and compiled
units with descriptor tables, shared-runtime aliases and thin wrappers calling
the single `nexigen::core::detail::json_schema` runtime declared in existing
`nexigen/core/json_field.hpp` and compiled in `src/core/json_field.cpp`, with
drift checks and owner-only inclusion.

#### Scenario: Generator emits private production validators per owner

- **WHEN** `generate_json_schema_contracts.py` runs in write mode
- **THEN** it emits test-support descriptors plus ten private owner header/unit pairs covering all 24 config schemas in `quality/json-schemas.tsv`, each pair declaring validators/normalizers in the header and owning descriptor tables/definitions in the compiled unit with no inline validation engine

#### Scenario: Production generated output is deterministic

- **WHEN** the generator runs twice on the same schemas and catalog
- **THEN** all test-support outputs, production headers, compiled units and manifests are byte-identical with no timestamps, paths or host data, and production pairs contain only declarations plus compiled tables/wrappers/aliases around the shared runtime

#### Scenario: Drift check covers production headers

- **WHEN** a schema changes without regenerating a production pair, or a generated header/unit is edited by hand or has its engine reintroduced
- **THEN** `check_json_contract_generated.py` exits non-zero naming schema, owner, stale production `.hpp`/`.cpp` file or offending table/declaration/engine content

#### Scenario: Generated validators stay private and layering-clean

- **WHEN** public-surface, layering, header-size/closure and CMake target checks run
- **THEN** no `include/nexigen/` or installed header is added, public headers stay 500 (553 total, 53 detail), `source_cpp` is 283 (the shared core runtime plus eight owner compiled units), modules stay 19 and CLI 23, no new target/edge appears, generated headers are included only by owner parser/test `.cpp`, and each generated unit compiles in its owner target

#### Scenario: Invalid schema fails generation without partial writes

- **WHEN** a schema uses an unsupported keyword, non-local `$ref`, malformed metadata or mismatched `x-nexigen-schema`
- **THEN** the generator exits non-zero naming schema, file and keyword without modifying any test-support or production header, compiled unit or manifest output

### Requirement: Production inbound JSON parsers enforce generated schema validation

Production parsers for registered config documents SHALL validate raw JSON through their owner's generated descriptor/validator before semantic projection and existing cross-field validation, preserving acceptance/rejection decisions, diagnostics, defaults, `-fno-exceptions`/`JSON_NOEXCEPTION=1` and lenient unknown-key behavior.

#### Scenario: Strict observe and probe configs validate before projection

- **WHEN** `ObserveConfig::from_json_strict` or probe JSON config loads a document
- **THEN** generated schema validation runs first and rejects wrong type, missing required, unknown strict key, enum or bounds violation with the existing failure behavior

#### Scenario: Exec suite manifest and bridge config keep leniency semantics

- **WHEN** suite manifest or `metrics_bridge` JSON is parsed
- **THEN** generated validation enforces schema types/bounds/required fields while unknown keys allowed by `additionalProperties: true` remain accepted and existing semantic checks run after projection

#### Scenario: Instance config loaders validate generated schemas

- **WHEN** logging, metrics, tracing, chrono, supervision or application settings JSON is loaded
- **THEN** each loader validates the raw document against its owner's generated validator before constructing settings values

#### Scenario: Recorder config validation is integrated

- **WHEN** `recd.json`/`RecorderConfig` JSON is parsed
- **THEN** generated recorder schema validation runs before existing field projection and validation

#### Scenario: Existing parser behavior is preserved

- **WHEN** the complete existing config/parser test suites, golden diagnostics and compatibility corpus run
- **THEN** every previously accepted document remains accepted, previously rejected documents remain rejected, and no public API or diagnostic contract changes

### Requirement: Every schema property has an outbound and inbound coverage probe

A field-coverage manifest SHALL map every property path of every registered schema to emitter and/or parser probe ids; conformance tests SHALL prove that covered paths are actually emitted or parsed in valid/invalid fixtures, and the coverage gate SHALL reject uncovered, stale or unknown paths and probes.

#### Scenario: Coverage manifest maps all schema properties

- **WHEN** the coverage gate scans all 15 registered schemas
- **THEN** every property path appears exactly once with at least one registered emitter or parser probe id and expected direction

#### Scenario: Emitter probes cover every outbound property

- **WHEN** conformance emitter adapters run on full fixtures for observe HTTP/SSE/snapshot/UI and config documents
- **THEN** every optional and required property path marked emitter-covered appears in at least one emitted document that validates against the schema

#### Scenario: Parser probes cover strict and lenient properties

- **WHEN** conformance parser adapters validate valid and invalid documents
- **THEN** every property path marked parser-covered is exercised at least once in accepted/rejected examples consistent with schema strictness

#### Scenario: New uncovered schema property fails

- **WHEN** a registered schema adds or renames a property without a coverage manifest row and matching probe
- **THEN** `check_json_schema_field_coverage.py` and its fixture tests exit non-zero naming schema, path and missing probe

#### Scenario: Stale coverage rows and unknown probe ids fail

- **WHEN** the coverage manifest names a path absent from the schema or a probe id absent from conformance tests/registry
- **THEN** the gate exits non-zero naming the row or probe id

### Requirement: Runtime validation adds no public surface or hot-path dependency

Generated production validation SHALL compile owner descriptor tables and
out-of-line wrappers in private owner-local generated units and link the
single non-generated runtime in `nexigen_core` declared by existing
`nexigen/core/json_field.hpp` and defined in `src/core/json_field.cpp`, with
bounded non-throwing checks, no runtime schema parsing or Python/CMake runtime
dependency and no effect on real-time hot paths, public API, install surface
or module layering.

#### Scenario: No public headers or install artifacts change

- **WHEN** public-surface, install-surface, build-budget and header gates run
- **THEN** public headers stay 500, detail 53, total 553, `source_cpp` is 283, CLI tools stay 23, modules stay 19, no new public header/target/edge is added, generated headers/units stay private and no generated file is installed

#### Scenario: Validators are bounded and non-throwing

- **WHEN** generated production wrappers compiled in owner units and the shared core runtime run on hostile JSON inputs under `-fno-exceptions`/`JSON_NOEXCEPTION=1`
- **THEN** they return a bounded path/keyword error without throwing, allocating schema objects or reading external files

#### Scenario: Hot paths and runtime binaries are unchanged

- **WHEN** latency, allocation-trap, rpath/install and link-graph checks run
- **THEN** no validation code enters real-time hot paths, production targets link no Python/schema-file runtime beyond the existing `nexigen_core` archive and their own generated unit object, and existing target dependencies stay downward-only

#### Scenario: COM-free and tools-off configurations stay valid

- **WHEN** the project configures/builds with COM and tools disabled
- **THEN** the shared core runtime is built once into `nexigen_core`, generated owner units compile only in enabled owner targets, conformance tests compile the COM generated unit directly in COM-free builds and resolve observe/probe generated units without adding tool targets, and no cross-module generated include or new target is introduced

### Requirement: Gates, traceability and documentation enforce production schema-first workflow

The generator drift gate, paired-surface guard and field-coverage gate SHALL
be integrated into quality gates, CTest and traceability; capability
`quality/json-schema-production-validation` SHALL bind all 24 scenarios; ADR
0110, ADR 0123, ADR 0126, docs, rule 8.7/AGENTS and generated facts/amendments
SHALL describe the paired compiled-unit production validation workflow.

#### Scenario: Drift gate validates production generated outputs

- **WHEN** `check_json_contract_generated.py --root . --report` runs
- **THEN** it checks test-support outputs plus production headers, compiled units and manifest v3, reports per-owner validator counts, header/source paths, the shared runtime, zero engine copies and header/unit line volumes, and fails stale/invalid output

#### Scenario: Field coverage gate runs in quality gates and CTest

- **WHEN** the quality-gate runner and both Python branches of `tests/CMakeLists.txt` are inspected
- **THEN** `check_json_schema_field_coverage` is registered, and `nexigen_json_schema_field_coverage_gate` plus `nexigen_json_schema_field_coverage_gate_selftest` handle skip-return-77 behavior

#### Scenario: Traceability and scenario map bind production validation

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/json-schema-production-validation` is bound to existing/new tests with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR and docs record production schema-first workflow

- **WHEN** ADR 0110, ADR 0123, ADR 0126, `docs/agents/json-schema-production-validation.md`, `docs/agents/json-schema-conformance.md`, `docs/agents/json-schemas.md`, rule 8.7, AGENTS, architecture docs and CHANGELOG are inspected
- **THEN** the paired declaration/compiled-unit layout, generated-production rules, parser integration, field-coverage manifest/probes, regeneration/compatibility workflow and review checklist are documented

#### Scenario: Canonical verification passes sequentially

- **WHEN** quality gates, targeted schema/conformance tests, CI tier, both coverage tiers and the eight-cell matrix run sequentially with `-j 64`
- **THEN** all cells pass with zero failures and only existing named skips, and generated descriptors/units/coverage/facts stay current
