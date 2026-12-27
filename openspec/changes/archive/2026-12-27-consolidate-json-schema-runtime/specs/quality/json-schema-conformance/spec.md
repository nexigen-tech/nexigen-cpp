# Spec Delta

## MODIFIED Requirements

### Requirement: One shared validation engine drives Python and C++ checks

The Python schema gate and C++ validators SHALL use shared descriptor tables,
one Python subset engine and one hand-written compiled C++ runtime
(`nexigen::core::detail::json_schema` in existing `nexigen/core/json_field.hpp`,
defined in `src/core/json_field.cpp`) covering types, required,
additionalProperties, enum/const, unions, local `$ref`, bounds, lengths,
patterns and arrays; generated headers SHALL carry only tables/wrappers with
identical decisions and paths.

#### Scenario: Python gate validates examples through shared engine

- **WHEN** `check_json_schema_compatibility.py` validates registered schemas and golden examples
- **THEN** it imports the shared engine instead of a duplicate local validator and reports the same schema/example results

#### Scenario: C++ validator accepts and rejects parity fixtures

- **WHEN** `nexigen_json_schema_conformance_tests` validate the shared parity fixture corpus through generated owner wrappers backed by the shared core runtime
- **THEN** every valid fixture is accepted and every invalid fixture is rejected at the same JSON path and keyword as the Python engine

#### Scenario: Nested references and unions match across engines

- **WHEN** fixtures exercise `$defs`/`$ref`, `oneOf`, `anyOf`, `allOf`, `const`, enums and `additionalProperties`
- **THEN** both engines report identical success/failure and deterministic error paths

#### Scenario: Descriptor and schema drift is detected

- **WHEN** a generated descriptor omits or alters a property/required/enum/bound compared with its schema file
- **THEN** the drift gate and conformance test fail naming schema, field and descriptor source

#### Scenario: Invalid schema metadata fails closed

- **WHEN** a fixture schema has invalid draft, `$id`, root type, local-ref target or unknown keyword
- **THEN** the shared engine rejects it with schema file and path context

### Requirement: Gates, traceability and docs enforce the schema-first workflow

The generator drift gate and conformance CTest targets SHALL run in quality
gates, CTest and traceability; capability `quality/json-schema-conformance`
SHALL bind all 24 scenarios; ADR 0109, ADR 0123, documentation, rule
8.7/AGENTS and generated facts/amendments SHALL record the shared-runtime
schema-first workflow.

#### Scenario: Drift gate is registered in runner and CTest

- **WHEN** the quality-gate runner and both Python branches of `tests/CMakeLists.txt` are inspected
- **THEN** `check_json_contract_generated` is registered, and `nexigen_json_contract_generated_gate` plus `nexigen_json_contract_generated_gate_selftest` handle skip-return-77

#### Scenario: Conformance CTests cover COM and COM-free builds

- **WHEN** tests are configured with COM enabled and disabled
- **THEN** the applicable config conformance target builds and runs, and the observe conformance target builds when observe is enabled, all without adding production schema dependencies

#### Scenario: Traceability and scenario map bind conformance

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check` and `check_ratchet.py` run
- **THEN** `quality/json-schema-conformance` is bound to existing tests with risk floor 100.0, all capabilities meet floors and scenario-map floors are updated

#### Scenario: ADR and docs record the schema-first workflow

- **WHEN** ADR 0109, ADR 0123, `docs/agents/json-schema-conformance.md`, `docs/agents/json-schemas.md`, rule 8.7, AGENTS, architecture docs and CHANGELOG are inspected
- **THEN** generator/descriptor layout, the single shared C++ runtime, conformance authoring steps, migration procedure, parity rules and review checklist are documented and linked
