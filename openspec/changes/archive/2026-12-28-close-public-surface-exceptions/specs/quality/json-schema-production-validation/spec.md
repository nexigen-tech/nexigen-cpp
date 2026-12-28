# Spec Delta

## MODIFIED Requirements

### Requirement: Production JSON validators are generated from registered schemas

A deterministic generator SHALL emit paired private owner-local C++ outputs
for every registered config schema: declaration-only headers and compiled
units with descriptor tables, shared-runtime aliases and thin wrappers calling
the single `nexigen::core::json_schema` runtime declared in existing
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
