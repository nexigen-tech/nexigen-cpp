# Proposal

## Why

The `recorder/telemetry-capture` requirement "Schema-carrying event capture" mandates that *every* event payload type carry its schema (producer announces, collector embeds). Today only `CanMessageBatch` does — `CanPublisher` owns the announcement logic privately, hardcoded to CAN. The other first-class event types (`CanChannelStatus`, `SyncPayload`) publish with no schema, so a recorder that subscribes to their channels records them under the generic event envelope (`warn_unannounced_event`) and they cannot be decoded into fields. The announcement logic is also duplicated-in-the-making: it lives as a private ~30-line method inside `CanPublisher`, so every additional producer would re-implement it.

## What Changes

- **Extract a reusable, payload-type-agnostic `com::SchemaAnnouncer`** (RAII type owning a `Publisher<SchemaDescriptor>` + a `SchemaPublisher`, re-announcing on an interval on the run-scoped `Nexigen/<run_id>/Schema` channel). It takes a `com::Node&` and a `com::SchemaDescriptor`, and is a no-op when `NEXIGEN_RUN_ID` is unset — so it can be owned by any producer regardless of payload type.
- **Add codegen'd descriptor builders** for the remaining event payload types (`CanChannelStatus`, `SyncPayload`), parallel to the existing `can_message_batch_schema()`, using the `NEXIGEN_SCHEMA_*` layout macros.
- **Wire `SchemaAnnouncer` into every event producer**: refactor `CanPublisher` (drop its private `announce_schema`), and adopt it in the CAN receiver (`CanMessageBatch` + `CanChannelStatus`), the CAN transmitter (`CanChannelStatus`), the synchro `SyncGenerator` (`SyncPayload`), and the `nexigen-canvbus` simulation tool (`CanMessageBatch`).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `com/publish-subscribe`: add a "Reusable schema announcer" requirement — a generic `com::SchemaAnnouncer` type any event producer owns to announce its payload schema (mechanism for the already-specified "Producers publish their payload schema" behavior).

## Impact

- **Code:** `include/nexigen/com/` (new `SchemaAnnouncer`), `include/nexigen/hw/can/` (descriptor builders + receiver/transmitter), `include/nexigen/synchro/` (descriptor builder + generator), `tools/nexigen-canvbus/` (announcer wiring). No change to the recorder or to event/frame payloads.
- **APIs / wire formats:** the descriptor encoding stays the existing `nexigen.pod.v1` layout JSON; the schema channel and its naming are unchanged. `SchemaDescriptor`'s inline data capacity grows from 512 to 1024 bytes so the 11-field `CanChannelStatus` layout (991 bytes) fits; `CanMessageBatch` (456 bytes) is unaffected. Producers gain an internal `SchemaAnnouncer` owner (member or tool-local) only.
- **Performance / latency:** none on hot paths. Descriptor build (`offsetof`/`sizeof`, one `std::string` JSON) happens once at producer construction (cold path); re-announcement is a single 1 Hz `send_copy` on a dedicated worker thread. No allocation, locking, or formatting on any publish hot path.
- **Memory:** one `SchemaAnnouncer` per producer instance (a `SchemaDescriptor` of ≤1024 bytes plus transport handles); per the existing design, each producer owns one announcer per payload type.
