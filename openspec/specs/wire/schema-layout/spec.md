# wire/schema-layout Specification

## Purpose

Defines the POD schema-layout vocabulary in the rank-1 `wire` module, its preserved
descriptor contract, consumer dependency direction and documentation/registry parity.

## Requirements

### Requirement: Schema-layout vocabulary lives in wire::schema

The POD schema-layout vocabulary (`FieldDescriptor`, `layout_traits`, `element_size`,
`element_count`, `fields_to_json`, `NEXIGEN_SCHEMA_FIELD`, `NEXIGEN_SCHEMA_BLOB`) SHALL live
in `include/nexigen/wire/schema/schema_layout.hpp` in namespace `nexigen::wire::schema`,
owned by the rank-1 `nexigen_wire` target. `include/nexigen/recorder/schema_layout.hpp` SHALL
be removed without a shim.

#### Scenario: The header and namespace resolve at the new path

- **WHEN** a translation unit includes `<nexigen/wire/schema/schema_layout.hpp>` and uses `nexigen::wire::schema::FieldDescriptor` with both macros
- **THEN** it compiles, while no `include/nexigen/recorder/schema_layout.hpp` exists in the source or installed tree

#### Scenario: Wire remains core-only

- **WHEN** the `nexigen_wire` links and its header closure are inspected
- **THEN** its only nexigen dependency is `nexigen_core`, every wire header includes only `core`/`wire` headers, and the layering and link-graph checks pass with no baseline row

### Requirement: Layout descriptor contract is preserved

The move SHALL NOT change `FieldDescriptor`'s field order, types or aggregate layout,
`layout_traits` coverage (scalar, built-in array, `std::array`), `element_size`/`element_count`,
the exact JSON text from `fields_to_json`, or the values computed by both macros. Payload
struct sizes/offsets and producer-announced descriptor strings SHALL remain byte-for-byte
identical.

#### Scenario: Wire schema test pins the descriptor values

- **WHEN** `tests/wire/schema/schema_layout_test.cpp` builds descriptors for scalar, built-in array and blob fields through the macros
- **THEN** every field's offset, element size, count and stride and the full `fields_to_json` string equal the pre-move expected values

#### Scenario: Consumer descriptor JSON is unchanged

- **WHEN** `can_message_batch_schema()`, `can_channel_status_schema()`, `sync_payload_schema()` and `recorder::builtin_schemas()` are called
- **THEN** descriptor names, encodings, field names/offsets/counts and JSON text equal the pre-move values

### Requirement: Consumers depend on wire, not recorder

`src/recorder/builtin_schemas.cpp` and the public schema headers of `hw` and `synchro` SHALL
include `<nexigen/wire/schema/schema_layout.hpp>` and use `nexigen::wire::schema`.
`nexigen_recorder` SHALL link `nexigen_wire`; `nexigen_hw_can_com` SHALL drop its
`nexigen_recorder` link; `nexigen_synchro` SHALL replace `nexigen_recorder` with a public
`nexigen_wire` link.

#### Scenario: Include graph drops the recorder edges

- **WHEN** direct module include edges are computed from headers under `include/nexigen/`
- **THEN** `hw -> recorder` and `synchro -> recorder` are absent, `synchro -> wire` is present alongside existing `hw -> wire`, and the total direct module edges drop from 70 to 69

#### Scenario: Link graph agrees with the new includes

- **WHEN** `cmake/check_link_graph.py` runs
- **THEN** `nexigen_recorder` links `nexigen_wire`, `nexigen_synchro` links `nexigen_wire`, `nexigen_hw_can_com` no longer links `nexigen_recorder`, and the check reports zero violations and zero baseline rows

#### Scenario: Recorder built-in schemas still build and match

- **WHEN** `nexigen_recorder_tests` runs
- **THEN** all built-in schema descriptors are produced with the same names, CRC-32C and field layouts as before the move

### Requirement: Schema-layout header stays parser-free and standalone

The moved header SHALL include only standard-library headers, SHALL NOT include `com`,
`recorder`, another project module or `nlohmann/json.hpp`, and SHALL compile standalone under
the project warning flags. It SHALL be listed in `cmake/json-free-headers.txt` so
`check_json_free.py` enforces the parser-free closure.

#### Scenario: Header compiles standalone

- **WHEN** the header is compiled as the only project include of a translation unit under `-std=c++23 -Wall -Wextra -Werror -fno-exceptions -fno-rtti`
- **THEN** compilation succeeds and the macros expand to `nexigen::wire::schema` descriptors

#### Scenario: JSON-free gate covers the moved header

- **WHEN** `cmake/check_json_free.py` runs with `wire/schema/schema_layout.hpp` in `cmake/json-free-headers.txt`
- **THEN** the gate passes and the header's preprocessed closure reaches no `nlohmann/json.hpp` parser

### Requirement: Docs and registries record the move

Module metadata, the architecture diagram, facts blocks, traceability, ADR 0043, TODO/issue
state and CHANGELOG SHALL record the move. `check_architecture_docs.py`,
`check_traceability.py`, `check_json_free.py`, `check_link_graph.py`, `check_layering.py` and
`openspec validate` SHALL pass with the updated counts and zero new baseline rows.

#### Scenario: Architecture docs match the new module counts and graph

- **WHEN** `python3 cmake/check_architecture_docs.py --root .` runs
- **THEN** `wire` declares 11 headers, `recorder` declares 22, the mermaid map has no `HW --> REC` or `SYN --> REC` arrow, has `SYN --> WIRE`, and the facts regions and diagram pass

#### Scenario: Traceability binds the moved capability

- **WHEN** `python3 cmake/check_traceability.py` runs
- **THEN** `wire/schema-layout` has a row naming existing gate tests and the run exits zero

#### Scenario: Decision and backlog records stay consistent

- **WHEN** ADR 0043, `TODO.md`, the follow-up issue and `CHANGELOG.md` are inspected and `openspec validate wire-schema --strict` runs
- **THEN** the move, its consequences and the preserved contract are recorded and validation passes
