# Design

## Context

See `proposal.md` — Why. The starting point is the state after `extract-canopen-core`: `nexigen_canopen` owns EDS parsing, PDO unpacking, SDO assembly, COB-ID routing, vocabulary, and runtime-owned observability; `nexigen-canview` keeps about 1 375 lines of CANopen code that mixes protocol state with presentation.

Verified current-state facts that shape the approach:

- `tools/nexigen-canview/canopen/` contains three pure alias headers (`canopen_types.hpp`, `eds_parser.hpp`, `eds_dictionary.hpp`), a `CobIdRouter` subclass, stateless frame decoders (NMT, EMCY, SDO presentation), a PDO presentation adapter, and the stateful pieces: `CoNodeRuntime` (PDO configuration plus a 16-snapshot epoch ring), `CanOpenRegistry` (bindings plus observed NMT/heartbeat), and `CanOpenDecoder` (route → dispatch → apply).
- Decoding is lazy: `CanOpenDecoder::decode` runs only for the selected row, and `state.decoder` is a single shared instance. SDO assembly and PDO-config epochs therefore advance only for rows the user opens.
- `capture_thread` stamps `time_epoch` but never `co_map_epoch`; nothing else writes it. Live records carry epoch `0`, so remapped PDOs decode with the EDS-default mapping until epoch 0 is evicted.
- `CanRecordRing` already stores `co_map_epoch` per record, and `snapshot_source` already copies it. The schema was designed for capture-time epochs; only the value and the ordering are missing.
- The viewer spec `hw/can/canopen-viewer` already requires ordered remapping, segmented SDO decoding, NMT tracking, and reproducible offline decoding. The migration makes the implementation comply; it does not change that contract.
- Hard constraints: C++23, `-fno-exceptions`, `-fno-rtti`, no `.value()`, file-per-entity public headers, hot paths allocation-free, core free of COM/logging/metrics/tracing/phm (enforced by `tests/canopen/observability/cold_path_test.cpp`), nlohmann/json 3.12.0 pinned.

## Goals / Non-Goals

**Goals:**

- One protocol state machine in `nexigen::canopen` that advances in frame order and that the future node stack can reuse.
- The viewer becomes a stateless presenter over that state plus its own bounded history.
- Live, export, and replay paths all decode remapped PDOs with the mapping current at capture time.
- Viewer memory contracts stay intact: `384 MiB -> 2 097 152` and `256 MiB -> 1 048 576` history records.

**Non-Goals:**

- Active CANopen services (NMT master, SDO client/server, SYNC producer, heartbeat producer). Those remain future work.
- Changing the session JSONL format. `co_decoded` stays authoritative for offline import.
- Fixing the pre-existing spec gap where a completed segmented SDO transfer shows no assembled value (it shows only completion today). Tracked separately.
- Multi-channel SDO isolation. `SdoAssembler` keys state by node id only, as today; two channels that use the same node id still share assembly state. Documented limitation; see Risks.
- Making the core multi-threaded.

## Decisions

### D1. A passive monitor in the core, not primitives alone

Put the state machine in `nexigen::canopen::Monitor`, not only the individual primitives. Alternatives: (a) move primitives and keep `CanOpenDecoder` orchestration in the viewer — rejected because the same routing/apply loop would be reimplemented by the node stack and the live-order bug would remain; (b) put the monitor in the runtime/observability layer — rejected because the monitor has no transport, telemetry, threads, or timing policy, so it belongs to the data plane.

### D2. Split protocol machinery from observation history

`Monitor` owns what changes future decoding: routes, per-binding PDO configuration, SDO assembly. The viewer owns what happened: the binding registry (alias, colour, EDS path), observed NMT state and heartbeat age, the configuration-epoch ring, and the record history. `Monitor::feed` returns NMT/heartbeat/EMCY events and the viewer applies them to `CanOpenRegistry` — the monitor keeps no per-node observation state.

### D3. Advance state at ingest, keep PDO unpacking lazy

`ingest_frame` calls `Monitor::feed` for every validated frame. Routing, SDO assembly, and PDO-configuration updates therefore follow arrival order. PDO payload unpacking stays at selection time, driven by the stored `co_map_epoch` and the viewer's configuration ring. Alternative: decode everything eagerly — rejected because it adds PDO unpacking to the hot path and would require storing large decoded results per record.

### D4. Reuse `co_map_epoch`; no ring layout change

`ingest_frame` writes `result.epoch` into the existing `co_map_epoch` slot at `ring.push`. `CanRecordRing::Layout`, `CanRecordView`, `CanRecordRing::push`, and `snapshot_source` keep their current shape; only the value changes from the constant `0` to the monitor epoch. This is the smallest change that satisfies the "per-record mapping epoch" requirement.

### D5. Sparse journal instead of a dense per-record summary

Only one presentation datum is truly stateful: the completed-SDO-write size (`SDO write 0x2000:0 (N bytes)`), because `N` comes from the pending request. NMT, heartbeat, EMCY, SYNC, TIME, expedited SDO, aborts, segments, and `TooLarge` are reconstructible from the frame plus the dictionary and code vocabularies. Dense storage would also break the memory contract: the ledger is 164 B/slot and the 384 MiB scenario has only ~2 B of headroom (`349 175 808 / 2 097 152 = 166.5`), so any dense summary ≥ 3 B drops the capacity to 1 048 576.

The viewer gets `CoSummaryRing`: 65 536 entries × 16 B = 1 MiB, absolute `seq` ordered, binary search, evict-oldest. The budget ledger reserves one more MiB (`fixed_reserve_bytes` 43 -> 44 MiB, total reserve 51 -> 52 MiB); `(384 - 52) MiB / 164 = 2 122 727`, which still floors to 2 097 152. Entry layout:

```text
CoSummaryEntry (16 B, alignas(8)):
  uint64 seq;
  uint16 index;
  uint8  subindex;
  uint8  kind;      // CompletedWrite today; room for future stateful events
  uint16 size;
  uint8  pad[2];
```

### D6. `PdoConfigTracker` returns a write outcome; the monitor applies routes

`PdoConfigTracker::apply_write(index, subindex, data, size)` returns a `PdoConfigWrite` describing whether the configuration changed, whether a COB-ID changed (`transmit`, `pdo`, `old_cob`, `new_cob`, `disabled`), and the new epoch. `Monitor` applies that to its `CobIdRouter`. Alternative: keep the current `apply_write(..., CobIdRouter*)` — rejected because it couples a value object to router mutation and makes the tracker harder to test and reuse.

### D7. Epoch ring per slot; rebinding resets the slot

The viewer keeps a fixed 16-snapshot configuration ring per binding slot, appended when `result.config_changed` is set. When a binding is rebound to a different dictionary (the borrowed dictionary pointer changes), the monitor re-initialises that tracker and the viewer clears the slot's ring; older records then resolve as mapping-stale and use the current configuration with a warning, matching the spec's "Evicted snapshot" scenario. Alternative: key snapshots by `(eds_hash, epoch)` — rejected as extra width for an edge case.

### D8. Stateless presenter

Selection renders from the frame, the current route, the epoch's configuration snapshot, the journal, and the dictionary. It calls the new core stateless decoders (`decode_nmt_command`, `decode_heartbeat`, `decode_emcy`) and `decode_pdo`, then renders `CoDecoded` exactly as today. The shared lazy decode state disappears from `UiState`; `CanOpenDecoder` remains as a stateless presenter that owns the monitor.

### D9. Fixed completed-write storage in `SdoAssembler`

Replace `std::vector<SdoCompletedWrite> completed_` with a fixed FIFO (`std::array<SdoCompletedWrite, 16>` + head/count). `take_completed()` is drained by the monitor on every `feed`, so depth 1 suffices; 16 gives headroom. On overflow the oldest entry is dropped and a cold-path counter is exposed. This removes the last per-frame allocation from the assembler path and keeps the assembler's public contract (`take_completed`, `active_assemblies`, `expire`, `reset`) unchanged. Memory cost: 16 × ~4.1 KiB ≈ 66 KiB, replacing a vector that held at most a few entries.

### D10. Multi-channel SDO stays node-keyed

The monitor uses the existing `SdoAssembler` semantics (128 assemblies keyed by node id). Alternative: one assembler per active channel (≤ 8 × ~1.06 MiB) — rejected for this change to preserve memory and scope; alternative: `(channel, node)` keying (32 × 128 assemblies, ~32 MiB) — rejected outright. The limitation is documented and can be lifted by a follow-up capability decision without changing this design's public monitor surface.

### D11. Export and replay replay through a fresh monitor

Export and session replay already walk records in order. They create a fresh `Monitor`, rebuild it from their own registry, feed every frame, and render from each result. This gives correct epochs and completed-write sizes without persisting the journal. The sequential `decode` path renders PDOs with the monitor's `result.epoch`; the interactive `present` path uses the record's capture-time epoch. Imported sessions without journal data keep their stored `co_decoded` text as the authoritative result.

### D12. Memory layout and concurrency

There are no new atomics, shards, or cross-thread structures in the core `Monitor`, so no `alignas(64)` fields and no `std::memory_order` choices are introduced there. `Monitor` is single-threaded and owned by the viewer's model/UI thread; callers keep the existing capture-thread SPSC queues unchanged. The viewer-owned `CanOpenStats` counters do use `std::atomic` with `std::memory_order_relaxed`; they are updated only by the ingest thread and are not part of the core. Fixed sizes:

- `Monitor`: `CobIdRouter` 32 × 2 048 × 8 B = 512 KiB; 128 trackers × ~380 B ≈ 49 KiB; one `SdoAssembler` ≈ 1.06 MiB; heap-allocated, ≈ 1.6 MiB total.
- `PdoConfig`: 4 + 4 × 38 B (TPDO) + 4 × 38 B (RPDO) + 8 × 4 B COB-IDs ≈ 340 B; 16-snapshot ring × 128 slots ≈ 680 KiB, inside the existing `CanOpenDecoder::runtimes_` footprint.
- `CoSummaryRing`: 1 MiB fixed; ledger reserve +1 MiB.
- Ring records: unchanged at 126 B/slot.

No allocation occurs on `Monitor::feed`: route lookup is a table read, SDO assembly uses fixed arrays, configuration updates copy fixed-size structs, and the journal append is a ring write owned by the viewer.

## Risks / Trade-offs

- **Behaviour change on the live path** (fix, not regression): previously wrong rows (remapped PDOs, segmented SDO, selection-order artefacts) now render correctly, so new export text can differ from old exports. → Call it out in the proposal and release notes; keep imported sessions' stored `co_decoded` authoritative; update fixtures deliberately.
- **Hot-path cost moves to ingest**: routing, SDO assembly, and configuration tracking now run per frame. → Allocation-trap test around `Monitor::feed`, a benchmark against the current lazy path, and OBS-HOT-MET/OBS-HOT-ERR review for the viewer-owned counters. The PDO unpack cost stays off the hot path.
- **Multi-channel SDO collision** (same node id on two buses): pre-existing, preserved. → Documented non-goal; a follow-up can add per-channel assembly without changing this design's monitor surface.
- **Epoch reset on dictionary rebinding**: historical records for that slot become mapping-stale. → Matches the spec's evicted-snapshot behaviour; covered by a test.
- **Public API commitment**: `Monitor`, `PdoConfigTracker`, and the event structs become a compatibility surface. → Keep them minimal, file-per-entity, and free of presentation types.
- **Journal eviction**: paused snapshots older than the 65 536 newest completed writes lose the write size. → Same class of bounded-history trade-off as the record ring; render the generic download-response text instead.
- **`Monitor` size**: ≈ 1.6 MiB must never be placed on a stack. → Construct it as a heap-owned member of the viewer state; document the constraint.

## Migration Plan

Five steps, each independently green; a failure can be rolled back to the previous step:

1. Vocabulary and stateless decoders move to the core; alias headers removed; no behaviour change.
2. `PdoConfigTracker` moves to the core; `CoNodeRuntime` becomes a ring over it; no behaviour change.
3. `Monitor` moves to the core; the viewer presenter wraps it; no behaviour change yet.
4. Ingest wiring: `Monitor::feed` per frame, epoch stamping, registry updates, journal, configuration ring, `expire`, stateless selection rendering, export/replay replay. This is the explicit behaviour-fix step.
5. Spec/glossary/architecture/tests/benchmarks, including `GLOSSARY.md`, `GLOSSARY_RUS.md`, and the `docs/architecture.md` diagram.

Rollback: steps 1–3 are additive moves; step 4 is isolated in ingest/presenter wiring and can be reverted while keeping the core additions.
