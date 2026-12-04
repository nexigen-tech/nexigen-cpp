# nexigen::metrics — implementation fragments

Raw material for `docs/metrics.md`. Facts, snippets and file:line anchors, not prose.
Audience for the derived article: a library user who knows C++23 but not this repo.

## Inventory

| Area | Files | Lines |
|---|---|---|
| Policy vocabulary | `include/nexigen/metrics/{access,concurrency,reset}_policy.hpp`, `metric_kind.hpp` | ~250 |
| Factory + registry | `meter.hpp` (346), `metric_provider.hpp` (652), `metric_provider_config.hpp` (139) | ~1.1k |
| Instruments | `counter.hpp` (396), `gauge.hpp` (463), `state_gauge.hpp` (538) | ~1.4k |
| Statistics | `descriptive_statistics.hpp` (567), `detail/welford.hpp` (118) | ~700 |
| Histograms | `explicit_histogram.hpp` (738), `exponential_histogram.hpp` (1160) | ~1.9k |
| Shared storage | `detail/{sharded_scalar,thread_slot,seq_lock_bank,registry_slot,layout,change_detection}.hpp` | ~600 |
| Snapshots | `metric_{record,batch_snapshot,identity,value}.hpp`, `{scalar,state}_value.hpp`, `{histogram,statistics}_snapshot.hpp` | ~1k |
| Sinks | `{null,console,json_file,composite,iceoryx2}_metric_sink*.hpp` | ~1.1k |
| Cold paths | `src/metrics/{provider,prometheus_render,snapshot_format,metrics_settings}.cpp` | ~1.8k |
| Daemon | `tools/nexigen-metricsd/main.cpp`, `metric_daemon_config.hpp` | ~470 |
| Examples | `examples/metrics/*.cpp` (5 programs) | ~1.3k |

## Invariants with evidence

- **One creation path.** Instruments take `const MeterPasskey&`; the ctor is private and
  only `Meter` is a friend (`counter.hpp:303`, `meter.hpp:51`). `Meter` ctor is private,
  only `MetricProvider` is a friend (`meter.hpp:292`). Tests pin
  `static_assert(!std::is_constructible_v<...>)`.
- **One allocation, ever.** Provider allocates one `operator new(total, align_val_t{64})`
  block (`provider.cpp:94`); meters/instruments/records/occupied list all point inside it.
  Creation and harvest are verified zero-allocation.
- **Handles are borrowed.** `core::Result<T*>` into the block; valid until provider
  destruction (`meter.hpp:11-13`). Meters are non-copyable/non-movable.
- **Recording never takes a lock.** Registry mutex is only in creation/harvest
  (`provider.cpp:225`, `:352`). Instrument recording paths are `noexcept` and plain
  loads/atomics.
- **Per-kind thread slots.** 32 exclusive + 1 fallback; index acquired once per
  (thread, kind) from a relaxed counter, never recycled (`thread_slot.hpp:80-91`).
- **Counter/gauge exact at any thread count.** Sharded scalar aggregates all 33 cells;
  `ResetOnRead` uses `exchange` per cell (`sharded_scalar.hpp:111-122`).
- **Statistics drops beyond 32 threads.** Welford is single-writer, so the shared
  fallback cannot be merged; `record()` increments `dropped_` instead
  (`descriptive_statistics.hpp:227-230`).
- **Window exactly-once.** `SeqLockBank::take` swaps the active bank *before* the
  handshake, then reads/clears the taken bank under a stable even sequence; a stalled
  slot is deferred with contents untouched (`seq_lock_bank.hpp:118-139`).
- **Bounded handshake.** 64 attempts (`seq_lock_bank.hpp:34`); failure returns an empty
  value rather than tearing or losing the window.
- **Change detection is opt-in and sticky.** `publish_unchanged=false` sets a
  process-wide atomic OR once (`provider.cpp:77-79`, `change_detection.hpp:26`);
  generation bumps are skipped entirely when it is false. First publish always happens
  because `last_generation` starts at `UINT64_MAX` (`registry_slot.hpp:18`).
- **Invalid config never throws.** Constructor records `startup_error_` and returns;
  control plane then reports `NotInitialized` (`provider.cpp:80-91`).
- **Seal semantics.** `quiesce()` joins the worker, final `collect_now()`, `flush()`,
  emits `Quiesced`, sets `sealed_`; destructor skips a second drain; the block stays
  alive, so old handles remain memory-safe (`provider.cpp:534-558`, header `:239-254`).
- **Lock order.** delivery → registry (`metric_provider.hpp:443-447`); a blocking sink
  delays collection, not instrument/meter creation.
- **Timestamp is two-clocks.** Batch stamp is canonical/monotonic; `utc_ns` is resolved
  through `TimeBaseClock::utc_from_canonical`; `utc_resolved=false` means "absent", not
  epoch (`provider.cpp:440-452`, `metric_batch_snapshot.hpp:33-37`).
- **JSONL writes are fixed-scratch.** A line that does not fit is discarded whole and
  counted (`json_file_metric_sink.hpp:170-177`); `flush()` is `fsync`.
- **Gauge double keeps its JSON type.** `5.0` would render as `5` via `to_chars`; the
  sink appends `.0` when no `.`/`e`/`E` is present (`json_file_metric_sink.hpp:228-240`).
- **Console lines truncate at 512 bytes, silently** (`console_metric_sink.hpp:147-158`).
- **State read borrows thread-local scratch** reused by the next `read()` on the same
  thread (`state_gauge.hpp:362-371`).

## Snippets (canonical, trim on use)

### Thread slot per kind
```cpp
// include/nexigen/metrics/detail/thread_slot.hpp:80
[[nodiscard]] inline std::uint8_t thread_slot(MetricKind kind) noexcept {
    static std::array<std::atomic<std::uint32_t>, slot_kind_count> counters{};
    static thread_local std::array<std::uint8_t, slot_kind_count> slots{};
    static thread_local std::array<bool, slot_kind_count> assigned{};
    const std::size_t index = slot_kind_index(kind);
    if (!assigned[index]) {
        const std::uint32_t raw = counters[index].fetch_add(1U, std::memory_order_relaxed);
        slots[index] = raw < max_thread_slots ? static_cast<std::uint8_t>(raw) : fallback_slot;
        assigned[index] = true;
    }
    return slots[index];
}
```

### Gauge set = reassign, not delta
```cpp
// include/nexigen/metrics/detail/sharded_scalar.hpp:137
void assign(ValueType value) noexcept {
    shards_[0].value.store(value, std::memory_order_relaxed);
    for (std::size_t i = 1; i < shard_count; ++i) {
        shards_[i].value.store(ValueType{}, std::memory_order_relaxed);
    }
    if (change_detection_active.load(std::memory_order_relaxed)) {
        shards_[0].generation.fetch_add(1U, std::memory_order_relaxed);
    }
}
```

### State seqlock reader
```cpp
// include/nexigen/metrics/state_gauge.hpp:228
for (;;) {
    const std::uint64_t s = shard_.seq.load(std::memory_order_acquire);
    if ((s & 1U) != 0U) {
        continue; // a writer is mid-update: retry
    }
    std::size_t len = 0;
    while (len <= max_state_length) {
        const char c = shard_.value[len].load(std::memory_order_relaxed);
        dst[len] = c;
        if (c == '\0') { break; }
        ++len;
    }
    std::atomic_signal_fence(std::memory_order_acq_rel);
    if (shard_.seq.load(std::memory_order_acquire) == s) {
        return len;
    }
}
```

### Chan merge
```cpp
// include/nexigen/metrics/detail/welford.hpp:98
out.count = a.count + b.count;
const double n = static_cast<double>(out.count);
const double delta = b.mean - a.mean;
out.mean = a.mean + delta * (static_cast<double>(b.count) / n);
out.m2 = a.m2 + b.m2 +
         delta * delta * (static_cast<double>(a.count) * static_cast<double>(b.count) / n);
```

### Exponential index (no log/pow per record)
```cpp
// include/nexigen/metrics/exponential_histogram.hpp:165
const std::int64_t exponent = static_cast<std::int64_t>((bits >> 52U) & 0x7FFU) - 1023;
const double m = static_cast<double>(bits & ((1ULL << 52U) - 1ULL)) * 0x1p-52;
// 8-bit log2 table + quadratic residual, then <= 4 exact-boundary corrections
std::int64_t index = (exponent << scale) + static_cast<std::int64_t>(approx < 0.0 ? approx - 1.0 : approx);
```

### Explicit bucket search
```cpp
// include/nexigen/metrics/explicit_histogram.hpp:526
std::size_t bucket_of(double value) const noexcept {
    std::size_t low = 0;
    std::size_t high = bound_count_;
    while (low < high) {
        const std::size_t mid = low + (high - low) / 2U;
        if (value <= bounds_[mid]) { high = mid; } else { low = mid + 1U; }
    }
    return low;
}
```

### Harvest + change detection
```cpp
// src/metrics/provider.cpp:415
if (detect) {
    const std::uint64_t generation =
        meta.generation != nullptr ? meta.generation(meta.object) : 0U;
    if (generation == meta.last_generation) {
        ++omitted;
        continue;
    }
    meta.last_generation = generation;
}
```

### Lock order in collect_now
```cpp
// src/metrics/provider.cpp:344
std::lock_guard<std::mutex> delivery(delivery_mutex_);
MetricBatchSnapshot batch{};
core::Status status{};
{
    std::lock_guard<std::mutex> registry(registry_mutex_);
    status = snapshot_locked(batch);
}
if (status && binding_.on_event != nullptr) {
    status = binding_.on_event(binding_.self, batch);
}
```

## Numbers

- Defaults: `max_meters=16`, counters 64, gauges 64, states 16, statistics 32,
  explicit 16, exponential 8 (`metric_provider_config.hpp:33-39`). Record capacity is
  their sum (216). Guide quotes ≈3.3 MiB total.
- Per-kind object bounds: counter/gauge 2560 B, state 256 B, statistics 8192 B,
  explicit 49152 B, exponential 147456 B, meter 320 B (`detail/layout.hpp:19-36`).
- Registry ceiling 1 GiB, per-kind capacity ceiling 65536
  (`metric_provider_config.hpp:50`, `layout.hpp:42`).
- Name/unit/state length 63; snapshot buckets 256 (`metric_identity.hpp:21,30,37`).
- Explicit bounds 64 (`explicit_histogram.hpp:56`), exponential buckets 256, scale 0–20
  (`exponential_histogram.hpp:64,70`), fallback window base −128 (`:81`).
- Latency median gates (Release, guide): st inc 2 ns, mt inc 6 ns, gauge add 6 ns,
  gauge set 8 ns, stats 25 ns, histograms 15 ns.

## Observed runs (build-release, 2026-12-04)

- `ex_counters_and_gauges`: 4×250k MT increments → exactly 1,000,000; ResetOnRead polls
  5 → 0 → 3.
- `ex_histograms`: same 200k samples through both families; explicit p50 9.5 / p90 238 /
  p99 480; exponential configured scale 10 **coarsened to effective scale 3**, p50 9.9;
  exponential counted 12,301 exact zeros separately.
- `ex_metric_provider_and_sinks`: JSONL line keys
  `timestamp, mono_ns, boot, app, omitted_count, records`; records carry flat
  `meter/version/metric/kind/concurrency/access/reset` + payload; double gauge rendered
  `200000.0`.

## Contradictions found in existing docs (do not copy)

`docs/metrics-guide.md` and `README.md` still say `MetricProvider_config`; the real type
is `MetricProviderConfig`. The guide also describes MT `Gauge::set(v)` as
`fetch_add(v - Σshards)`, but the code now *reassigns* the aggregate
(`sharded_scalar.hpp:137`, comment cites the check-then-act bug). Document the code.

## Open points for the article

- Explain passkey without claiming runtime cost (it is a stateless tag).
- Explain why console truncation is acceptable but JSONL overflow is returned as
  `BufferFull` (one is a human view, the other a data record).
- Say explicitly that `Readable` does not make a `SingleThreaded` instrument safe to
  harvest concurrently.
- Say that `find_metric` consumes a `ResetOnRead` window, like `read()`.
