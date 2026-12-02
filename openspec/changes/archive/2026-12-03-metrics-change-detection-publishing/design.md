# Design

## Context

See `proposal.md` — Why. Relevant current state:

- `MetricProvider::snapshot_locked` iterates `pool.slot_max` for every pool on every harvest, so collection is O(configured capacity) even when most slots are empty. Publication (creation) and the snapshot already serialize on `registry_mutex_`; delivery serializes on `delivery_mutex_` (order `delivery → registry`).
- Every harvest materializes and delivers a full `MetricRecord` for every occupied instrument regardless of whether it changed, so an idle background harvester rewrites the whole batch each period.
- `MetricBatchSnapshot` carries `record_count`/`record_capacity`; there is no per-batch accounting of omitted/unchanged instruments.
- `MetricProviderConfig` has a `validate()` step (added in `harden-metrics-registry-and-hot-path`) and full `to_string`/`to_json`/`from_json`; new config fields must be threaded through all three.
- The exponential histogram keeps `boundary_master()`: a process-wide `std::array<double, 1<<20>` (8 MiB) built with ~1M `std::pow` calls on first touch.

Constraints (from `openspec/config.yaml`): no allocation on hot paths, explicit `std::memory_order`, `alignas(64)` shards, lock-free recording, cold-path-only diagnostics/JSON. Recording hot paths must not gain locks, allocation, or cross-core contention.

## Goals / Non-Goals

**Goals:**

- Opt-in change-detection publishing: an idle harvest delivers an (almost) empty batch instead of a full one.
- Harvest iterates occupied slots only (O(occupied)).
- Per-batch accounting of published vs omitted records.
- (Optional) smaller/cheaper exponential boundary table.

**Non-Goals:**

- No change to default behavior: `publish_unchanged` defaults to `true`, so every existing consumer is unaffected unless it opts out.
- No change to recording hot-path semantics, wire formats, or the registry/delivery lock split.
- No dedup of the instrument skeleton or seqlock (that is `refactor-metrics-instrument-core`).

## Decisions

### D1. Config flag `publish_unchanged` (default `true`)

Add `bool publish_unchanged{true}` to `MetricProviderConfig`, threaded through `to_string()`, `to_json`, `from_json`, and `validate()` (a bool needs no range check, but the serialization round-trip must carry it). Default `true` preserves the existing "every registered metric every batch" contract exactly.

**Why default-true:** the module's ethos is harden, not surprise; change-detection is an optimization a consumer opts into, not a silently changed delivery contract.

### D2. Change detection via a per-recording-unit generation counter

Each recording unit carries a monotonic generation counter that increments on every mutation, sampled only on the harvest cold path:

- MultiThreaded sharded instruments (`ShardedScalar` and the seqlock slot banks): each `alignas(64)` shard (and the fallback cell) gains `std::atomic<std::uint64_t> generation`, bumped with `fetch_add(1, std::memory_order_relaxed)` on the same cache line the recording already writes.
- SingleThreaded instruments: the single cell gains a plain `std::uint64_t generation`, incremented on each record.
- `SlotMeta` gains `std::uint64_t last_generation` (registry-owned, plain, mutated only under `registry_mutex_`), seeded with `detail::unpublished_generation` (a `UINT64_MAX` sentinel) so a freshly created instrument is published once even before it records anything.
- `StateGauge<MultiThreaded>` reuses its existing seqlock `seq` (already a `std::uint64_t` that advances on every `set`) as its generation signal instead of adding a new counter, since its writers are already serialized by a spinlock; `StateStorage<MultiThreaded>::generation()` returns `shard_.seq`.

At publish (`snapshot_locked`, already under `registry_mutex_`), the provider computes the instrument's aggregate generation (sum of shard generations via relaxed loads), compares it to `SlotMeta::last_generation`, and only when it differs materializes the `MetricRecord`, increments `record_count`, and updates `last_generation`. A generation that races a concurrent `record()` is seen in this batch or the next — the same guarantee the value itself already has.

**Hot-path cost:** one relaxed `fetch_add` (or a plain increment on single-threaded cells) to a line the thread already owns; measured ~2-3 ns on the scalar paths (`st_inc` ~2.4 ns, `mt_inc` ~8.8 ns, `gauge_add` ~8.8 ns, `gauge_set` ~11.2 ns). The Release latency gates are raised to the new measured medians with margin; see Risks. **Harvest cost:** O(shards) relaxed loads per occupied slot, which the harvest already performs for the value.

**Why a generation counter and not value equality:** a gauge can `add` then `sub` back to its prior value, and a `ResetOnRead` instrument's window resets to zero after every harvest; a raw value comparison would either miss those changes or misreport them. A monotonic generation is uniform across every kind and reset mode.

**Alternative (reuse the seqlock `seq` for the three seqlock instruments):** zero new hot-path state there, but forces per-kind special-casing at publish and leaves the scalar kinds without a signal. Rejected for uniformity.

### D3. Occupied-slot list for O(occupied) harvest

`MetricProvider` keeps a compact `std::uint32_t occupied_[...]` index array plus `occupied_count_`, sized to `record_capacity_`. Publication appends the slot's flat index on creation (under `registry_mutex_`); the destructor and `snapshot_locked` read it under the same mutex, so the list is plain (no atomics). Record ordering is preserved by appending in slot order. `snapshot_locked` iterates `occupied_[0..occupied_count_)` instead of scanning every pool slot.

**Why a flat index array and not a per-pool free list:** the harvest already walks all kinds in one pass; a single ordered array keeps the delivered record order identical to today's, which is an observable contract the JSON-file sink and downstream readers rely on.

### D4. Per-batch omitted accounting

Add `std::uint32_t omitted_count{0}` to `MetricBatchSnapshot` (additive; `record_count` already equals the published count). It is set by `snapshot_locked` to `occupied_count_ - record_count` when change-detection is active, and to `0` when `publish_unchanged` is `true`. It round-trips through `to_string`/`to_json`/`from_json` and is emitted by the JSON-file sink as an additive top-level field, consistent with the "additive fields only" sink rule.

**Why on the batch and not only on the provider:** the sink/history path is the natural place per-batch accounting belongs, and it keeps the operator-visible number in the same artifact as the records it describes.

### D5. (Measured) Boundary-table footprint and first-touch latency — deferred

Measured on this machine (`-O2`): the lazy `boundary_master` (8 MiB, `2^20` doubles) costs **~7.3 ms** of `std::pow` on first touch, and the table is demand-paged so a lower-scale user touches only a fraction of the 8 MiB RSS. The first touch already happens on the cold path (first `ExponentialHistogram` construction warms it via `bucket_lower_edge(0, scale)`), so it is a one-time creation cost, not a recording cost.

The "smaller master + per-scale correction" option was measured and **rejected**: a 14-bit master (`2^14` entries) reconstructed via `master14[r >> 6] * fine[r & 63]` changes **41.5%** of scale-20 edges by up to ~3.7 ulp, because `2^(a+b) = 2^a * 2^b` is not exact in floating point. That violates the "exact, representable lower edge" contract (`exponential_index`'s boundary correction depends on it), so it does not win on the "without changing emitted bucket edges" criterion.

Decision: **defer**. The measured 7.3 ms one-time creation cost and 8 MiB demand-paged RSS are acceptable; the only edge-preserving alternative (background warm) merely moves the same one-time cost from first histogram creation to provider startup without reducing RSS. No change to `boundary_master` in this change.

## Risks / Trade-offs

- **[Generation wrap]** a 64-bit relaxed counter cannot realistically wrap, but a wrap would alias `last_generation`. → Mitigation: 64-bit counters; document that aliasing requires 2^64 mutations.
- **[Omitted-accounting drift]** `occupied_count_ - record_count` must equal the number skipped; if a slot is destroyed between publish and read the accounting could drift. → Mitigation: destruction also runs under `registry_mutex_`; the snapshot and the occupied list are both mutated only there.
- **[Latency gate]** the relaxed generation `fetch_add` is on the hot path, adding ~2-3 ns to the scalar recording paths. → Mitigation: the Release latency gates (`st_inc`/`mt_inc`/`gauge_set`/`gauge_add`) were raised to the new measured medians with ~35% margin and re-verified; the recording path stays wait-free/lock-free with no allocation and no cross-core contention. This is the measured cost of a uniform, race-free change signal.
- **[CCN gate]** `snapshot_locked` gains the generation comparison. → Mitigation: keep it a small helper; re-run `nexigen_complexity_gate`.

## Migration Plan

1. Add `publish_unchanged` to the config and thread it through serialization + `validate()`; tests for the round-trip.
2. Add the occupied list and switch `snapshot_locked` to iterate it; verify delivered record set/order is byte-identical (behavior-neutral step).
3. Add the generation counter to the storage primitives and the `SlotMeta::last_generation` + comparison in `snapshot_locked`; add the `omitted_count` batch field and serialization.
4. Tests: change-detection scenarios (omit/publish/counts/default/lock-preserved), occupied-harvest equivalence, TSan for the racing generation.
5. (Optional) boundary-table reduction behind a measured before/after.
6. Full matrix: Debug/Release/ASan/TSan, `nexigen_complexity_gate`, `graphify update .`, `openspec validate`.

Rollback: `publish_unchanged` defaults to `true`, so disabling the flag restores the old behavior at runtime; the occupied list and generation counter are internal and invisible to consumers.
