# Tasks

## 1. Reusable SchemaAnnouncer

- [x] 1.1 Add `include/nexigen/com/schema/schema_announcer.hpp`: a `SchemaAnnouncer` RAII type owning a `Publisher<SchemaDescriptor>` and a `SchemaPublisher` (constructed from `com::Node&` + `com::SchemaDescriptor` + optional interval, default 1 s), non-copyable/non-movable, no-op when `NEXIGEN_RUN_ID` is unset, with `to_string()`/free `to_string`/`std::formatter` (mandates 9/11). Verify: a new `test_schema_announcer` in `tests/com/com_test.cpp` announces on `Nexigen/run-42/Schema` and a late subscriber receives the re-announced descriptor (green, mirroring `test_schema_publisher_run_scoped`).
- [x] 1.2 Refactor `CanPublisher` to drop its private `announce_schema()` and the two `std::optional` schema members in favor of one `std::optional<com::SchemaAnnouncer>`. Verify: `cmake --build build-com --target nexigen_hw_can_client_tests -j 64` and the suite passes.

## 2. Descriptor builders

- [x] 2.1 Add `can_channel_status_schema()` in `include/nexigen/hw/can/com/` (codegen `NEXIGEN_SCHEMA_*` over `CanChannelStatus`). Verify: extend `tests/hw/can/can_client_test.cpp` to assert the descriptor's field offsets/names match `offsetof(CanChannelStatus, ...)`.
- [x] 2.2 Add `sync_payload_schema()` in `include/nexigen/synchro/` (codegen over `SyncPayload`). Verify: a new test asserts the descriptor's field offsets/names match `offsetof(SyncPayload, ...)` and `sizeof(SyncPayload) == 32`.

## 3. Wire producers

- [x] 3.1 Wire `SchemaAnnouncer` into `CanReceiver` and `CanTransmitter`: add a `com::Node&` parameter and own one announcer per payload type each publishes (receiver: `CanMessageBatch` + `CanChannelStatus`; transmitter: `CanChannelStatus`); update the gateway call sites that construct them. Verify: `nexigen_hw_can_tests` and `nexigen_hw_can_client_tests` stay green, and Doxygen comments on the changed signatures are updated.
- [x] 3.2 Wire `SchemaAnnouncer` into `SyncGenerator`: own one announcer for `SyncPayload`. Verify: the synchro generator/consumer suites stay green, and Doxygen comments on the changed constructor are updated.
- [x] 3.3 Wire `SchemaAnnouncer` into `nexigen-canvbus` (`CanMessageBatch`), the remaining direct event producer. Verify: `nexigen-canvbus` builds and `nexigen_canvbus_help` passes.

## 4. Integration verification

- [x] 4.1 Extend the end-to-end schema smoke test to announce a second payload type (add a `SyncPayload` or `CanChannelStatus` descriptor to `recd_schema_producer`), and assert `nexigen-export inspect` shows both embedded schemas. Verify: `ctest -R nexigen_recd_schema_smoke` passes.
- [x] 4.2 Update the Mermaid schema/data-flow diagram in `docs/architecture.md` to show the producer-announced schema path (producer → `SchemaAnnouncer` → `Nexigen/<run_id>/Schema` → recorder). Verify: the diagram renders and references no removed symbol.
- [x] 4.3 Compile and run 100% of the affected suites green under Debug, Release (`-O3 -march=native -flto`), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`).

## Workflow follow-up

- Archive the change after review, then sync the `com/publish-subscribe` delta spec.
