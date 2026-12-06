# Proposal

## Why

The schema announcement path is wired end-to-end (Axis A), but the association between an event and its announced schema is broken: the recorder matches them by exact string — `event_channel_for(sample.payload_type)` against `announce_event_schema(descriptor.name_view())`. iceoryx2 derives the payload type name via a `typeid`-mangled fallback (`__cxx__abi__<mangled>`) because nexigen never attaches a type name, while the descriptor carries a hand-written dotted name (`nexigen.hw.can.CanMessageBatch`). The two never match, so every event is recorded under the generic event envelope (`warn_unannounced_event`) despite its schema being embedded. The `recorder/telemetry-capture` scenario "payloads decode into fields" is therefore not actually satisfied — the smoke test only asserts that the schema is embedded, not that an event decodes.

## What Changes

- **Attach a stable, human-readable type name** to each event payload type (`CanMessageBatch`, `CanChannelStatus`, `SyncPayload`) through iceoryx2's type-name mechanism (an `IOX2_TYPE_NAME` member), so the transport reports the dotted name instead of the mangled fallback.
- **Make the descriptor builders reference that same name** (single source of truth) so the transport type name and the announced descriptor name cannot drift.
- **Fix announced-event framing in the recorder**: an announced-schema channel records the raw sample payload, while the generic envelope keeps the `EventHeader` prefix its schema addresses.
- **Extend the schema smoke test** to actually publish an event and assert it decodes into fields with the expected values, proving the event→schema association works end-to-end.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `com/publish-subscribe`: add a "Payload type name identity" requirement — an event payload type carries a stable type name equal to its announced schema descriptor name, so the recorder associates events with schemas by that name.

## Impact

- **Code:** three event payload headers gain a `static constexpr const char* IOX2_TYPE_NAME` member; three descriptor builders reference `T::IOX2_TYPE_NAME` instead of a hardcoded literal; `tools/nexigen-recd/` records only the sample payload for announced-schema channels; the smoke test publishes a payload and asserts field decode. No exporter change.
- **APIs / wire formats:** the payload struct layout is unchanged (the new member is `static constexpr`, no storage). The transport's reported type name changes from the mangled fallback to the dotted name — this is the intended, observable fix.
- **Performance / latency:** none. The type name is a compile-time constant; no runtime, allocation, or hot-path change.
- **Memory:** none (a `static constexpr const char*` adds no object state).
