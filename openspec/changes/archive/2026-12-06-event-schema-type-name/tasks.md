# Tasks

## 1. Attach type names to event payload types

- [x] 1.1 Add `static constexpr const char* IOX2_TYPE_NAME = "nexigen.hw.can.CanMessageBatch";` to `CanMessageBatch` and verify it satisfies iceoryx2's `HasPayloadTypeNameMember` detection by building the CAN producer (the member must be picked up over the `typeid` fallback). Verify: `cmake --build build-com --target nexigen_hw_can_tests -j 64` compiles.
- [x] 1.2 Add `IOX2_TYPE_NAME` to `CanChannelStatus` (`"nexigen.hw.can.CanChannelStatus"`) and `SyncPayload` (`"nexigen.synchro.SyncPayload"`). Verify: `cmake --build build-com -j 64` compiles the CAN and synchro modules with no type-name conflict.

## 2. Align descriptor builders to the type name

- [x] 2.1 Change `can_message_batch_schema()`, `can_channel_status_schema()`, and `sync_payload_schema()` to pass `T::IOX2_TYPE_NAME` (not a hardcoded literal) to `com::make_schema_descriptor`. Verify: `nexigen_com_tests` and the can/synchro schema tests stay green and still assert the same dotted names.

## 3. Prove the event→schema association end-to-end

- [x] 3.1 Extend `recd_schema_producer` to publish one `CanMessageBatch` event on `Nexigen/<run_id>/Events` after announcing its schema (alongside the schema announcement). Verify: the producer builds and the existing `nexigen_recd_schema_smoke` still passes.
- [x] 3.2 Fix `drain_events` so announced-schema channels record only the sample payload while the generic envelope keeps `EventHeader + payload`, then extend `recd_schema_smoke.sh` to assert the captured event decodes into fields with the expected values — `nexigen-export extract` shows `first_sequence=1`, `channel_id=1`, `count=1`, no `payload_hex`/`decode_error`, and no `warn_unannounced_event` on stderr. Verify: `ctest -R nexigen_recd_schema_smoke` passes.

## 4. Verification

- [x] 4.1 Update Doxygen comments on the three touched payload headers to document `IOX2_TYPE_NAME` (mandate 9/11). Verify: the comment renders and no `check_naming` gate fails.
- [x] 4.2 Compile and run 100% of the affected suites green under Debug, Release (`-O3 -march=native -flto`), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`).

## Workflow follow-up

- Archive the change after review, then sync the `com/publish-subscribe` delta spec.
