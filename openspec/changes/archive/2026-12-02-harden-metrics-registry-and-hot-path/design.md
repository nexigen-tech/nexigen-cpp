# Design

## Context

See `proposal.md` — Why. Measured facts that shape the approach (default configuration):

- `sizeof(Meter) = 264` while `detail::max_meter_size = 256`; the meter arena is `align_up(16 * 256) = 4096` and each meter consumes `align_up(264) = 320`, so only 12 of 16 meters fit.
- The current constructor builds `capacities[6]` in the order Counter, Gauge, State, Statistics, Explicit, Exponential but indexes `pools_` by `kind_index` in the enum order Counter, Gauge, Statistics, Explicit, Exponential, State. Measured result: 16/32 statistics, 8/16 states, 32/16 explicit, 16/8 exponential.
- `sizeof(MetricRecord) = 4456`, `sizeof(MetricFrame) = 4488`; the default 200-record harvest buffer is 891 200 B.
- Sharded instruments already use 32 exclusive 64-byte slots plus one fallback cell (`shard_count = 33`) with relaxed atomics on the recording path; stats and histograms add a seqlock (`seq` odd announce with `seq_cst`, even publish with `release`, reader `acquire` + `atomic_signal_fence`).
- Constraints: C++23, `-fno-exceptions`, `-fno-rtti`, no allocation on recording or harvest, `alignas(64)` slots, `MetricProvider` pre-allocates one aligned block.

## Goals / Non-Goals

**Goals:**

- Every configured capacity is honored exactly, and every instrument plus `Meter` fits its declared size bound.
- Configurations that cannot be allocated are rejected before memory is reserved.
- `Gauge::add/sub` are well-defined for the full `std::int64_t` range without changing the hot-path cost.
- Exponential histograms report configured and effective scale and recover the configured resolution after a reset.
- Diagnostic JSON never consumes a reset window; JSON-file records carry the complete payload.
- The daemon aggregator never silently replaces another key.
- Sink I/O no longer runs under the registry lock.

**Non-Goals:**

- Removing the instrument boilerplate, unifying the three renderers, or introducing `SeqLockBank`/`InstrumentFacade` (Change 2).
- Change-detection publishing, occupied-slot harvesting, `to_chars` in Prometheus, lazy boundary-table generation (Change 3).
- Changing wire formats, transport, or the instrument recording APIs.

## Decisions

### D1. One kind descriptor table in enum order

Replace the parallel mappings with one `constexpr std::array<KindInfo, 6>` indexed by `static_cast<std::size_t>(MetricKind)`:

```text
KindInfo { std::size_t object_size; std::uint32_t MetricProviderConfig::*capacity; }
Counter               -> { max_counter_size,               &max_counters }
Gauge                 -> { max_gauge_size,                 &max_gauges }
DescriptiveStatistics -> { max_statistics_size,            &max_statistics }
ExplicitHistogram     -> { max_explicit_histogram_size,    &max_explicit_histograms }
ExponentialHistogram  -> { max_exponential_histogram_size, &max_exponential_histograms }
State                 -> { max_state_size,                 &max_states }
```

`kind_index(kind)` becomes `static_cast<std::size_t>(kind)`; `kind_object_size` and the capacities read the same row. A `static_assert` pins `kind_count` to `static_cast<std::size_t>(MetricKind::State) + 1`. `detail::slot_kind_index` keeps its own table but gets a `static_assert` on size; it is an independent thread-slot space, not a capacity map.

Raise `max_meter_size` to `align_up(sizeof(Meter)) = 320` and add `static_assert(sizeof(Meter) <= detail::max_meter_size)` in `meter.hpp`, mirroring the instrument asserts. Alternative: allocate a separate meter arena not sized by `max_meter_size`; rejected because the single-block ledger is the established invariant.

### D2. Configuration validation before allocation

`MetricProviderConfig::validate()` returns `core::Status` and checks:

- each capacity is at most `max_instruments_per_kind = 65 536`;
- the record total (`sum(capacity)`) is computed with checked addition and stays within `std::uint32_t`;
- the computed block size is computed with checked `size_t` arithmetic and stays within `max_registry_block_bytes = 1 GiB`.

The provider calls `validate()` as the first line of the owning constructor. On failure it stores the error in `startup_error_`, leaves `block_` null, `pools_` zeroed, and does not start the worker; `get_meter`/`create_instrument` return `NotInitialized`, `startup_status()` returns the failure, and the destructor is null-safe. Alternative: a `Status`-returning `create()` factory — deferred to Change 2 because it changes the public construction API; the invalid-state path keeps the existing constructor contract.

### D3. Gauge add/sub are modular for `int64`

For `std::int64_t`:

- `SingleThreaded` storage adds/subtracts through `std::bit_cast` to `std::uint64_t`, performs unsigned arithmetic, and bit-casts back, so no signed overflow is evaluated.
- `MultiThreaded` storage uses `fetch_add`/`fetch_sub` on `std::atomic<std::int64_t>`; C++20 defines signed atomic arithmetic on the two's-complement representation with no undefined result.
- `double` keeps ordinary `+`/`-`.

`sub` gets a real subtract path instead of `add(-delta)`, fixing `INT64_MIN`. The hot path remains one relaxed RMW; `ShardedScalar` gains `sub(ValueType)` with the same code shape as `add`.

### D4. Histogram snapshots carry both scales; reset restores the configured scale

`HistogramSnapshot` gains `std::int32_t configured_scale{0}` next to `effective_scale`. `ExponentialHistogram::read()` sets it from `scale_`; explicit histograms leave it `0`.

On a `ResetOnRead` clear, the exponential bank's `base_index` returns to `unanchored` and its `effective_scale` is set back to the instrument's `scale_`:

- `SingleThreaded`: after `cell_.clear()`, store `scale_` into `cell_.effective_scale`.
- `MultiThreaded`: `merge_slot` clears the taken bank and then stores `scale_` into that bank's `effective_scale`.
- The shared fallback bank stays at fixed scale 0 by design; it never coarsens.

Alternative: restore only at the next record — rejected because the next snapshot would report a stale effective scale.

### D5. Coarsening in one computed step

`apply_to_bank` currently retries up to 64 coarsen steps and each step allocates a 2 KiB stack array. Replace the loop with:

1. Compute the required number of halvings `k` from the current scale, base, and out-of-window index (k ≤ 20).
2. Call `coarsen_to(lowest_index, k)`: one pass over the 256 atomic buckets computing `position = floor_div_pow2(index, k) - floor_div_pow2(new_base, ...)`, folding out-of-window buckets into the edge buckets, then storing `effective_scale = scale - k`.
3. One 2 KiB local scratch array is used for that single pass; no loop of passes, no repeated anchoring.

The worst case drops from up to 64 × 256 bucket operations to at most 256. The hot path still performs one coarsening event only when the first sample of a new range requires it; the steady state is unchanged. The Release latency gate gains a wide-range case that forces coarsening.

### D6. Statistics diagnostic JSON is non-consuming

`to_json(DescriptiveStatistics)` uses `observe_state()` and loads `ignored_`/`dropped_`, matching Counter/Gauge/State. `read()`, `snapshot()`, and `harvest_thunk` continue to consume a `ResetOnRead` window. This removes the only place where serialization changed observable state.

### D7. JSON-file sink schema is additive and complete

Keep the existing flat fields (`meter`, `version`, `metric`, `unit`, `kind`, `access`, `reset`, payload) and add:

- `concurrency` to every record;
- `ignored_samples` and `dropped_samples` to statistics records;
- `ignored_samples`, `zero_count`, `configured_scale`, `effective_scale`, `bucket_count`, `buckets_lower[]`, `buckets_count[]` to histogram records.

`detail::json_scratch_capacity` grows from 16 KiB to 64 KiB so a complete histogram record fits; a batch that still exceeds it keeps the documented whole-batch discard and `discarded_batches_` count. The sink stays allocation-free on `on_event` (the scratch is a fixed member). Alternative: one line per record — rejected because the one-line-per-batch contract is already published.

### D8. Aggregator rejects new keys when full

`MetricAggregator::update` checks the table before inserting: a full table returns `false` and increments `overflow_`; an existing key still overwrites. Add `overflow()` and extend `to_string()` with `capacity`, `size`, and `overflow`. Alternative: LRU eviction — rejected because it silently changes which series disappear and costs a second index.

### D9. Delivery outside the registry lock

Split the current `harvest_mutex_` responsibilities:

- `registry_mutex_` (renamed from `harvest_mutex_`) protects slot publication, meter creation, and the record snapshot. `get_meter`/`create_instrument` take it; the hot paths never do.
- `delivery_mutex_` serializes collection and sink delivery. `collect_now` takes `delivery_mutex_`, then `registry_mutex_` only for the snapshot, releases the registry lock, calls `binding_.on_event`, then releases the delivery lock. The background harvester follows the same path.
- Lock order is `delivery_mutex_` → `registry_mutex_`; creation takes only `registry_mutex_`, so there is no inverse order and no deadlock.
- One record buffer is sufficient because collections serialize on `delivery_mutex_`; two overlapping collects produce two sequential batches, neither refilling an in-flight buffer. This also removes the proposal's earlier second-buffer memory cost.

No new atomics are introduced. The instrument `std::memory_order` choices are unchanged (relaxed shards; `seq_cst` announce, `release` publish, `acquire` read for the seqlocks).

### D10. Memory layout after the change

- `Meter`: 264 B object, 320 B slot stride, `alignas(8)` object inside a 64-byte-aligned arena.
- `MetricRecord`: 4456 B; `MetricFrame`: 4488 B; default 200-record buffer: 891 200 B.
- Default registry arenas after the fix: counters 64×2560, gauges 64×2560, statistics 32×8192, explicit 16×49152, exponential 8×147456, state 16×256; meters 16×320; record buffer 200×4456. The block shrinks by roughly 1.7 MiB versus the misassigned layout while honoring the configured limits.
- Sharded scalar: 33 × 64 B cells per instrument, unchanged. Stats/Histogram/Exponential slots keep their double banks and seqlock fields, unchanged.
- JSON sink scratch: 64 KiB per sink (was 16 KiB).

## Risks / Trade-offs

- **Capacity behavior change**: callers that relied on the old over-capacity see `BufferFull` at the configured limit; the proposal marks it BREAKING and the release note must name the affected kinds.
- **Coarsening rewrite**: the one-pass math must preserve exact totals; property tests compare bucket totals plus zeros against accepted samples over wide ranges and repeated resets.
- **Reset restores scale**: a window that coarsened now returns to the configured resolution; snapshots after reset report the configured scale, which changes the `effective_scale` series. This is the intended fix, not a regression.
- **Delivery mutex**: concurrent `collect_now` calls serialize (they already serialized on the registry mutex); creation no longer blocks on sink I/O. A misbehaving sink can still stall collection, but not instrument creation.
- **JSON scratch**: 64 KiB covers a single complete histogram record and several records; a batch of many histograms can still be discarded whole, and the existing counter keeps the loss visible.
- **Config maximums**: the 65 536-per-kind and 1 GiB block ceilings may reject configurations that previously "worked" only because capacities were misapplied; they are documented constants.

## Migration Plan

1. Kind table + `Meter` bound + capacity tests (P0).
2. Config validation and invalid-state provider.
3. Gauge add/sub full-range semantics and tests.
4. Exponential histogram configured scale, reset recovery, one-pass coarsening, latency gate.
5. Statistics JSON non-consuming.
6. JSON sink schema and scratch.
7. Aggregator overflow.
8. Delivery/registry lock split.
9. Full Debug/Release/ASan/TSan matrix, complexity gate, `openspec validate --strict`.

Rollback: each step is independent; the capacity fix and the schema additions are the only user-visible behavior changes, and both are covered by tests before the next step.
