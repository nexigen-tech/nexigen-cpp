# Spec Delta

## MODIFIED Requirements

### Requirement: One shared validation engine drives Python and C++ checks

The Python schema gate and C++ validators SHALL use shared descriptor tables,
one Python subset engine and one hand-written compiled C++ runtime
(`nexigen::core::json_schema` in `nexigen/core/json_field.hpp`,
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
