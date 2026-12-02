# Proposal

## Why

`2026-11-27-extract-canopen-core` moved the stateless CANopen primitives into `nexigen_canopen`, but deliberately left the protocol state machine and the frame orchestration in `nexigen-canview`: per-node PDO configuration tracking, NMT/heartbeat/EMCY interpretation, and the route-dispatch-apply loop all still live in `nexigen::canview`. The viewer's decode is also *lazy* — it only runs when a row is selected and only advances SDO assembly and remap epochs for the frames the user happened to open. As a result the implementation does not satisfy its own viewer spec on the live path: remapped PDOs decode with the epoch-0 mapping, segmented SDO cannot be reassembled from a single selected frame, and NMT/heartbeat state only advances when those rows are clicked. The future node stack needs the same passive state machine, so finishing the extraction now avoids a second implementation and fixes the viewer behaviour at the same time.

## What Changes

- Add a transport-independent, single-threaded passive `Monitor` to `nexigen::canopen`: it owns the COB-ID router, one PDO-configuration tracker per binding, and SDO assembly, and it advances protocol state in frame order (`feed(frame, now_ns) -> FrameResult`).
- Move the protocol pieces still in the viewer into the core: PDO configuration tracking from OD writes (`0x1A00-0x1BFF`, `0x1600-0x17FF`, `0x1800-0x19FF`, `0x1400-0x15FF`, bit 31 disable, predefined COB-IDs), NMT command/heartbeat/EMCY frame decoding, and the EMCY/SDO-abort code vocabularies.
- Keep presentation in the viewer: `CoDecoded`/`CoSignal`, colour, inspector text, the EDS file cache, binding metadata (alias, colour, EDS path), observed NMT/heartbeat history, history reindexing, and session I/O.
- Replace the viewer's stateful lazy `CanOpenDecoder` with (a) an ingest-time `Monitor::feed` that advances state, stamps the per-record mapping epoch, and updates the registry, and (b) a stateless presenter that renders a selected record from the frame, the current route, the mapping-epoch config ring, and a small sparse journal.
- Add a bounded sparse journal for the only stateful presentation datum — the completed-SDO-write size — instead of a dense per-record summary, so the history memory contract is unchanged.
- Remove the `nexigen::canview` CANopen alias headers (`canopen_types.hpp`, `eds_parser.hpp`, `eds_dictionary.hpp`) and the viewer's `CobIdRouter` subclass; viewer code includes `nexigen/canopen` directly.
- Fix the live-path behaviour so that subsequent records after a successful remap decode with the new mapping, earlier records keep their epoch's mapping, segmented SDO presentation is order-correct, and NMT/heartbeat state advances at ingest.
- No session-format, CLI, configuration, or wire-format changes. Exported `co_decoded` text may differ only for rows that were previously decoded incorrectly (remapped PDOs, segmented SDO, selection-order artefacts); old sessions keep their stored text as the authoritative offline result.

**BREAKING**: none for external users. The `nexigen::canview` alias headers and the `nexigen::canview::CobIdRouter` subclass are removed; no installed package or external application consumes them.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `canopen/core`: adds requirements for PDO configuration tracking from OD writes, structured NMT/heartbeat/EMCY decoding, canonical EMCY/SDO-abort code vocabularies, and a passive monitor that advances protocol state in frame order.

The viewer capability `hw/can/canopen-viewer` is unchanged: its existing requirements already promise ordered remapping, segmented SDO decoding, NMT tracking, and reproducible offline decoding. This change brings the implementation into compliance rather than changing the contract.

## Impact

- **Code**: new public headers under `include/nexigen/canopen/` (`pdo_config.hpp`, `pdo_config_tracker.hpp`, `nmt_command.hpp`, `heartbeat_event.hpp`, `emcy_event.hpp`, `emcy_code.hpp`, `sdo_abort_code.hpp`, `heartbeat_timeout.hpp`, `monitor.hpp`) and their `src/canopen/` units; `nexigen_canopen` grows; `nexigen_canview_model` drops `nmt_decoder`, `emcy_decoder`, `co_runtime`'s protocol half, and `canopen_decoder`'s dispatch loop, and gains a stateless presenter and a sparse summary journal.
- **APIs**: `nexigen::canopen::Monitor`, `FrameResult`, `PdoConfigTracker`, `PdoConfig`, and the new event structs become public. The core stays single-threaded and telemetry-free; `Monitor` takes no logger, meter, or transport.
- **Performance / latency**: ingest now runs routing, SDO assembly, NMT/heartbeat/EMCY decode, and PDO-configuration updates per frame instead of only on selection. All of it is fixed-size and allocation-free by design; the per-frame cost is dominated by the existing router lookup and is expected to stay within a few hundred nanoseconds, benchmarked against the current lazy path. PDO payload unpacking stays lazy at selection time, so the hot path does not grow by the PDO decode cost.
- **Memory / allocation**: no dense per-record growth. The ring layout (`CanRecordRing::{messages,deltas,nodes,metas,epochs,map_epochs}`) is unchanged; only the stored `co_map_epoch` value changes from the constant `0` to the monitor epoch. The sparse journal is a fixed 65 536-entry (1 MiB) viewer structure, and the documented budget ledger reserves one additional MiB, which keeps `384 MiB -> 2 097 152 records` and `256 MiB -> 1 048 576 records` intact. `Monitor` holds the existing 1 MiB SDO assembler plus 128 PDO trackers (about 110 KiB) and the existing 32 x 2 048 route table; it is heap-allocated, never placed on a stack.
- **Memory / allocation, hot path**: `SdoAssembler`'s completed-write `std::vector` is replaced by a fixed-capacity store (or reserved and drained per `feed`) so ingest never allocates; an allocation-trap test covers `Monitor::feed`.
- **Systems**: no COM, service, transport, or `canvbus` changes. No new threads. The viewer keeps ownership of threading; `Monitor` is called from the existing model/UI thread.
