# Spec Delta

## MODIFIED Requirements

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
