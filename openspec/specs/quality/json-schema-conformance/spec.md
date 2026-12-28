# quality/json-schema-conformance Specification

## Purpose

Keep the registered external JSON schemas executable and fresh by generating
build-tree-only C++ contract descriptors and an inventory manifest from
`quality/json-schemas.tsv`, sharing one validation engine between Python and
C++, and binding real production emitters and parsers to the schemas through
test-only conformance probes, parity fixtures and drift gates without adding a
runtime schema dependency.

## Requirements

### Requirement: C++ contract descriptors are generated from registered schemas

A build-free generator SHALL read `quality/json-schemas.tsv` and every registered schema under `schemas/` and emit deterministic build-tree-only C++ descriptors under `tools/json-contracts/include/nexigen/tools/contracts/` plus a generated inventory manifest; drift-check mode SHALL fail stale generated files and no production module SHALL include or install them.

#### Scenario: Generator emits descriptors for every schema

- **WHEN** `generate_json_schema_contracts.py` runs in write mode on the repository
- **THEN** it emits descriptors and an inventory manifest covering every registered schema id/version with properties, types, required, enums, bounds and local references

#### Scenario: Generated output is deterministic

- **WHEN** the generator runs twice on the same inputs
- **THEN** the generated header and manifest are byte-identical and contain no timestamps or host paths

#### Scenario: Drift check fails stale generated files

- **WHEN** a schema or catalog row changes without regenerating descriptors, or a generated file is edited by hand
- **THEN** `check_json_contract_generated.py` exits non-zero naming the schema and stale generated file

#### Scenario: Generated descriptors stay tool-test-only

- **WHEN** layering, public-surface, install-surface and header gates run
- **THEN** no `include/nexigen/` or installed header is added, no module rank row appears, and production modules do not include `nexigen/tools/contracts/`

#### Scenario: Unsupported keyword or malformed schema fails generation

- **WHEN** a registered schema uses an unsupported keyword, non-local `$ref` or mismatched `x-nexigen-schema`
- **THEN** the generator exits non-zero naming schema, file and keyword without rewriting outputs

### Requirement: One shared validation engine drives Python and C++ checks

The Python schema gate and C++ validators SHALL use shared descriptor tables,
one Python subset engine and one hand-written compiled C++ runtime
(`nexigen::core::detail::json_schema` in `nexigen/core/json_field.hpp`,
defined in `src/core/json_field.cpp`) covering types, required,
additionalProperties, enum/const, unions, local `$ref`, bounds, lengths,
patterns and arrays; generated headers declare wrappers and compiled owner
units carry tables/definitions for identical decisions and paths.

#### Scenario: Python gate validates examples through shared engine

- **WHEN** `check_json_schema_compatibility.py` validates registered schemas and golden examples
- **THEN** it imports the shared engine instead of a duplicate local validator and reports the same schema/example results

#### Scenario: C++ validator accepts and rejects parity fixtures

- **WHEN** `nexigen_json_schema_conformance_tests` validate the shared parity fixture corpus through generated owner wrappers defined in compiled units and backed by the shared core runtime
- **THEN** every valid fixture is accepted and every invalid fixture is rejected at the same JSON path and keyword as the Python engine

#### Scenario: Nested references and unions match across engines

- **WHEN** fixtures exercise `$defs`/`$ref`, `oneOf`, `anyOf`, `allOf`, `const`, enums and `additionalProperties`
- **THEN** both engines report identical success/failure and deterministic error paths

#### Scenario: Descriptor and schema drift is detected

- **WHEN** a generated descriptor omits or alters a property/required/enum/bound compared with its schema file
- **THEN** the drift gate and conformance test fail naming schema, field and descriptor source in the owner header/unit pair

#### Scenario: Invalid schema metadata fails closed

- **WHEN** a fixture schema has invalid draft, `$id`, root type, local-ref target or unknown keyword
- **THEN** the shared engine rejects it with schema file and path context

### Requirement: Conformance tests bind production emitters and parsers to schemas

Test-only conformance targets SHALL call real C++ emitters and parsers for registered contracts, validate actual emitted JSON through generated descriptors, and verify strict/lenient parser behavior matches schema strictness without adding any schema dependency to production code.

#### Scenario: Observe emitters produce schema-valid JSON

- **WHEN** observe conformance tests emit health/overview/error envelopes, all eight SSE event payloads, HostSnapshot JSON and UI preference profiles
- **THEN** every emitted document validates against its generated descriptors

#### Scenario: Strict parsers accept valid and reject invalid examples

- **WHEN** strict parsers for ObserveConfig and MetricsBridgeConfig load valid and invalid home examples
- **THEN** valid documents are accepted and invalid documents fail consistently with schema errors

#### Scenario: Lenient parsers keep unknown fields

- **WHEN** suite manifest and lenient settings parsers receive documents with extra fields allowed by their `additionalProperties: true` schemas
- **THEN** parsing succeeds as before and conformance reports no schema drift

#### Scenario: Config emitters match schemas

- **WHEN** conformance tests emit suite manifest, logging/metrics/tracing/chrono/supervision/application settings, recorder/`recd.json` and probe config documents
- **THEN** each emitted document validates against its registered schema and preserves current field names and values

#### Scenario: Conformance failure names emitter and path

- **WHEN** an emitter emits a missing required field, wrong type or unknown strict field
- **THEN** the conformance test fails naming schema id, source emitter/fixture and JSON path

### Requirement: Remaining external schemas and legacy contract row are migrated

The catalog SHALL add `chrono-config`, `supervision-config`, `application-config` and `probe-config` schemas with examples and conformance probes, and the `metrics-bridge-config` platform-contract row SHALL move to schema-file source at version 2 with ADR 0109 while preserving payload compatibility.

#### Scenario: Four remaining config schemas are registered

- **WHEN** the catalog and schema files are inspected
- **THEN** `chrono-config`, `supervision-config`, `application-config` and `probe-config` exist at version 1 with valid examples, accepted ADR wording and conformance probes

#### Scenario: Generated instance config documents match new schemas

- **WHEN** exec/application emitters write `chrono.json`, `supervision.json` and `application.json`
- **THEN** each emitted document validates against its new schema without changing current keys/defaults

#### Scenario: Probe config schema matches strict parser

- **WHEN** probe config tests load valid and hostile probe JSON documents
- **THEN** valid examples validate and strict/unknown-field behavior matches the probe parser and schema

#### Scenario: Metrics-bridge contract row migrates to schema source

- **WHEN** `quality/platform-contracts.tsv` and `schemas/config/metrics-bridge-config.schema.json` are inspected
- **THEN** the row points to the schema file with version 2, marker `"x-nexigen-schema": "metrics-bridge-config@2"` and ADR 0109, and the schema payload remains v1-compatible

#### Scenario: No remaining migration candidates or payload drift

- **WHEN** `check_json_schema_compatibility.py --root . --report` and conformance tests run
- **THEN** `migration_candidates=0`, all schemas are covered by generated descriptors, and no existing document payload changes

### Requirement: Gates, traceability and docs enforce the schema-first workflow

The generator drift gate and conformance CTest targets SHALL run in quality
gates, CTest and traceability; capability `quality/json-schema-conformance`
SHALL bind all 24 scenarios; ADR 0109, ADR 0123, ADR 0126, documentation, rule
8.7/AGENTS and generated facts/amendments SHALL record the shared-runtime
schema-first workflow with paired generated outputs.

#### Scenario: Drift gate is registered in runner and CTest

- **WHEN** the quality-gate runner and both Python branches of `tests/CMakeLists.txt` are inspected
- **THEN** `check_json_contract_generated` is registered, and `nexigen_json_contract_generated_gate` plus `nexigen_json_contract_generated_gate_selftest` handle skip-return-77

#### Scenario: Conformance CTests cover COM and COM-free builds

- **WHEN** tests are configured with COM enabled and disabled
- **THEN** the applicable config conformance target builds and runs, COM-free builds compile the COM generated unit directly, observe/probe generated units resolve in tools-off and tools-on builds, and all run without adding production schema dependencies or new tool targets

#### Scenario: Traceability and scenario map bind conformance

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/json-schema-conformance` is bound to existing tests with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR and docs record the schema-first workflow

- **WHEN** ADR 0109, ADR 0123, ADR 0126, `docs/agents/json-schema-conformance.md`, `docs/agents/json-schemas.md`, rule 8.7, AGENTS, architecture docs and CHANGELOG are inspected
- **THEN** generator/descriptor layout, paired declaration-header/compiled-unit production outputs, the single shared C++ runtime, manifest v3, conformance authoring steps, migration procedure, parity rules and review checklist are documented and linked
