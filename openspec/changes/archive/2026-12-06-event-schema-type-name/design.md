# Design

## Context

See `proposal.md` — Why. iceoryx2 resolves a payload's type name in this order (from `iceoryx2-cxx/include/iox2/internal/service_builder_internal.hpp`): `iox2::TypeNameSpecialization<T>` (via `IOX2_DEFINE_TYPE_NAME`), then `T::IOX2_TYPE_NAME` (intrusive member), then `StaticString`/`StaticVector`, then a fallback that formats `"__cxx__abi__" + typeid(T).name()` (`service_builder_internal.hpp:164-172`). nexigen attaches none of these, so every event type falls through to the mangled fallback. `IOX2_TYPE_NAME_LENGTH == 256`, so the dotted names fit comfortably.

## Goals / Non-Goals

**Goals:**
- Make the transport's payload type name equal the announced descriptor name for the three event payload types (`CanMessageBatch`, `CanChannelStatus`, `SyncPayload`).
- Prove the association end-to-end with a test that decodes a real event.

**Non-Goals:**
- No exporter change, and no change to the generic event envelope — the exact-string match in `event_channel_for` is correct once names align; the only recorder change is the announced-channel framing fix in D3.
- No `schema_traits<T>` template wrapper (that is a separate follow-up); this change only fixes the name identity.

## Decisions

### D1 — Intrusive `IOX2_TYPE_NAME` member on owned types

Attach the type name with a `static constexpr const char* IOX2_TYPE_NAME = "<dotted.name>";` member on each event payload type.

*Rationale:* iceoryx2's idiomatic mechanism for types you own (the non-intrusive `IOX2_DEFINE_TYPE_NAME` is documented as the alternative "for types you do not own"). It is checked before the `typeid` fallback, requires no global-scope explicit specialization, and keeps the name with the type.

*Alternative considered:* `IOX2_DEFINE_TYPE_NAME(T, name)` at global scope — rejected; it places an `iox2::TypeNameSpecialization` specialization in the global namespace far from the type, for no benefit when nexigen owns the type.

*Note:* `IOX2_TYPE_NAME` is an iceoryx2-mandated identifier (SCREAMING_SNAKE_CASE), not a nexigen convention; it is a documented exception to the snake_case naming mandate. The `check_naming.py` gate only inspects type/enum/concept declarations and `using` aliases, so it does not flag this member.

### D2 — Descriptor builders reference `T::IOX2_TYPE_NAME`

Each descriptor builder (`can_message_batch_schema()`, `can_channel_status_schema()`, `sync_payload_schema()`) uses `T::IOX2_TYPE_NAME` as the descriptor `name` instead of a hardcoded string literal.

*Rationale:* a single source of truth — the transport name and the descriptor name are literally the same expression, so they cannot drift.

### D3 — Recorder framing for announced events

`event_channel_for` compares `sample.payload_type == descriptor.name_view()` by exact string; once D1/D2 make them equal, the association resolves and the `typeid`-mangled name disappears from the `warn_unannounced_event` diagnostic.

Name identity alone is not enough: an announced schema describes the payload, not the event envelope. The recorder therefore records `sample.payload` verbatim for an announced channel, and keeps the `EventHeader` prefix only for the generic envelope whose schema addresses it at offset 80. Otherwise the schema decoder would read header bytes as payload fields. No exporter change is needed.

### D4 — Smoke test asserts field decode, not just embedding

Extend `recd_schema_smoke.sh` (and `recd_schema_producer`) to publish an actual `CanMessageBatch` event after announcing its schema, and assert that `nexigen-export extract` decodes the record into named fields with the expected values (`first_sequence=1`, `channel_id=1`, `count=1`), with no `payload_hex`/`payload_base64` fallback, no `decode_error`, and no `warn_unannounced_event` on stderr.

*Rationale:* the current smoke only greps `inspect` for the schema name, which is why the broken association went unnoticed.

## Risks / Trade-offs

- **Type name must fit 256 bytes and be unique per payload type** → the dotted names are short and namespaced; a `static_assert`/test can pin `strlen(IOX2_TYPE_NAME) < IOX2_TYPE_NAME_LENGTH` if desired.
- **Two types must not share a name** → names are fully-qualified (`nexigen.hw.can.*`, `nexigen.synchro.*`), so collisions are impossible by construction.
- **The recorder now decodes events that were previously opaque** → this is the intended behavior; it does not change the frame (built-in) path.
