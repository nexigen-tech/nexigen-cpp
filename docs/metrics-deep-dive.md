# A deep dive into `nexigen::metrics`

`nexigen::metrics` is a C++23 metrics library: it turns measurements your code
already makes — event counts, queue depths, latencies, modes — into snapshots
that a background thread exports to files, terminals or shared memory. Its
single defining constraint is that recording a measurement must
cost almost nothing: no heap allocation, no lock, no system call, no text
formatting. Everything expensive is moved to a cold path that runs off the
application's critical threads.

This article is for a C++ systems programmer who knows atomics, lock-free
programming and latency budgets, but has not met this library. It explains the
design from the outside in, grounds every concept, and calls out the traps. It
assumes a C++23 toolchain and the standard-library pieces the code leans on —
concepts, `std::jthread`, `std::to_chars`, atomics — and that the project is
built with `-fno-exceptions` always and RTTI following the build mode (COM-free
`-fno-rtti`; COM-on `-frtti` for every TU through `nexigen_options`, ADR 0048);
production code never uses RTTI constructs and is checked by
`cmake/check_rtti_policy.py` (tests may opt in only for ABI pins).

A shorter, recipe-oriented companion is [`metrics-guide.md`](metrics-guide.md);
the library-user walkthrough is [`metrics.md`](metrics.md).

## 1. What a metrics library is for

Telemetry is the code's self-reporting. In a running system you want to answer
questions like: how many frames did we drop, what is the queue depth right now,
what does the tail latency look like, which mode is the controller in. Each
answer is a *metric*: a stable identity (a name, an owner, a unit) plus a value
that changes over time.

A metrics library splits that into three jobs:

* **recording** — turning one observation into a stored number (hot path);
* **harvesting** — periodically reading the stored numbers into a snapshot;
* **exporting** — serializing snapshots to a sink: a line, a file, a socket.

The art is that the first job must be nearly free, because it runs on the
application's real-time or throughput-critical threads, while the last two can
be slow because they run on a dedicated worker. Terminology used throughout:

| Term | Meaning |
|---|---|
| instrument | the thing you write to: a counter, a gauge, a histogram |
| sample / observation | one value handed to an instrument (`record(42.0)`) |
| window | the set of observations since the previous harvest |
| harvest | one pass that reads instruments into a batch |
| batch | the snapshot handed to a sink: stamp + records |
| sink | a consumer of batches (file, console, transport) |
| cardinality | how many distinct identities you create — bounded here |

The library is opinionated about cardinality: it is fixed at startup, because a
bounded, pre-allocated registry is what lets the hot path avoid allocation.

## 2. A first pipeline, end to end

Here is a complete program. It creates one provider, one meter, one counter,
records an event, and lets the provider's background thread print it.

```cpp
#include <chrono>
#include <nexigen/metrics/console_metric_sink.hpp>
#include <nexigen/metrics/metric_provider.hpp>

namespace metrics = nexigen::metrics;

int main() {
    metrics::ConsoleMetricSink sink;                 // prints batches to stdout
    metrics::ValidatedMetricProviderConfig::Builder config_builder;
    config_builder.set_collect_interval(std::chrono::nanoseconds{50'000'000}); // 50 ms
    const auto config = config_builder.build();
    if (!config) { return 1; }
    metrics::MetricProvider provider{*config, sink}; // owns everything

    if (!provider.startup_status()) {               // constructor never throws
        return 1;
    }

    const auto meter = provider.get_meter("engine", "1.2.0");
    if (!meter) {
        return 1;
    }

    const auto events = (*meter)->create_counter<
        metrics::ConcurrencyPolicy::MultiThreaded,
        metrics::AccessPolicy::Readable,
        metrics::ResetPolicy::Cumulative>("events", "1");
    if (!events) {
        return 1;
    }

    (*events)->inc();                               // the hot path
}
```

Before unpacking it, two project-wide conventions need grounding, because they
appear in every snippet.

**`core::Result<T>` and `core::Status`.** The whole library is compiled with
exceptions disabled, so failure is a value, not a throw. A `Result<T>` holds
either a `T` or an `ErrorCode`; test it with `has_value()` (or the explicit
`bool`), recover the value with `*result`, and read the error with `.error()`.
`Status` is the void form — success or an `ErrorCode`. Never call `.value()`,
which aborts in some builds.

```cpp
const auto meter = provider.get_meter("engine", "1.2.0");
if (!meter) {
    std::fprintf(stderr, "get_meter: %s\n", core::to_string(meter.error()).c_str());
    return 1;
}
```

**`-fno-exceptions`; RTTI follows the build mode.** Instruments and sinks are
plain types. The provider type-erases sinks into function pointers rather than
virtual methods, and instruments are addressed by a tag enum rather than
dynamic dispatch.

Now the pipeline. `MetricProvider` is the root: it owns the registry of
instruments, the reusable harvest buffer and the background harvester thread.
There is exactly one per process. `get_meter("engine", "1.2.0")` returns a
`Meter` — the identity under which instruments are published. A meter is the
only object that can create instruments, which is why `create_counter` is
called on `(*meter)`, the `Meter*` inside the result.

## 3. The shape of the system

The module is a small set of headers. This map is enough to navigate the rest.

| Piece | Headers | Role |
|---|---|---|
| Policy vocabulary | `policy_enums.hpp` | the compile-time knobs every instrument is templated on |
| Factory and registry | `meter.hpp`, `metric_provider.hpp` | the only creation path |
| Instruments | `counter.hpp`, `gauge.hpp`, `state_gauge.hpp`, `observable_counter.hpp`, `descriptive_statistics.hpp`, `explicit_histogram.hpp`, `exponential_histogram.hpp` | the recording surface |
| Labels and gaps | `contracts/metric_labels.hpp`, `metric_validity.hpp`, `metric_gap_reason.hpp` | bounded labels, validity and gap metadata |
| Snapshots | `metric_snapshot.hpp` and friends | fixed-size, trivially copyable values |
| Sinks | `null_`, `console_`, `json_file_`, `composite_metric_sink.hpp` | cold-path consumers |
| Cross-process | `metric_frame.hpp`, `iceoryx2_metric_sink.hpp` | one POD frame per record |
| Configuration | `metric_provider_config.hpp`, `metrics_settings.hpp` | startup and settings loaders |
| Daemon | `tools/nexigen-metricsd` | quota-bounded JSON-lines history |

Three structural ideas recur:

**One allocation, everything inside it.** The provider allocates a single
64-byte-aligned block in its constructor and carves the meter table, the
per-kind instrument arenas, the slot metadata, the record buffer and the
occupancy list out of it. Creating a meter or an instrument, recording and
harvesting never touch the heap, and registry traversal is contiguous.

**Identity is baked in, not looked up.** Every record carries the meter name
and version, the metric name and the unit as inline `char[64]` buffers. Those
strings are copied once at creation; the hot path never resolves a name.

**Handles are borrowed.** Creation returns a raw pointer into that block. It is
stable and memory-safe until the provider is destroyed — including after
shutdown begins, when the provider is *sealed*: recording still writes into the
still-allocated cells and is simply never harvested again, while the control
plane (`get_meter`, `collect_now`, `flush`) returns `NotInitialized`. A pointer
used after the provider's destructor is a lifetime violation, not a leak.

The policy enums (`ConcurrencyPolicy`, `AccessPolicy`, `ResetPolicy`) are
template parameters because they change an instrument's *layout*, not just its
behaviour. That is the topic of the next three sections.

## 4. The hot/cold boundary

| Hot path | Cold path |
|---|---|
| `inc()`, `add()`, `sub()`, `set()`, `record()`, `observe()` | `get_meter()`, `create_*()` |
| one memory write per sample | `read()`, `snapshot()`, `collect_now()` |
| no allocation, no lock, no syscall, no formatting | `to_string()`, JSON, file I/O, `fsync` |
| counters/gauges wait-free on MT shards; statistics/histograms bounded and allocation-free | may take the registry mutex or the sink lock |

A record does not build a metric. It moves a counter in a pre-allocated cell.
The identity, the policy classification and (for histograms) the bucket layout
are fixed at creation and copied at harvest. That is why this is legal on a
real-time thread:

```cpp
// Recording: one relaxed fetch_add on the caller's own cache line.
(*events)->inc();
(*latency)->record(static_cast<double>(duration_ns));
```

and this is not:

```cpp
// Cold path only: allocates and formats.
std::printf("%s\n", (*events)->to_string().c_str());
```

The reference machine's Release median gates put the cost in perspective: about
2 ns for a single-threaded increment, 6 ns for a multi-threaded increment or
gauge `add`, 8 ns for a multi-threaded gauge `set`, 25 ns for a statistics
record, and 15 ns for a histogram record. Medians, not worst cases — but they
fix the order of magnitude the design targets.

The rule extends into sinks. A sink runs on the harvester thread (or on the
caller of `collect_now()`), not on your producer, but it still must not
allocate or block: `on_event()` receives a borrowed batch that is only valid
for the duration of the call.

## 5. Concurrency: 33 shards instead of a mutex

The core question a metrics library must answer is how many threads can record
without paying for a lock. This one answers it with sharding.

A `MultiThreaded` counter or gauge owns 33 cache-line-aligned cells: 32
exclusive per-thread shards plus one shared fallback. Each thread's shard index
is assigned once per instrument *kind* from a relaxed atomic counter and kept
in `thread_local` storage; it is never recycled.

```cpp
// include/nexigen/metrics/thread_slot.hpp:80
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

Because the index is per kind, thread N owns slot N of *every* counter and a
separate slot N of every statistics instrument. Recording is a relaxed
`fetch_add` on the caller's own cache line — no cross-core contention, no false
sharing, no lock. The first 32 threads of a kind are exact and contention-free;
thread 33 and later share the fallback cell, which uses atomic
read-modify-writes.

Two consequences:

* **Counters and gauges stay exact at any thread count.** The fallback cell is
  still an atomic; summing all 33 cells is lossless.
* **Descriptive statistics drop samples beyond 32 threads.** Welford's update
  is a single-writer protocol, so there is no correct way to merge concurrent
  writers into the fallback. Samples from overflow threads are counted in
  `dropped_samples` — the loss is visible, never silent.

`SingleThreaded` is the other extreme: one plain, non-atomic cell. It is the
fastest path, but "single-threaded" is a contract about *all* access, not just
your producers. If a background harvester runs (`collect_interval > 0`), it
reads every instrument on its own thread, so a `SingleThreaded` instrument
being recorded at the same time is a data race — ThreadSanitizer reports it in
`detail::CounterStorage` / `detail::GaugeStorage::take()`. The safe default when a harvester
runs is `MultiThreaded`; the alternative is `collect_interval = 0` plus
`collect_now()` on the recording thread.

## 6. Access and reset: what the compiler takes away

**`AccessPolicy`.** `Readable` exposes `read()` and `snapshot()`; `WriteOnly`
removes both members at compile time. A `WriteOnly` instrument is one nobody
inspects in-process — only the provider's harvester ever sees it, which keeps
the object smaller and honest about its purpose. The read side is gated by a
`requires` clause, so a `WriteOnly` instrument fails to compile if you try to
read it.

**`ResetPolicy`.** `Cumulative` reports the total since creation. `ResetOnRead`
turns every observation into a *window*: a `read()`, `snapshot()` or harvest
reports the delta since the previous observation and clears it. This is how you
get per-period rates ("events this second") instead of lifetime totals.

Making a window "exactly once" under concurrency is the subtle part, and the
implementation earns it two ways:

* sharded counters and gauges `exchange` each cell to zero, so a racing
  increment lands in whichever window observed that cell;
* statistics and histograms keep two banks per slot. The harvester swaps the
  active bank *first*, then drains the taken bank under a sequence handshake,
  so a producer keeps recording into the other bank throughout.

A slot that stays busy through the bounded handshake is deferred to the next
window with its contents untouched — no sample is lost or double-counted. Two
practical consequences: a record racing the exact boundary may be reported one
window later (so drain-read until two consecutive windows are empty when you
need the final sum), and in a histogram's >32-thread fallback the window is
consumed per field, so one sample can straddle two fields at a boundary while
the totals remain exact.

## 7. Counter and gauge

A **counter** is monotonic: `inc()` or `add(delta)`. It is the cheapest
instrument, a plain increment or one relaxed `fetch_add`.

```cpp
const auto requests = (*meter)->create_counter<MT, Readable, Cumulative>(
    "requests", "1");
(*requests)->add(3);                    // or inc()
const std::uint64_t total = (*requests)->read();
```

`read()` under `ResetOnRead` returns the delta and clears it. `to_string()` and
`to_json()` use a non-consuming read, so diagnostics never steal a window.

A **gauge** holds a current value: `set(v)`, `add(delta)`, `sub(delta)`, over
`std::int64_t` (default) or `double`. Two details matter. Integer arithmetic is
performed on the unsigned bit representation, so an out-of-range result wraps
in two's complement and `sub(INT64_MIN)` is well-defined rather than signed
overflow. And on a `MultiThreaded` gauge, `set(v)` is a *reassignment*, not a
delta: it writes `v` to shard 0 and zeroes every other shard, so the aggregate
equals `v` at the moment of the call.

```cpp
// include/nexigen/metrics/sharded_scalar.hpp:137
void assign(ValueType value) noexcept {
    shards_[0].value.store(value, std::memory_order_relaxed);
    for (std::size_t i = 1; i < shard_count; ++i) {
        shards_[i].value.store(ValueType{}, std::memory_order_relaxed);
    }
    // ...
}
```

A concurrent `add` on another shard either lands before that shard is zeroed
(and is folded away by the reassignment) or after (and appears on top of `v`).
Use `add`/`sub` for per-sample traffic; call `set` for a level that is
recomputed, not accumulated.

## 8. State gauge

A state gauge records a bounded string — a mode, a phase, an enum spelling — as
a last-writer-wins value. There is no arithmetic.

```cpp
const auto mode = (*meter)->create_state<MT, Readable, Cumulative>("mode");
(*mode)->set("CALIBRATING");
const std::string_view current = (*mode)->read();
```

`set()` returns `false` without side effects for an empty or over-63-byte
value. Under `MultiThreaded`, writers are serialized by a spinlock and
published through a seqlock: readers retry a torn window and never observe a
mix of two values.

```cpp
// include/nexigen/metrics/state_gauge.hpp:228
for (;;) {
    const std::uint64_t s = shard_.seq.load(std::memory_order_acquire);
    if ((s & 1U) != 0U) { continue; }   // a writer is mid-update: retry
    // ... copy the bytes under a compiler fence ...
    if (shard_.seq.load(std::memory_order_acquire) == s) { return len; }
}
```

Readers are lock-free but not wait-free while a writer is busy. `read()`
returns a view into thread-local scratch that the next `read()` on the same
thread reuses — copy it if it must outlive an interleaved read.

## 9. Descriptive statistics

`DescriptiveStatistics` keeps `count`, `min`, `max`, `mean` and `stddev` in
O(1) per sample with Welford's numerically stable update. It stores moments,
not samples, so memory is bounded no matter how much you record.

```cpp
const auto latency = (*meter)->create_statistics<MT, Readable, ResetOnRead>(
    "latency_us");
(*latency)->record(12.5);
const metrics::StatisticsSnapshot s = (*latency)->read();
// s.count, s.min, s.max, s.mean, s.stddev
```

`stddev` is the **population** standard deviation (`sqrt(M2 / count)`): `0.0`
for one sample and for an empty window. NaN and infinities are ignored and
counted in `ignored_samples`; samples from threads beyond the 32-slot pool are
counted in `dropped_samples`.

Under `MultiThreaded`, each slot keeps double-buffered banks, and the harvester
merges them with Chan's parallel formula — the exact algebra that combines two
partial moments into one, so a sharded instrument reports the same moments a
single-threaded one would, without storing the samples.

```cpp
// include/nexigen/metrics/welford.hpp:98
out.count = a.count + b.count;
const double n = static_cast<double>(out.count);
const double delta = b.mean - a.mean;
out.mean = a.mean + delta * (static_cast<double>(b.count) / n);
out.m2 = a.m2 + b.m2 +
         delta * delta * (static_cast<double>(a.count) * static_cast<double>(b.count) / n);
```

## 10. Histograms

A histogram turns a stream of values into a distribution you can query for
percentiles. The library has two families with the same snapshot shape
(`count`, `sum`, `min`, `max`, `p50`/`p90`/`p99`/`p99.9`, bucket table), but
very different bucket strategies.

**Explicit-bucket** histograms use caller-defined upper bounds — at most 64
finite, strictly increasing bounds. Bucket 0 covers `(-inf, bound[0]]`, bucket
`i` covers `(bound[i-1], bound[i]]`, and a final overflow bucket catches
everything above the last bound.

```cpp
constexpr double bounds[] = {10.0, 25.0, 50.0, 100.0, 250.0};
const auto latency = (*meter)->create_explicit_histogram<MT, Readable, Cumulative>(
    "latency_ns", std::span<const double>{bounds});
(*latency)->record(42.0);
const metrics::HistogramSnapshot h = (*latency)->read();
```

Recording is a binary search over the inline bounds followed by one bucket
increment plus a sum and min/max update. Percentiles are estimates: the code
finds the containing bucket and interpolates linearly between its edges, using
the observed minimum for the first bucket and the observed maximum for the
overflow bucket. Non-finite samples are ignored and counted.

**Exponential** histograms choose their own buckets and need no bounds. A
sample maps to a bucket from the IEEE-754 exponent and fraction — no `log`, no
`pow`, no allocation per record:

```text
index(v) = (exponent << scale) + floor(2^scale * log2(1 + fraction))
```

Here `exponent` is the unbiased base-2 exponent and `fraction` the 52-bit
fraction in `[0, 1)`. Octave `e` is split into `2^scale` intervals, so bucket
`i` covers `[2^(i/2^scale), 2^((i+1)/2^scale))`. Both edges are exactly
representable doubles, so the assignment is exact, not approximate.

```cpp
const auto wide = (*meter)->create_exponential_histogram<MT, Readable, Cumulative>(
    "latency_wide", /*scale=*/10);
(*wide)->record(1.0);
(*wide)->record(4096.0);
```

The configured `scale` (in `[0, 20]`) is the *finest* resolution. Each slot
owns 256 inline buckets. When the observed range no longer fits that window,
the instrument coarsens: the effective scale drops, buckets collapse pairwise,
out-of-window counts fold into the edge buckets, and the sample count stays
exact. A real run shows it clearly:

```text
HistogramSnapshot(count=200000, ..., scale=3, configured_scale=10,
                  p50=9.944187, p90=225.011259, p99=412.672468, ...)
  exponential: p50=9.9 p90=225.0 p99=412.7 p99.9=825.3
```

Configured at scale 10, the instrument ended at effective scale 3 because the
measured durations spanned several octaves. Counts and percentiles remain
useful; `effective_scale` tells you how coarse. Zero is tracked separately in
`zero_count` (ranked below every positive bucket, still part of `count`);
negative and non-finite samples are ignored and counted. Beyond 32 threads, the
shared fallback uses a fixed scale-0 window covering octaves `2^-128 .. 2^128`;
more extreme values fold into its edge buckets.

| You need | Instrument |
|---|---|
| How many events happened | `Counter` |
| A current level | `Gauge` |
| A current named mode/phase | `StateGauge` |
| Mean, spread, min/max without storing samples | `DescriptiveStatistics` |
| Percentiles over a range known ahead of time | `ExplicitBucketHistogram` |
| Percentiles over a wide or unknown range | `ExponentialHistogram` |

## 11. Harvesting

`collect_interval` controls the background harvester. Above zero, a
`std::jthread` delivers one batch per interval; the worker applies its
`ThreadSpec` (name, CPU affinity, scheduling) before the first batch so
collection and sink I/O never preempt the real-time threads. At zero, the
thread is disabled and `collect_now()` is the only trigger.

```cpp
metrics::ValidatedMetricProviderConfig::Builder config_builder;
config_builder.set_collect_interval(std::chrono::nanoseconds{50'000'000});
config_builder.set_background_cpus(runtime::CpuSet::from_core_mask(core_mask)); // place it away

const auto config = config_builder.build();
if (!config) { return 1; }
metrics::MetricProvider provider{*config, sink};
if (!provider.startup_status()) { /* affinity/config/worker-start failure */ }
```

Pinning is best effort by default; `TelemetryCore` refuses to start on provider
startup failure. `worker_thread_report()` exposes what was actually applied.

`collect_now()` is deterministic and synchronous: it takes a delivery mutex
(serializing batches and sink calls), then a registry mutex to fill the reused
record buffer, releases the registry mutex, and calls `sink.on_event(batch)` on
the calling thread. The lock order is delivery → registry, so a slow sink
delays collection but never blocks meter or instrument creation; recording
never touches either mutex.

By default every instrument appears in every batch. `publish_unchanged = false`
enables change detection: each instrument keeps a monotonic generation counter,
and the harvest omits slots whose generation has not moved since the previous
batch. The flag is process-wide and sticky once any provider enables it; the
first harvest always publishes an instrument (its sentinel is unreachable); and
a diagnostic increment — an ignored NaN, a dropped sample — also counts as a
change.

A batch carries a canonical (monotonic) stamp plus a UTC instant resolved
through the published time base. `utc_resolved == false` means the window lies
outside the published calibration, and consumers must treat `utc_ns` as
absent, not epoch zero. The provider never falls back to a raw
`CLOCK_REALTIME` read.

The destructor stops and joins the harvester, performs one final collection,
flushes the sink, destroys the instruments and frees the block. `quiesce()` does
the same drain earlier and seals the provider, so the destructor does not
repeat the I/O and already-issued handles remain memory-safe.

## 12. Sinks and the wire format

A sink is any type satisfying `metrics::concepts::MetricSink`:

```cpp
[[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept;
[[nodiscard]] core::Status flush() noexcept;
```

There are no virtual functions and no RTTI: the provider type-erases the sink
into two function pointers at construction. Inside `on_event`, do not allocate,
block, or format with `std::string` — the batch points at the provider's reused
record buffer and is valid only for the duration of the call.

| Sink | Behaviour | Notes |
|---|---|---|
| `NullMetricSink` | discards everything | benchmarks |
| `ConsoleMetricSink{fd}` | one human line per record | raw `::write`; truncates at 512 bytes |
| `JsonFileMetricSink{config}` | one JSON object per batch per line | UTC ISO-8601; `flush()` = `fsync` |
| `CompositeMetricSink<S...>` | tuple fan-out | no short-circuit; first error wins |
| `Iceoryx2MetricSink` | one `MetricFrame` per record | separate `nexigen_metrics_com` target |

A composite fans a batch to every member without short-circuiting:

```cpp
metrics::CompositeMetricSink<metrics::ConsoleMetricSink,
                             metrics::JsonFileMetricSink,
                             metrics::NullMetricSink> sink{
    metrics::ConsoleMetricSink{},
    metrics::JsonFileMetricSink{{"/tmp/telemetry.jsonl", "engine", /*append=*/true}},
    metrics::NullMetricSink{}};
```

`JsonFileMetricSink` writes one object per batch. A real line, wrapped here:

```json
{"timestamp":"2026-12-04T17:23:12.344541826Z",
 "mono_ns":425536757451785,
 "boot":"2c4211682d44419d",
 "app":"",
 "omitted_count":0,
 "records":[
   {"meter":"hil-rig","version":"3.1.0","metric":"hil_events",
    "kind":"Counter","concurrency":"MultiThreaded","access":"Readable",
    "reset":"Cumulative","value":400000},
   {"meter":"hil-rig","version":"3.1.0","metric":"hil_pressure",
    "kind":"Gauge","concurrency":"MultiThreaded","access":"Readable",
    "reset":"Cumulative","value":200000.0}
 ]}
```

The top level is the window; each record repeats the flat identity and policy
classification, then the kind-specific payload. Three gotchas are built in: a
whole-number `double` gauge would render as `5` and read back as an integer, so
the sink appends `.0`; a line that exceeds the fixed scratch buffer discards
the **whole batch** and returns `BufferFull` (nothing partial is written); and
`flush()` calls `fsync`, which is not free. The sink opens its file at
construction; `is_open()` reports success, and an unopenable path makes
`on_event` return `SystemError`.

## 13. Across processes: the daemon and history

To centralize metrics from many processes, `Iceoryx2MetricSink` fans a batch
into one `MetricFrame` per record and publishes each frame over iceoryx2
zero-copy shared memory. A frame is a POD: a 16-byte `app_id`, PID, timestamp
and the full `MetricRecord`. The transport is opened explicitly with `start()`;
if it runs out of samples the frame is dropped without blocking the harvester.

`nexigen-metricsd` subscribes to the same service and appends received windows
to a quota-bounded JSON-lines history in the storage directory. It opens no
network listener and exposes no Prometheus/OpenMetrics endpoint.

```bash
nexigen-metricsd --config /etc/nexigen/metrics-daemon.json
```

```json
{
  "service_name": "nexigen/metrics/stream",
  "storage_directory": "/var/log/nexigen/metrics",
  "max_storage_mb": 50,
  "batch_flush_interval_ms": 500,
  "max_metrics": 256
}
```

The daemon validates the configuration before creating any thread or
subscriber; retired HTTP keys in an existing JSON config are ignored. An idle
daemon sleeps in the kernel (no polling), and shutdown flushes and `fsync`s the
history.

## 14. Configuration

`ValidatedMetricProviderConfig` is an immutable private-storage value built
through its nested `Builder`, validated `from_json` or
`make_validated_metric_provider_config()`; the former raw `MetricProviderConfig`
DTO is removed (ADR 0120). Its per-kind capacities are grouped in
`MetricCapacityConfig capacity()` (flat JSON keys preserved). The accessors that
matter: `collect_interval()` (ns; zero disables the thread), `background_cpus()`
(harvester CPU pool; empty inherits the app placement), and the per-kind
capacities — default 16 meters, 64 counters, 64 gauges, 16 states, 32
statistics, 16 explicit and 8 exponential histograms, totalling roughly 3.3
MiB. `publish_unchanged()` is `true` by default.

The builder, validated JSON and settings factory reject a per-kind capacity
above 65,536, a record total that does not fit 32 bits, or a block above 1 GiB, so a
bad configuration fails cleanly rather than requesting gigabytes.

`load_metrics_settings(path, out)` reads an explicit JSON file, then applies
environment overrides, field by field, always populating `out` best-effort.
Precedence is defaults → file → environment; the documented overrides are
`NEXIGEN_METRICS_COLLECT_INTERVAL_NS`. A missing file is not a failure; an
invalid value keeps the previous one. Two fields are
deliberately absent from the settings table — `max_states` and
`publish_unchanged` — set them in code.

## 15. Failure model

Because exceptions are disabled, every fallible operation returns a status or a
result, and failure modes are enumerated.

| Symptom | Cause / fix |
|---|---|
| `create_*` returns `BufferFull` | raise the matching `max_*` capacity |
| `create_*` returns `InvalidArgument` | empty/over-63 name, duplicate name in the meter, unsorted/non-finite bounds, scale outside 0–20 |
| `get_meter` returns `InvalidArgument` | empty name/version, or the name is bound to another version |
| `get_meter`/`collect_now`/`flush` return `NotInitialized` | provider invalid or sealed |
| `startup_status()` fails | invalid config or a required affinity step failed |
| no background batches | `collect_interval == 0`; call `collect_now()` |
| TSan race in `detail::CounterStorage`/`detail::GaugeStorage::take()` | a `SingleThreaded` instrument is harvested while recorded |
| statistics samples vanish | more than 32 threads record that kind; check `dropped_samples` |
| percentiles look coarse | exponential histogram coarsened; counts stay exact |
| JSONL batch missing | line exceeded the scratch; `harvest_status()` returns `BufferFull` |
| console line cut off | the console sink truncates at 512 bytes |
| `utc_ns` absent / `timestamp: null` | no published time base covers this window |

## 16. Limits and trade-offs

The design is honest about its boundaries; knowing them prevents misuse:

* **Cardinality is fixed.** The registry is append-only and never resizes;
  capacities are hard limits. A name is at most 63 bytes, a unit at most 63.
* **32 threads is the exactness ceiling for statistics.** Counters and gauges
  stay exact past it (via the atomic fallback); statistics drop and count.
* **Histograms trade resolution for range.** Exponential histograms coarsen;
  explicit histograms have a hard overflow bucket.
* **One provider, one allocation.** The block is contiguous and immutable in
  layout after construction; you cannot grow it without rebuilding the provider.
* **No exceptions, no RTTI.** Failure is always a returned value; a sink or
  instrument is addressed without virtual dispatch.
* **Sinks must not allocate or block.** They run on the harvester thread while
  the next window waits, so a slow exporter is a latency source, not a bug —
  but it is your responsibility.

## 17. Where to go next

* [`metrics-guide.md`](metrics-guide.md) — copy-paste recipes and the short
  troubleshooting table.
* [`metrics.md`](metrics.md) — the same library for a user already inside the
  project (Russian: [`metrics-rus.md`](metrics-rus.md)).
* `openspec/specs/metrics/*` — the normative behaviour contract per capability.
* `examples/metrics/*.cpp` — five runnable, self-verifying programs covering
  counters, gauges, states, statistics, histograms and the full pipeline.
