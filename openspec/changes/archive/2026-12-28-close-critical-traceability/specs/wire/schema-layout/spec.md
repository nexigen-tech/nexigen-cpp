# Spec Delta

## MODIFIED Requirements

### Requirement: Consumers depend on wire, not recorder

`src/recorder/builtin_schemas.cpp` and the public schema headers of `hw` and `synchro` SHALL
include `<nexigen/wire/schema/schema_layout.hpp>` and use `nexigen::wire::schema`.
`nexigen_recorder` SHALL link `nexigen_wire`; `nexigen_hw_can_com` SHALL drop its
`nexigen_recorder` link; `nexigen_synchro` SHALL replace `nexigen_recorder` with a public
`nexigen_wire` link.

#### Scenario: Include graph drops the recorder edges

- **WHEN** direct module include edges are computed from headers under `include/nexigen/`
- **THEN** `hw -> recorder` and `synchro -> recorder` are absent, `synchro -> wire` is present alongside existing `hw -> wire`

#### Scenario: Link graph agrees with the new includes

- **WHEN** `cmake/check_link_graph.py` runs
- **THEN** `nexigen_recorder` links `nexigen_wire`, `nexigen_synchro` links `nexigen_wire`, `nexigen_hw_can_com` no longer links `nexigen_recorder`, and the check reports zero violations and zero baseline rows

#### Scenario: Recorder built-in schemas still build and match

- **WHEN** `nexigen_recorder_tests` runs
- **THEN** all built-in schema descriptors are produced with the same names, CRC-32C and field layouts as before the move

### Requirement: Docs and registries record the move

Module metadata, the architecture diagram, facts blocks, traceability, ADR 0043, TODO/issue
state and CHANGELOG SHALL record the move. `check_architecture_docs.py`,
`check_traceability.py`, `check_json_free.py`, `check_link_graph.py`, `check_layering.py` and
`openspec validate` SHALL pass with the updated counts and zero new baseline rows.

#### Scenario: Architecture docs match the new module counts and graph

- **WHEN** `python3 cmake/check_architecture_docs.py --root .` runs
- **THEN** `wire` declares 10 headers, `recorder` declares 24, the mermaid map has no `HW --> REC` or `SYN --> REC` arrow, has `SYN --> WIRE`, and the facts regions and diagram pass

#### Scenario: Traceability binds the moved capability

- **WHEN** `python3 cmake/check_traceability.py` runs
- **THEN** `wire/schema-layout` has a row naming existing gate tests and the run exits zero

#### Scenario: Decision and backlog records stay consistent

- **WHEN** ADR 0043, `TODO.md`, the follow-up issue and `CHANGELOG.md` are inspected and `openspec validate wire-schema --strict` runs
- **THEN** the move, its consequences and the preserved contract are recorded and validation passes
