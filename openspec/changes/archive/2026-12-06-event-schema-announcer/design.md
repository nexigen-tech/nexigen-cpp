# Design

## Context

See `proposal.md` — Why. The mechanism already exists end-to-end: `com::SchemaPublisher` (re-announcer), `com::make_schema_descriptor` (descriptor builder), `recorder::schema::FieldDescriptor` + `NEXIGEN_SCHEMA_*` (codegen), and the recorder's `drain_schemas`/`announce_event_schema` path. Today the only adopter is `CanPublisher`, which holds the announcement logic privately (`can_publisher.hpp:178` `announce_schema` + two `std::optional` members), hardcoded to `can_message_batch_schema()`. The remaining event producers (`CanReceiver`, `CanTransmitter`, `SyncGenerator`) publish with no schema.

## Goals / Non-Goals

**Goals:**
- Extract a single reusable, payload-type-agnostic `com::SchemaAnnouncer` and adopt it in every event producer so every event payload type carries its schema.
- Add codegen'd descriptor builders for `CanChannelStatus` and `SyncPayload`.

**Non-Goals:**
- No change to frame producers (log/metric/trace sinks) or to the recorder — Axis B (frames also announce, dropping `builtin_schemas` 1–3) is out of scope. The `SchemaAnnouncer` is designed so Axis B can reuse it, but this change does not touch `builtin_schemas`, `drain_logs/metrics/traces`, or `schema_for`.
- No change to descriptor format, schema-channel naming, or event/frame payloads.

## Decisions

### D1 — `SchemaAnnouncer` is a RAII owner, payload-type-agnostic

A `com::SchemaAnnouncer` owns a `Publisher<SchemaDescriptor>` plus a `SchemaPublisher` and re-announces a descriptor on an interval. It is non-copyable and non-movable (it owns the re-announcer's worker thread) and takes a `com::Node&` and a `com::SchemaDescriptor` (plus an optional interval, default 1 s). It knows nothing about the payload type beyond the descriptor.

*Rationale:* this is exactly the two `std::optional` members `CanPublisher` already holds, promoted to one reusable type. It keeps the `SchemaPublisher` → `Publisher` borrow valid by owning both (the `Publisher` member is declared before the `SchemaPublisher` member, so destruction order is announcer-then-port).

Several producers share `Nexigen/<run_id>/Schema`, so the announcer creates the port with `max_publishers = 16`; if the service already exists with the transport default of one slot (for example a recorder subscribed first), it falls back to the default so one producer still announces instead of silently losing the schema.

*Alternative considered:* a free helper returning the two parts — rejected, the caller would still have to store both and keep the borrow/order correct.

### D2 — Construct the announcer where the transport `Node` is available

`SchemaAnnouncer` needs a `Node&` to open `Nexigen/<run_id>/Schema`. Producers differ in how they obtain one:

- `CanPublisher` already receives `com::Node&` (via `CanClient::publish()` → `Application::node()`).
- `SyncGenerator` owns its `EventProducer` and is constructed with a `com::Node&`.
- `CanReceiver`/`CanTransmitter` today receive only borrowed `EventProducer*` spans; they gain a `com::Node&` (passed by the gateway that already owns the node) so they can construct their own announcer(s).
- `nexigen-canvbus` already owns an `Application` node and publishes `CanMessageBatch`, so it constructs one announcer in `main` after the runtime is created.

*Rationale:* keep the announcer owned by the producer (matching the previous change's D2 "producers own a `SchemaPublisher`"), rather than centralizing it. Each producer emplaces its `std::optional<SchemaAnnouncer>` at construction.

*Alternative considered:* pass a pre-built `SchemaAnnouncer` into receivers/transmitters — rejected, it is non-movable, so it would have to be heap-shared, which contradicts "the producer owns it".

### D3 — One announcer per payload type

A producer that publishes `n` payload types owns `n` announcers (one descriptor each). `CanReceiver` publishes `CanMessageBatch` and `CanChannelStatus`, so it owns two; `CanTransmitter` publishes only `CanChannelStatus`, so it owns one; `CanPublisher`, `SyncGenerator`, and `nexigen-canvbus` own one. Multiple producers of the same type (`CanPublisher`, `CanReceiver`, and `nexigen-canvbus` for `CanMessageBatch`) each announce the same descriptor; the recorder already dedupes by name (`announced_events_`), so this is harmless.

### D4 — Descriptor builders co-located with the payload type

Add `can_channel_status_schema()` (in `hw/can`, beside `can_message_batch_schema()`) and `sync_payload_schema()` (in `synchro`), each built from `NEXIGEN_SCHEMA_*` macros over the type's layout, wrapping the field list with `com::make_schema_descriptor(..., "nexigen.pod.v1", ...)`. Offsets/sizes track the struct in lockstep (pinned by existing `static_assert(sizeof(...))`).

`CanChannelStatus` has 11 fields, whose `nexigen.pod.v1` JSON is 991 bytes — larger than the former 512-byte inline cap. `kSchemaDescriptorDataBytes` grows to 1024; the encoding is unchanged and `CanMessageBatch` (456 bytes) still fits. This is the only transport-layout change.

### D5 — No-op when unscoped

`SchemaAnnouncer` checks `com::run_id_from_env()` and performs no publication when `NEXIGEN_RUN_ID` is unset, preserving current unscoped behavior (the recorder only observes schemas when run-scoped).

### D6 — No new hot-path state

`SchemaAnnouncer` introduces no shared mutable state beyond the pre-existing `Publisher` telemetry. The re-announcer worker is the only writer (single `send_copy` per interval); no new atomics, no allocation after construction. The cold-path descriptor build allocates one `std::string` JSON once, at construction.

## Risks / Trade-offs

- **Redundant announcers** (`CanPublisher`, `CanReceiver`, and `nexigen-canvbus` all announce `CanMessageBatch`) → recorder dedupes by name; each announcer is a 1 Hz `send_copy`, negligible.
- **`CanReceiver`/`CanTransmitter` gain a `Node&` parameter** → a small signature change for gateway call sites; contained within the CAN module and its tests.
- **`SchemaAnnouncer` requires a live `Node`** → construct it after the transport `Node` exists, the same point at which the producer opens its other ports (which may be before `Application::run()`); construction is cold-path and is documented on the type.
