# wire/can-vocabulary Specification

## Purpose
Defines the `wire` module: the lowest-level home of plain wire-format vocabulary shared by
a protocol module and its transport adapters, starting with the CAN frame, batch and channel
status values. It records the module rank, the dependency direction, and the identity and
layout guarantees the move preserves.

## Requirements

### Requirement: CAN wire vocabulary lives in the wire module

The CAN wire values SHALL live in `include/nexigen/wire/can/` in namespace
`nexigen::wire::can`, in the `wire` module ranked 1. The `wire` target SHALL depend on
`core` only; every protocol, adapter and tool that uses the values SHALL rank above or sit
outside the table.

#### Scenario: The wire module depends only on core

- **WHEN** the declared links of the `nexigen_wire` target are listed
- **THEN** its only nexigen dependency is `nexigen_core`

#### Scenario: Every consumer ranks above wire

- **WHEN** the rank table is read for the modules that include a `wire/can` header
- **THEN** `wire` is at rank 1, `canopen` is at rank 4, every consumer module ranks above `wire`, and the layering gate passes

#### Scenario: Canopen no longer depends on hw

- **WHEN** `include/nexigen/canopen/` and `src/canopen/` are searched for `nexigen/hw/` includes and the primary target links are read
- **THEN** no `hw` include is found and the primary target links `nexigen_wire`, not `nexigen_hw_can`

### Requirement: Only plain wire values live in wire

A header under `include/nexigen/wire/` SHALL include only headers of `core` and `wire`. It
SHALL NOT include `com`, `chrono`, `app`, `recorder`, `hw` or `logging`/`metrics`; the
rank-1 row makes any such include a layering violation.

#### Scenario: A wire header including a transport header fails

- **WHEN** a header under `include/nexigen/wire/can/` includes `nexigen/com/pubsub/node.hpp`
- **THEN** the layering check exits non-zero naming `wire -> com`

#### Scenario: Wire carries the ten CAN vocabulary headers

- **WHEN** the headers under `include/nexigen/wire/can/` are listed
- **THEN** they are exactly the nine vocabulary headers — message, batch, kind, origin, error-flag, frame-flag, timestamp-source, channel-state and channel-status — with event-code constants in `can_message.hpp`, and no driver or config header is present

### Requirement: Binary layout and wire identity are preserved

The move SHALL NOT change the binary layout or the transport identity of any moved type.
`CanMessage` SHALL keep `alignas(8)`, its field order, offsets and size; `CanMessageBatch`
and `CanChannelStatus` SHALL keep their `IOX2_TYPE_NAME` strings as the historical
`"nexigen.hw.can.<Type>"` values and the schema descriptors built from them.

#### Scenario: Golden layout test pins CanMessage

- **WHEN** the golden test compiles and runs after the move
- **THEN** `sizeof`, `alignof` and every field offset of `CanMessage` equal the values recorded before the move

#### Scenario: A layout change fails the golden test

- **WHEN** a field is added, reordered or a padding change alters `sizeof(CanMessage)`
- **THEN** the golden test fails to compile or fails its assertion

#### Scenario: Wire identity names are unchanged

- **WHEN** the schema descriptor of `CanMessageBatch` and `CanChannelStatus` is built
- **THEN** its name is `nexigen.hw.can.CanMessageBatch` and `nexigen.hw.can.CanChannelStatus` respectively

### Requirement: Formatting and JSON contracts move with their types

Every moved enum SHALL keep `to_string`, `from_string`, `to_json`, `from_json` and
`std::formatter`; every moved struct SHALL keep its `to_string`, `to_json`, `from_json` and
`std::formatter`; ADL SHALL find the JSON pair in the new namespace. `to_string` and the
enum helpers stay usable without including `nlohmann/json.hpp`.

#### Scenario: Enum helpers resolve in the new namespace

- **WHEN** a translation unit using `nexigen::wire::can::CanMessageKind` calls `to_string`, `from_string`, `std::format` and `to_json`/`from_json`
- **THEN** all four compile and round-trip without ambiguity

#### Scenario: Struct JSON and formatter still work

- **WHEN** `CanMessage`, `CanMessageBatch` and `CanChannelStatus` values are serialised with `to_json`, parsed with `from_json` under `-fno-exceptions`, and formatted with `std::format`
- **THEN** the output equals the pre-move output for the same values

#### Scenario: Wire headers stay JSON-free

- **WHEN** a wire header is included standalone in a translation unit that includes no other project header
- **THEN** the preprocessed includes contain no `nlohmann/json.hpp` and the JSON definitions come from the compiled unit

### Requirement: Non-template wire bodies are compiled

A non-template operation of a wire type SHALL be declared in its header and defined in a
compiled unit under `src/wire/can/`, and the header SHALL compile standalone. Template
bodies MAY stay in the header.

#### Scenario: Compiled units are under wire

- **WHEN** `src/wire/can/` is listed
- **THEN** it contains the compiled units for `can_message`, `can_message_batch`, `can_error_flags`, `can_frame_flags`, `can_channel_status` and the vocabulary JSON definitions

#### Scenario: A moved header compiles standalone

- **WHEN** each of the nine `wire/can/*.hpp` headers is compiled on its own
- **THEN** compilation succeeds and the definitions resolve through `nexigen_wire`

### Requirement: Docs and registries declare the wire module

The rank table, link targets, architecture documents, diagram, glossary and ADR SHALL name
`wire` with rank 1 and `canopen` with rank 4, and the documentation parity gate SHALL pass
with the new module row.

#### Scenario: Architecture documentation matches the rank table

- **WHEN** `cmake/check_architecture_docs.py` runs after the change
- **THEN** `wire` appears once in each of the three architecture documents with rank R1 and in the rank-1 mermaid subgraph, and `canopen` appears with rank R4

#### Scenario: Link graph agrees with includes

- **WHEN** `cmake/check_link_graph.py` runs after the move
- **THEN** every target including a `wire` header reaches `nexigen_wire` through a propagating link and no target links `wire` upward
