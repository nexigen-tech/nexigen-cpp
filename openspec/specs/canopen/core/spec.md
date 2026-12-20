# canopen/core Specification

## Purpose
Defines the transport-independent CANopen primitives shared by the viewer and the future node stack: CiA 306 dictionaries, bit-exact PDO unpacking, SDO frame decoding and segmented assembly, COB-ID routing, and canonical vocabulary.

## Requirements

### Requirement: EDS and DCF files produce immutable dictionaries

The core SHALL parse CiA 306 `*.eds`/`*.dcf` content into an immutable dictionary of object entries, PDO mappings, and COB-ID overrides. It SHALL enforce bounded file, line, name, and object limits and SHALL report malformed input as a diagnostic without aborting the process.

#### Scenario: Valid dictionary is parsed

- **WHEN** a valid EDS with variables and PDO mapping objects is parsed
- **THEN** the dictionary exposes the object entries, PDO mappings, and COB-ID overrides, and records the source size and content hash

#### Scenario: Malformed line is diagnosed

- **WHEN** one EDS line cannot be parsed
- **THEN** the result carries the line number and a reason, and the parser does not crash

#### Scenario: Limits are enforced

- **WHEN** the input exceeds the configured file, line, name, or object limit
- **THEN** the load is rejected with a diagnostic and no partial dictionary is returned

#### Scenario: One dictionary is shared

- **WHEN** two consumers load the same EDS content
- **THEN** they can share one immutable dictionary instance without copying its objects

### Requirement: PDO payloads unpack bit-exactly

The core SHALL unpack PDO signals from a payload using mapping entries defined by object index, subindex, and bit length. It SHALL support byte-aligned and bit-packed entries, SHALL not read beyond the payload, and SHALL mark partial mappings.

#### Scenario: Byte-aligned signals

- **WHEN** a mapping contains two 16-bit objects
- **THEN** both values are extracted in mapping order with the correct widths

#### Scenario: Bit-packed signal

- **WHEN** a mapping entry starts at a non-byte-aligned bit offset
- **THEN** the signal is extracted at that exact bit offset and length

#### Scenario: Unknown mapped object

- **WHEN** a mapping references an object absent from the dictionary
- **THEN** the signal is reported as unknown without failing the remaining signals

#### Scenario: Payload shorter than mapping

- **WHEN** the mapping requires more bits than the payload contains
- **THEN** the result is marked partial and no bytes beyond the payload are read

### Requirement: SDO frames decode and segmented transfers assemble

The core SHALL decode SDO request and response frames, including expedited and segmented transfers, index, subindex, direction, abort codes, and completion state. It SHALL isolate assembly state per node and direction and SHALL enforce a bounded transfer size and timeout.

#### Scenario: Expedited transfer

- **WHEN** an expedited SDO response carries a 32-bit value
- **THEN** the decoded result exposes the index, subindex, value, and completion state

#### Scenario: Segmented transfer

- **WHEN** a segmented upload or download spans several frames
- **THEN** the assembler concatenates the segments in order and reports the completed payload

#### Scenario: Interleaved nodes

- **WHEN** two nodes perform segmented transfers in parallel
- **THEN** each transfer completes with its own data and neither mixes segments

#### Scenario: Abort and timeout

- **WHEN** a transfer receives an abort frame or exceeds the timeout
- **THEN** the transfer ends with the abort code or timeout reason and no completed write is produced

#### Scenario: Oversized transfer

- **WHEN** a segmented transfer exceeds the bounded assembly buffer
- **THEN** it is marked too large and other node transfers remain usable

### Requirement: COB-ID routes follow the predefined set and EDS overrides

The core SHALL resolve 11-bit COB-IDs through the CANopen Predefined Connection Set and EDS-provided overrides. It SHALL ignore extended identifiers for CANopen routing, SHALL keep the first route when two bindings conflict, and SHALL expose the conflict.

#### Scenario: Default route

- **WHEN** an identifier `0x182` is resolved for node 2 without an override
- **THEN** it maps to TPDO1 of node 2

#### Scenario: Custom route

- **WHEN** an EDS gives TPDO1 of node 2 the COB-ID `0x300`
- **THEN** `0x300` maps to that PDO and the default route is not used

#### Scenario: Extended identifier

- **WHEN** a 29-bit frame is resolved
- **THEN** it is not routed as CANopen

#### Scenario: Conflict

- **WHEN** two bindings claim the same 11-bit identifier
- **THEN** the first route is kept and the conflict names both bindings

### Requirement: CANopen vocabulary is canonical and serializable

Every public core enum and decoded value SHALL provide a canonical string representation, a `std::formatter`, and non-throwing JSON serialization and deserialization under `-fno-exceptions`.

#### Scenario: Enum round-trip

- **WHEN** an access, service, or NMT-state value is formatted and serialized
- **THEN** it renders its canonical name and round-trips through JSON without throwing

#### Scenario: Value round-trip

- **WHEN** a route or decoded PDO/SDO value is serialized and parsed back
- **THEN** its fields survive the round-trip

#### Scenario: Hostile JSON

- **WHEN** a JSON value has the wrong type or an unknown enum name
- **THEN** parsing leaves the target unchanged and does not throw

### Requirement: The core is transport- and UI-independent

The core SHALL build and operate without `nexigen_com`, `nexigen_app`, ImGui, GLFW, or viewer code. Decoding a fixture SHALL depend only on the supplied dictionary, payload, and timestamp inputs.

#### Scenario: Core links without transport

- **WHEN** the core library and its tests are built
- **THEN** no COM, application, GUI, or viewer target is required

#### Scenario: Deterministic decode

- **WHEN** the same dictionary and payload are decoded twice without external input
- **THEN** both results are identical

#### Scenario: Viewer compatibility

- **WHEN** the viewer decodes its existing CANopen fixtures through the extracted core
- **THEN** the displayed records and existing viewer tests are unchanged

### Requirement: PDO configuration follows successful OD writes

The core SHALL interpret successful writes to PDO mapping (`0x1600-0x17FF`, `0x1A00-0x1BFF`) and communication (`0x1400-0x15FF`, `0x1800-0x19FF`) objects and maintain a per-node configuration whose 8-bit epoch advances on every successful write and wraps after 255. A communication COB-ID with bit 31 set SHALL disable that PDO. Writes outside these ranges, with a zero or out-of-range subindex, or with fewer than four little-endian bytes SHALL leave the configuration unchanged.

#### Scenario: Mapping write changes the active mapping
- **WHEN** a successful write maps `0x1A00:1` to `0x2000:0` with 32 bits
- **THEN** the TPDO1 configuration contains that entry and the epoch advances

#### Scenario: COB-ID write changes the route
- **WHEN** a successful write sets `0x1800:1` to `0x123`
- **THEN** the configuration carries the new TPDO1 COB-ID and reports the previous one as replaced

#### Scenario: Disabled COB-ID
- **WHEN** `0x1800:1` is written with bit 31 set
- **THEN** TPDO1 is disabled and its configuration reports no COB-ID

#### Scenario: Rejected write keeps the configuration
- **WHEN** a write targets an object outside the PDO ranges, a zero or out-of-range subindex, or fewer than four bytes
- **THEN** the configuration and epoch are unchanged

#### Scenario: Defaults come from the dictionary
- **WHEN** a node configuration is initialised from an EDS with mappings and overridden COB-IDs
- **THEN** the initial configuration carries the predefined COB-IDs and the EDS overrides

### Requirement: NMT, heartbeat, and EMCY frames decode into structured events

The core SHALL decode NMT command frames (`0x000`), heartbeat and boot-up frames (`0x700 + node`), and EMCY frames (`0x080 + node`) into structured values. It SHALL NOT mutate any registry, binding, or history; callers apply the resulting state.

#### Scenario: NMT command
- **WHEN** a frame on `0x000` carries the Start command for node 0
- **THEN** the result names the command, the target, and the resulting NMT state

#### Scenario: Heartbeat
- **WHEN** node 2 sends heartbeat state Operational
- **THEN** the result carries node 2 and Operational

#### Scenario: Boot-up
- **WHEN** node 2 sends boot-up
- **THEN** the result carries node 2 and Boot-up

#### Scenario: EMCY
- **WHEN** node 3 sends an EMCY with code `0x1000`, register `0x01`, and manufacturer data
- **THEN** the result carries the node, code, register, and manufacturer bytes

#### Scenario: SYNC is not EMCY
- **WHEN** a frame with identifier `0x080` arrives
- **THEN** it is not decoded as an EMCY event

### Requirement: EMCY and SDO abort codes have canonical names

The core SHALL provide canonical human-readable names for the CiA 301 emergency error codes and SDO abort codes it recognises, and SHALL return an empty or unknown indication for any other code without failing.

#### Scenario: Known EMCY code
- **WHEN** the EMCY code `0x1000` is named
- **THEN** the result is the canonical generic-error name

#### Scenario: Unknown EMCY code
- **WHEN** an unrecognised EMCY code is named
- **THEN** the result is empty and no error is raised

#### Scenario: Known abort code
- **WHEN** the SDO abort code `0x06020000` is named
- **THEN** the result names the object-does-not-exist abort

#### Scenario: Unknown abort code
- **WHEN** an unrecognised abort code is named
- **THEN** the result is the canonical unknown-abort indication

### Requirement: A passive monitor advances protocol state in frame order

The core SHALL provide a passive, single-threaded monitor that consumes frames in arrival order, resolves each identifier through the active bindings, feeds SDO traffic, applies completed SDO writes to the matching node's PDO configuration, and reports a structured result carrying the resolved service, owner slot, node id, and the configuration epoch in force after that frame. The monitor SHALL hold no transport, thread, logger, meter, or tracer dependency.

#### Scenario: Sequential remap
- **WHEN** a successful SDO write changes TPDO1 of node 2 and a later TPDO1 frame is fed
- **THEN** the later result carries the incremented epoch and the new configuration

#### Scenario: Monitor advances interleaved nodes independently
- **WHEN** frames from two nodes are fed interleaved
- **THEN** each node's SDO assembly and configuration advance independently

#### Scenario: Unrouted frame
- **WHEN** a frame whose identifier matches no binding is fed
- **THEN** the result reports no route and the monitor state is unchanged

#### Scenario: Binding rebuild
- **WHEN** the bindings are rebuilt after a binding is added or removed
- **THEN** subsequent frames resolve through the new routes and removed nodes lose their configuration

#### Scenario: Expired assembly
- **WHEN** an incomplete segmented transfer exceeds the timeout and the monitor is expired
- **THEN** the assembly is dropped and no completed write is reported

#### Scenario: Frame-rate storage
- **WHEN** many frames are fed without any selection
- **THEN** the monitor operates within its fixed storage and allocates nothing per frame

### Requirement: New protocol values are canonical and serializable

Every enum, struct, and class introduced for NMT commands, heartbeats, EMCY events, PDO configuration, and monitor results SHALL provide a canonical `to_string`; enums SHALL also provide `from_string`, a `std::formatter` specialization, and non-throwing JSON; event structs and configuration snapshots SHALL round-trip through JSON under `-fno-exceptions`.

#### Scenario: NMT command round-trip
- **WHEN** an NMT command value is formatted and serialized
- **THEN** it renders its canonical name and round-trips through JSON without throwing

#### Scenario: Event round-trip
- **WHEN** a heartbeat or EMCY event is serialized and parsed back
- **THEN** its fields survive the round-trip

#### Scenario: Configuration round-trip
- **WHEN** a PDO configuration snapshot is serialized and parsed back
- **THEN** its mappings, COB-IDs, and epoch survive the round-trip

#### Scenario: Monitor diagnostics
- **WHEN** a monitor or tracker is rendered cold-path
- **THEN** `to_string()` reports its bound-node, route, and epoch state
