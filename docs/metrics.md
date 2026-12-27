# `nexigen::metrics`: telemetry that stays out of the hot path

`nexigen::metrics` turns numbers your program already produces — events, queue
depths, latencies, states — into snapshots that a background harvester hands to
sinks. The recording side is a few memory writes; formatting, JSON, and file
I/O all live on the cold side.

This article is for someone using the library, not extending it. It assumes
C++23 and a passing familiarity with `core::Result` and atomics. If you only
want copy-paste recipes, keep [`metrics-guide.md`](metrics-guide.md) open next
to this text; here the goal is the mental model and the traps.

## 1. What the module contains

| Piece | Headers | Role |
|---|---|---|
| Policy vocabulary | `policy_enums.hpp` | compile-time instrument properties |
| Factory and registry | `meter.hpp`, `metric_provider.hpp` | the only way to create instruments |
| Instruments | `counter.hpp`, `gauge.hpp`, `state_gauge.hpp`, `observable_counter.hpp`, `descriptive_statistics.hpp`, `explicit_histogram.hpp`, `exponential_histogram.hpp` | the recording surface |
| Labels and gaps | `contracts/metric_labels.hpp`, `metric_validity.hpp`, `metric_gap_reason.hpp` | bounded labels, validity and gap metadata |
| Snapshots | `metric_snapshot.hpp` and friends | fixed-size, trivially copyable values |
| Sinks | `null_`, `console_`, `json_file_`, `composite_metric_sink.hpp` | cold-path consumers |
| Cross-process | `metric_frame.hpp`, `iceoryx2_metric_sink.hpp` | one POD frame per record |
| Configuration | `metric_provider_config.hpp`, `metrics_settings.hpp` | startup and settings loaders |
| Daemon | `tools/nexigen-metricsd` | quota-bounded JSON-lines history |

`nexigen::metrics` depends on `nexigen_core`, `nexigen_contracts` and
`nexigen_chrono`. The iceoryx2
sink lives in the optional `nexigen_metrics_com` target, so the core module
never links COM. `nexigen-metricsd` is history-only: it has no HTTP front or
Prometheus/OpenMetrics endpoint.

## 2. The one rule: record is hot, everything else is cold

Every design decision follows from one boundary.

| Hot path | Cold path |
|---|---|
| `inc()`, `add()`, `sub()`, `set()`, `record()`, `observe()` | `get_meter()`, `create_*()` |
| one memory write per sample | `read()`, `snapshot()`, `collect_now()` |
| no allocation, no lock, no syscall, no formatting | `to_string()`, JSON, file I/O, `fsync` |
| counters/gauges wait-free on MT shards; statistics/histograms bounded and allocation-free | may take the registry mutex or the sink lock |

The cost follows from that split. The benchmark suite's Release median gates
are around 2 ns for a single-threaded increment, 6 ns for a multi-threaded
increment or gauge `add`, 8 ns for a multi-threaded gauge `set`, 25 ns for a
statistics record and 15 ns for a histogram record. These are medians on a
pinned reference machine, not worst cases — but they show the order of
magnitude the design is aiming at.

A record does not build a metric. It only moves a counter in a pre-allocated
cell. The identity (meter, version, metric name, unit, canonical bounded labels), the
policy classification and the bucket layout are fixed at creation and copied at
harvest time.

That is why this is legal on a real-time thread:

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

The rule extends into sinks. A sink runs on the harvester thread (or on the
caller of `collect_now()`), not on your producer, but it still must not allocate
or block: `on_event()` is called with a borrowed batch while the next window
waits.

## 3. From process to instrument

### 3.1 One provider per process

`MetricProvider` owns the registry, the harvest buffer and the harvester
thread. It is non-copyable and non-movable. Construct it once, after settings
are known, and keep it alive for as long as any instrument pointer is used.

```cpp
#include <chrono>
#include <nexigen/metrics/console_metric_sink.hpp>
#include <nexigen/metrics/metric_provider.hpp>

namespace metrics = nexigen::metrics;

metrics::ConsoleMetricSink sink;                  // cold path
metrics::ValidatedMetricProviderConfig::Builder config_builder;
config_builder.set_collect_interval(std::chrono::nanoseconds{50'000'000}); // 50 ms
const auto config = config_builder.build();
if (!config) { return 1; }
metrics::MetricProvider provider{*config, sink};

if (!provider.startup_status()) {                 // constructor never throws
    return 1;
}
```

An invalid capacity set or an unrepresentable registry size does not throw: the
constructor records the error, allocates nothing, and leaves the provider
unusable; `startup_status()` is how you find out. A failed worker start (for
example, a required affinity step) still allocates the registry, so instruments
and `collect_now()` work, but the background thread never runs. In an
application built on `Application`/`TelemetryCore`, a provider startup failure
turns that into a startup failure for you.

Everything the provider will ever hand out is carved from **one** 64-byte
aligned block allocated in the constructor. With the default capacities
(16 meters, 64 counters, 64 gauges, 16 states, 32 statistics, 16 explicit and
8 exponential histograms) that block is roughly 3.3 MiB, dominated by the
histogram arenas. The registry never grows, so a capacity is a hard limit, not
a hint.

### 3.2 The meter is the identity, not a namespace

`get_meter(name, version)` is idempotent for the same pair and returns the same
handle. The same name with a different version is a conflict
(`InvalidArgument`). Both strings must be non-empty and at most 63 characters.

Every record harvested from a meter carries that name and version, plus the
instrument's own name, unit and optional canonical labels. The resulting
identity is the key consumers see:

```text
hil-rig / 3.1.0 / hil_latency_ns / ns / {cpu=0, zone=a}
```

Labels are bounded (`max_metric_labels = 8`, key ≤ 15 bytes, value ≤ 127
bytes, sorted unique keys; reserved keys `app`, `meter`, `metric`, `version`,
`pid`, `unit`). Creation takes them as a trailing optional `MetricLabels`
argument; identity uniqueness is `(meter_name, metric_name, labels)`, so two
gauges with the same name but different labels are distinct series.
`find_metric(name, labels)` looks up an exact series.

### 3.3 Creation returns a result, never a throw

The factory chain is deliberate: instruments can only be constructed by a
`Meter`, and meters only by a `MetricProvider`. The guard is a private
`MeterPasskey` tag, and every instrument constructor is private. There is no
public constructor to misuse and no factory function to bypass.

```cpp
const auto meter = provider.get_meter("engine", "1.2.0");
if (!meter) {
    return 1;
}

const auto events = (*meter)->create_counter<
    metrics::ConcurrencyPolicy::MultiThreaded,
    metrics::AccessPolicy::Readable,
    metrics::ResetPolicy::Cumulative>("events", "1");
if (!events) {
    // BufferFull  -> raise max_counters
    // InvalidArgument -> empty/over-long/duplicate name
    return 1;
}

(*events)->inc();
```

`get_meter` returns `core::Result<Meter*>`; `create_*` returns
`core::Result<Instrument*>`. Branch with `has_value()` / `*result` /
`.error()`, never `.value()`.

### 3.4 Handles are borrowed

The returned pointer points into the provider's block. It is valid until the
provider is destroyed — not until the next harvest, not until `shutdown()`.
After `TelemetryCore::shutdown()` the provider is sealed: recording still
writes into the still-allocated cells (and is simply never harvested again),
while `get_meter`, `collect_now` and `flush` return `NotInitialized`. A pointer
used after the provider's destructor is a lifetime violation.

`MetricProvider::quiesce()` makes that boundary explicit: stop the harvester,
deliver one final batch, flush the sink, seal. The destructor then does no
second drain. `TelemetryCore` calls it during shutdown, after tracing has
delivered its final counters and while the logger is still able to report a
failure.

## 4. Policies choose the storage, at compile time

Every instrument is `create_*<Concurrency, Access, Reset>(...)`. The three
policies are template parameters because they change the object's layout, not
just its behaviour.

| Policy | Values | Effect |
|---|---|---|
| `ConcurrencyPolicy` | `SingleThreaded` | one plain cell; exactly one recording thread |
| | `MultiThreaded` | 32 exclusive per-thread shards + one shared fallback |
| `AccessPolicy` | `Readable` | exposes `read()` and `snapshot()` |
| | `WriteOnly` | both members are removed at compile time |
| `ResetPolicy` | `Cumulative` | totals since creation |
| | `ResetOnRead` | every observation reports and clears one window |

### 4.1 `MultiThreaded` is 33 cells, not a mutex

A multi-threaded counter or gauge owns 33 cache-line-aligned cells: 32
exclusive per-thread shards plus one shared fallback. A thread's slot is
assigned once per instrument **kind** from a relaxed atomic counter and kept in
`thread_local` storage; it is never recycled.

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

Because the index is per kind, thread N owns slot N of **every** counter, and a
separate slot N of every statistics instrument. Recording is a relaxed
`fetch_add` on the caller's own line, so there is no cross-core contention and
no lock.

The first 32 threads of a kind are exact and contention-free. Thread 33 and
later share the fallback cell, which uses atomic RMWs; counters and gauges stay
**exact** there. Descriptive statistics do not: Welford's update is a
single-writer protocol, so beyond 32 recording threads its samples are dropped
and counted in `dropped_samples`. The loss is visible, never silent.

### 4.2 `SingleThreaded` means one writer, including the harvester

`SingleThreaded` uses plain, non-atomic storage. It is the fastest path, but
"single-threaded" is a contract about **all** access, not just about your
producer threads.

If a background harvester is running (`collect_interval > 0`), it reads every
registered instrument on its own thread. A `SingleThreaded` instrument that is
being recorded at the same time is a data race — ThreadSanitizer reports it in
`detail::CounterStorage` / `detail::GaugeStorage::take()`. Choose one:

* make the instrument `MultiThreaded` (the safe default when a harvester runs);
* keep `collect_interval = 0` and call `collect_now()` on the recording thread;
* stop the producers before harvesting.

`Readable` does not change this. It only says application code may call
`read()`; it says nothing about concurrent harvest safety.

### 4.3 `ResetOnRead` is a window, not a running total

Under `ResetOnRead`, a `read()`, `snapshot()` or harvest reports the delta since
the previous observation and resets the window. The implementation makes
"exactly one window" hold even under concurrency:

* sharded counters and gauges `exchange` each cell to zero, so a racing
  increment lands in the window that observed the cell;
* statistics and histograms keep two banks per slot. The harvester swaps the
  active bank first, then drains the taken bank under a sequence handshake, so
  a producer keeps recording into the other bank;
* a slot that stays busy through the bounded handshake is deferred to the next
  window with its contents untouched — no sample is lost or counted twice.

Two consequences matter in practice:

1. A record racing the exact boundary may be reported one window later. If you
   need the final sum at shutdown, drain-read until two consecutive windows
   are empty rather than trusting one last poll.
2. In the >32-thread fallback of a histogram, the window is consumed per field
   (`count`, `sum`, each bucket). One sample can therefore straddle two fields
   at a boundary; the totals remain exact, but the boundary is not atomic at
   sample granularity.

### 4.4 Choosing

| Situation | Concurrency | Access | Reset |
|---|---|---|---|
| One producer thread, no background harvest | `SingleThreaded` | `Readable` | `Cumulative` |
| Any doubt, or a background harvester | `MultiThreaded` | `Readable` | `Cumulative` |
| Interactive polling / per-period rates | `MultiThreaded` | `Readable` | `ResetOnRead` |
| Fire-and-forget hot counters, never read in-process | `MultiThreaded` | `WriteOnly` | `Cumulative` |

`MultiThreaded + Readable + ResetOnRead` is the safe interactive default, and
the one the `Application` facade uses for its `counter()`, `gauge()` and `histogram()`
helpers.

## 5. The instruments

### 5.1 Counter

A counter is monotonic: `inc()` or `add(delta)`. It is the cheapest instrument
on the hot path (a plain increment under `SingleThreaded`, one relaxed
`fetch_add` under `MultiThreaded`).

```cpp
const auto requests = (*meter)->create_counter<MT, Readable, Cumulative>(
    "requests", "1");
(*requests)->add(3);          // or inc()
const std::uint64_t total = (*requests)->read();
```

Under `ResetOnRead`, `read()` returns the delta and clears it. `to_string()` and
`to_json()` use a non-consuming `observe()`, so diagnostics never steal a
window.

### 5.2 Gauge

A gauge holds a current numeric value: `set(v)`, `add(delta)`, `sub(delta)`.
The value type is `std::int64_t` (default) or `double`.

Two details are worth knowing:

* Integer arithmetic is performed on the unsigned bit representation. An
  out-of-range result wraps in two's complement and `sub(INT64_MIN)` is
  well-defined instead of invoking signed overflow.
* On a `MultiThreaded` gauge, `set(v)` is a **control-plane reassignment**, not
  a delta. It writes `v` to shard 0 and zeroes every other shard, so the
  aggregate equals `v` at the moment of the call. A concurrent `add` on another
  shard either lands before that shard is zeroed (and is folded away by the
  reassignment) or after (and appears on top of `v`). That is the documented
  "observed at call time" semantics:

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

Use `add`/`sub` for per-sample traffic; call `set` for a level that is
recomputed, not accumulated.

### 5.3 StateGauge

A state gauge records a bounded string — a mode, phase or enum spelling — as a
last-writer-wins value. There is no arithmetic.

```cpp
const auto mode = (*meter)->create_state<MT, Readable, Cumulative>("mode");
(*mode)->set("CALIBRATING");
const std::string_view current = (*mode)->read();
```

`set()` returns `false` without changing anything for an empty or over-long
(>63 byte) value. Under `MultiThreaded`, writers are serialized by a spinlock
and published through a seqlock: readers retry a torn window and never observe
a mix of two values. Readers are lock-free, not wait-free, while a writer is
busy.

`read()` returns a view into thread-local scratch that the next `read()` on the
same thread reuses. Copy it if it must outlive an interleaved read.

### 5.4 DescriptiveStatistics

`DescriptiveStatistics` maintains `count`, `min`, `max`, `mean` and `stddev` in
O(1) per sample with Welford's update. It stores moments, not samples.

```cpp
const auto latency = (*meter)->create_statistics<MT, Readable, ResetOnRead>(
    "latency_us");
(*latency)->record(12.5);
const metrics::StatisticsSnapshot s = (*latency)->read();
// s.count, s.min, s.max, s.mean, s.stddev
```

`stddev` is the **population** standard deviation, `sqrt(M2 / count)`. It is
`0.0` for one sample and for an empty window. NaN and infinities are ignored
and counted in `ignored_samples`. Samples from threads beyond the 32-slot pool
are counted in `dropped_samples`.

`StatisticsSnapshot::last_value` carries the last accepted finite sample.
`Cumulative` keeps the latest value across the instrument lifetime;
`ResetOnRead` clears it with the window (`count == 0` means no value and
`last_value == 0.0`); ignored non-finite samples never replace it. Under
`MultiThreaded`, each slot keeps double-buffered banks, and the harvester merges
them with Chan's parallel formula; `last_value` is the last value of the
highest-index non-empty merged slot (documented approximate slot order, no
global hot-path atomic). The merged moments are the same ones a single-threaded
instrument would report, without storing the samples.

### 5.7 ObservableCounter

`ObservableCounter<ValueType, Concurrency, Access>` reports absolute
observations from external samplers and probes for `uint64_t` or `double`.
`observe(value)` replaces the current value (a single-cell write; no delta is
fabricated), `read()`/`snapshot()` report it with
`MetricKind::ObservableCounter` and cumulative reset semantics, and capacity is
bounded by `capacity().max_observable_counters` (default 64).
Invalid samples and counter resets belong to the bridge gap path
(`MetricValidity`/`MetricGapReason`), not to the instrument.

### 5.5 ExplicitBucketHistogram

Explicit histograms use caller-defined upper bounds. At most 64 finite,
strictly increasing bounds; bucket 0 covers `(-inf, bound[0]]`, bucket `i`
covers `(bound[i-1], bound[i]]`, and a final overflow bucket catches everything
above the last bound.

```cpp
constexpr double bounds[] = {10.0, 25.0, 50.0, 100.0, 250.0};
const auto latency = (*meter)->create_explicit_histogram<MT, Readable, Cumulative>(
    "latency_ns", std::span<const double>{bounds});
(*latency)->record(42.0);
const metrics::HistogramSnapshot h = (*latency)->read();
```

`record()` ignores non-finite samples and counts them. A finite sample does a
binary search over the inline bounds, then updates one bucket counter, the
total, the sum and the extrema. The snapshot carries `count`, `sum`, `min`,
`max`, interpolated `p50`/`p90`/`p99`/`p99.9`, and the bucket table.

Percentiles are estimates: the code locates the containing bucket and
interpolates linearly between its edges, using the observed minimum for the
first bucket and the observed maximum for the overflow bucket.

### 5.6 ExponentialHistogram

Exponential histograms choose their own buckets and need no bounds. A sample
maps to a bucket from the IEEE-754 exponent and mantissa, with no `log` and no
`pow` per record:

```text
index(v) = (exponent << scale) + floor(2^scale * log2(1 + fraction))
```

Here `exponent` is the unbiased base-2 exponent and `fraction` is the 52-bit
fraction in `[0, 1)`. Octave `e` is split into `2^scale` intervals, so bucket
`i` covers `[2^(i/2^scale), 2^((i+1)/2^scale))`. Both edges are exactly
representable doubles, so the assignment is exact rather than approximate.

```cpp
const auto wide = (*meter)->create_exponential_histogram<MT, Readable, Cumulative>(
    "latency_wide", /*scale=*/10);
(*wide)->record(1.0);
(*wide)->record(4096.0);
```

The configured `scale` is the **finest** resolution, in `[0, 20]`. Each
recording slot owns 256 inline buckets. When the observed range no longer fits
that window, the instrument coarsens: the effective scale drops, buckets
collapse pairwise, out-of-window counts fold into the edge buckets, and the
sample count stays exact. A real run of `ex_histograms` shows this clearly:

```text
HistogramSnapshot(count=200000, ..., scale=3, configured_scale=10,
                  p50=9.944187, p90=225.011259, p99=412.672468, ...)
  exponential: p50=9.9 p90=225.0 p99=412.7 p99.9=825.3
```

Configured at scale 10, the instrument ended at effective scale 3 because the
measured durations spanned several octaves. Counts and percentiles remain
useful; the resolution is simply coarser, and `effective_scale` tells you by
how much.

Zero is special: it is tracked in a separate `zero_count`, ranks below every
positive bucket, and is included in `count`. Negative and non-finite samples
are ignored and counted in `ignored_samples`. Beyond 32 threads, the shared
fallback uses a fixed scale-0 window covering octaves `2^-128 .. 2^128`; more
extreme values fold into its edge buckets. Totals stay exact, precision does
not.

### 5.8 Which instrument?

| You need | Instrument |
|---|---|
| How many events happened | `Counter` |
| A current level (queue depth, temperature, pressure) | `Gauge` |
| A current named mode/phase | `StateGauge` |
| Mean, spread, min/max/last without storing samples | `DescriptiveStatistics` |
| Latest absolute value from a sampler/probe | `ObservableCounter` |
| Percentiles over a range you can bound ahead of time | `ExplicitBucketHistogram` |
| Percentiles over a wide or unknown range | `ExponentialHistogram` |

## 6. Harvesting

### 6.1 Background or explicit

`collect_interval` controls the background harvester:

* `> 0` starts a `std::jthread` that delivers one batch per interval. The
  worker applies its `ThreadSpec` (name, affinity, scheduling) before the first
  batch, so collection and sink I/O do not preempt the real-time threads;
* `= 0` disables the thread entirely; `collect_now()` becomes the only trigger.

```cpp
metrics::ValidatedMetricProviderConfig::Builder config_builder;
config_builder.set_collect_interval(std::chrono::nanoseconds{50'000'000});

// Place the harvester away from the real-time cores when the platform allows it.
config_builder.set_background_cpus(runtime::CpuSet::from_core_mask(core_mask));

const auto config = config_builder.build();
if (!config) { return 1; }
metrics::MetricProvider provider{*config, sink};
if (!provider.startup_status()) {
    // invalid config or a failed worker start
}
```

Background placement is best effort; `startup_status()` reports invalid
configuration or a worker startup failure, which makes `TelemetryCore` refuse to
start. `worker_thread_report()` exposes the applied affinity for diagnostics.

### 6.2 What one collection does

`collect_now()` is deterministic and synchronous:

1. take the delivery mutex (serializes batches and sink calls);
2. take the registry mutex, walk the compact list of occupied slots, fill the
   reused record buffer, release the registry mutex;
3. call `sink.on_event(batch)` on the calling thread.

The lock order is delivery → registry, so a blocking sink delays collection but
never blocks meter or instrument creation. Instrument recording never touches
either mutex.

The destructor stops and joins the harvester, performs one final collection,
flushes the sink, destroys the instruments and frees the block. `quiesce()` does
the same drain earlier and seals the provider so the destructor will not repeat
the I/O.

`find_metric(name)` is a cold-path lookup that harvests the first matching
instrument; `find_metric(name, labels)` matches the exact labelled series. Both
consume a `ResetOnRead` window exactly like `read()`.

### 6.3 Omitting unchanged instruments

By default every registered instrument appears in every batch. Set
`publish_unchanged = false` to enable change detection: each instrument keeps a
monotonic generation counter, and the harvest omits slots whose generation has
not moved since the previous batch.

```cpp
config.publish_unchanged = false;
// ...
provider.collect_now();
// In the sink: batch.omitted_count says how many live slots were skipped.
```

Three properties are worth remembering:

* the flag is **process-wide and sticky** once any provider enables it, because
  generation maintenance is skipped entirely in the default configuration;
* the first harvest always publishes an instrument, even if it never recorded,
  because its last-generation sentinel is unreachable;
* a diagnostic counter change (an ignored NaN, a dropped sample) also counts as
  a change, so a rejected sample is still visible.

### 6.4 Time stamps

The batch carries a canonical (monotonic) stamp and a UTC instant resolved
through the published time base. `utc_resolved == false` means the window lies
outside the published calibration: consumers must treat `utc_ns` as absent, not
as epoch zero. The provider never falls back to a raw `CLOCK_REALTIME` read.
`JsonFileMetricSink` renders `timestamp: null` in that case.

## 7. Sinks

### 7.1 The contract

A sink is any type with:

```cpp
[[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept;
[[nodiscard]] core::Status flush() noexcept;
```

It satisfies `metrics::concepts::MetricSink`. There are no virtual functions and
no RTTI: `MetricProvider` type-erases the sink into two function pointers at
construction. The sink must outlive the provider.

Inside `on_event`, do not allocate, block or format with `std::string`. The batch
points at the provider's reused record buffer; it is valid only for the duration
of the call.

### 7.2 The built-in sinks

| Sink | What it does | Notes |
|---|---|---|
| `NullMetricSink` | discards everything | benchmarks, background-only setups |
| `ConsoleMetricSink{fd=1}` | one human line per record | allocation-free `::write`; truncates at 512 bytes |
| `JsonFileMetricSink{{path, app, append}}` | one JSON object per batch per line | UTC ISO-8601, `flush()` = `fsync` |
| `CompositeMetricSink<S...>` | tuple fan-out | no short-circuit; first error wins |
| `Iceoryx2MetricSink` | one `MetricFrame` per record | separate `nexigen_metrics_com` target |

`CompositeMetricSink` is constructed with configured members and accessed by
index or type:

```cpp
metrics::CompositeMetricSink<metrics::ConsoleMetricSink,
                             metrics::JsonFileMetricSink,
                             metrics::NullMetricSink> sink{
    metrics::ConsoleMetricSink{},
    metrics::JsonFileMetricSink{{"/tmp/telemetry.jsonl", "engine", /*append=*/true}},
    metrics::NullMetricSink{}};

auto& file = sink.get<metrics::JsonFileMetricSink>();
```

Fan-out never short-circuits: a failing member does not starve the others, and
the composite returns the first failure.

### 7.3 The JSON-lines record

`JsonFileMetricSink` writes one object per batch. A real line, wrapped here for
readability, looks like this:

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

The top level is the window: `timestamp`, `mono_ns`, `boot`, `app`,
`omitted_count`, `records`. Each record repeats the flat identity (`labels`
included), policy classification, and gap metadata (`validity`, `gap_reason`,
`gap_start_ns`, `gap_end_ns`, `lost_count`), then adds the kind-specific
payload: `value` for counters, gauges, observable counters and states;
`count/min/max/mean/std/ignored_samples/dropped_samples/last_value` for
statistics; `count/sum/min/max/p50/p90/p99/p999/.../buckets_lower/buckets_count`
for histograms.

Three gotchas are built in:

* a whole-number `double` gauge would render as `5` and read back as an integer,
  so the sink appends `.0` when needed (you can see `200000.0` above);
* the line is rendered into a fixed scratch buffer. If it does not fit, the
  **whole batch is discarded** and the call returns `BufferFull`; nothing
  partial is written. The count is visible in the sink's `to_string()`, and
  the provider reports the failure through `harvest_status()` and the
  diagnostics binding;
* `flush()` calls `fsync`. On a busy disk it is not free, so do not flush per
  batch unless durability demands it.

The sink opens its file at construction. `is_open()` tells you whether that
worked; an unopenable path leaves the sink closed and `on_event` returns
`SystemError`.

### 7.4 Across processes

`Iceoryx2MetricSink` fans a batch into one `MetricFrame` per record and
publishes each frame over iceoryx2. A frame is a POD (5 664 bytes): 16-byte
`app_id`, PID, timestamp and the full `MetricRecord` with labels, validity/gap
fields and statistics `last_value`. The transport is opened explicitly with
`start()`. If the transport runs out of samples, that frame is dropped without
blocking the harvester; the notifier fires once per non-empty batch. For
bridge-generated gap/reset records the sink exposes cold-path explicit
`publish_frame`/`publish_batch`, sharing its publisher, spool tap, notifier and
stamped header state with `on_event`; they return `NotInitialized` before
`start()`.

`nexigen-metricsd` subscribes to the same service and appends received windows
to a quota-bounded JSON-lines history in the storage directory. It opens no
network listener and exposes no Prometheus/OpenMetrics endpoint.

```bash
nexigen-metricsd --config /etc/nexigen/metrics-daemon.json
```

```json
{
  "service_name": "Nexigen/<run_id>/Metrics",
  "storage_directory": "/var/log/nexigen/metrics",
  "max_storage_mb": 50,
  "batch_flush_interval_ms": 500,
  "max_metrics": 256
}
```

The daemon validates this configuration before creating any thread or
subscriber. Retired HTTP keys in an existing JSON config are ignored. An idle
daemon sleeps in the kernel (no polling), and shutdown flushes and `fsync`s the
history.

## 8. Configuration

### 8.1 The validated provider config

`ValidatedMetricProviderConfig` is an immutable private-storage value built
through its nested `Builder`, validated `from_json` or the settings factory
`make_validated_metric_provider_config()`; the former raw `MetricProviderConfig`
DTO is removed (ADR 0120). Its eight capacities are grouped in
`MetricCapacityConfig capacity()` while the flat JSON keys (`max_meters` …
`max_observable_counters`) remain compatible.

| Accessor | Default | Meaning |
|---|---|---|
| `collect_interval()` | `0 ns` | harvest period; zero disables the thread |
| `background_cpus()` | empty | harvester background core pool; empty inherits the app placement |
| `capacity().max_meters` | 16 | meter capacity |
| `capacity().max_counters` | 64 | counter capacity |
| `capacity().max_gauges` | 64 | gauge capacity |
| `capacity().max_states` | 16 | state-gauge capacity |
| `capacity().max_statistics` | 32 | statistics capacity |
| `capacity().max_explicit_histograms` | 16 | explicit histogram capacity |
| `capacity().max_exponential_histograms` | 8 | exponential histogram capacity |
| `capacity().max_observable_counters` | 64 | observable counter capacity |
| `publish_unchanged()` | `true` | publish every instrument in every batch |

The builder, validated JSON and settings factory reject a per-kind capacity
above 65,536, a record total that does not fit 32 bits, or a block above 1 GiB,
so a bad configuration fails cleanly instead of requesting gigabytes. The provider,
daemon and sink JSON dialects are registered as `metric-provider-config`,
`metric-daemon-config` and `iceoryx2-metric-sink-config` with partial profiles,
generated validators in `src/metrics/generated/json_schema_validation.hpp` and
field coverage; `metrics.json` (`metrics-config`) stays unchanged.

### 8.2 The settings file

`load_metrics_settings(path, out)` reads an explicitly supplied JSON file, then
applies environment overrides, field by field. It always populates `out`
best-effort, even when it returns a failure status.

```cpp
metrics::Settings settings{};
const core::Status status = metrics::load_metrics_settings(path, settings);

// settings.loaded      — the file existed and parsed
// settings.options     — best-effort provider loader options
// settings.sinks.file  — JsonFileMetricSinkConfig
// settings.diagnostics — every non-fatal problem, with source and field
```

```json
{
  "collect_interval_ns": 50000000,
  "max_counters": 128,
  "sinks": {
    "file": { "path": "/var/log/nexigen/metrics.jsonl", "append": true }
  }
}
```

The retired top-level `sink` object is diagnosed and ignored; only the
nested `sinks.file` schema is accepted. Precedence is built-in defaults → file
→ environment. The documented overrides are
`NEXIGEN_METRICS_COLLECT_INTERVAL_NS`; everything else is file-only, and the
`sinks.file` section is file-only. A missing file is
not a failure, and an invalid value leaves the previous value in place so you
can still initialize a provider.

Two fields are deliberately not in the settings table: `max_states` and
`publish_unchanged`. Set them through `ValidatedMetricProviderConfig::Builder`
if you need them. The validated provider JSON parser does understand both.

### 8.3 Integration with `Application` / `TelemetryCore`

`TelemetryCore` owns the provider and the sink, loads `metrics.json`, and
exposes the provider through `metrics()` and `meter(name, version)`.
`Application` wraps it with one lazily created app meter and the
`counter(name, unit)`, `gauge(name, unit)` and `histogram(name, bounds, unit)`
helpers, all `MultiThreaded + Readable + ResetOnRead`. A failed declaration is
recorded as a settings diagnostic and prevents `run()` from starting silently
under-specified.

Shutdown order is tracing → metrics → logger, so the final metric harvest can
capture counters updated by the tracer's final drain, and any failure can still
be logged.

## 9. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `create_*` returns `BufferFull` | raise the matching `max_*` capacity |
| `create_*` returns `InvalidArgument` | empty/over-63 name, duplicate identity `(meter, metric, labels)`, invalid/reserved labels, unsorted/non-finite bounds, scale outside 0–20 |
| `get_meter` returns `InvalidArgument` | empty name/version, or the name is already bound to another version |
| `get_meter`/`collect_now`/`flush` return `NotInitialized` | provider was never valid, or was quiesced/sealed |
| `startup_status()` fails | invalid configuration or the provider worker failed to start |
| No background batches | `collect_interval == 0`; call `collect_now()` |
| TSan race in `detail::CounterStorage` / `detail::GaugeStorage::take()` | a `SingleThreaded` instrument is harvested while its recorder is live |
| Statistics samples vanish under load | more than 32 threads record that kind; check `dropped_samples` |
| Percentiles look coarse | exponential histogram coarsened (`effective_scale < configured_scale`) or a wide explicit range; counts stay exact |
| JSONL batch missing | the rendered line exceeded the scratch; the sink's `to_string()` shows `discarded_batches`, and `harvest_status()` returns `BufferFull` |
| Console line looks cut off | the console sink truncates at 512 bytes; use JSONL for complete data |
| `utc_ns` absent / `timestamp: null` | no published time base covers this window (`utc_resolved == false`) |
| A `ResetOnRead` value reads zero | an earlier `read()`, `snapshot()`, harvest or `find_metric()` consumed the window |
| A gauge value jumps on `set()` | `set()` reassigns the whole aggregate; concurrent `add()`s land before or after it |

## 10. A checklist for production use

1. Create the provider once, after settings; check `startup_status()`.
2. Create all instruments during startup, before the hot loop; the registry is
   append-only.
3. Give every meter a stable name/version and every instrument a unit.
4. Use `MultiThreaded` whenever a background harvester runs.
5. Keep `std::string`, `std::format`, JSON and logging out of recording paths.
6. Use `ResetOnRead` only where a window is the natural unit; otherwise
   `Cumulative`.
7. Treat returned pointers as borrowed; never let them outlive the provider.
8. Drain `ResetOnRead` until two consecutive windows are empty if you need the
   final sum.
9. Watch `dropped_samples`, `ignored_samples`, the sink's discard count and
   `effective_scale`: they are the module's "loss is visible" channels.
10. Flush the sink on shutdown — the destructor does it, but `quiesce()` makes
    the boundary explicit and testable.

## Where to go next

* [`metrics-guide.md`](metrics-guide.md) — copy-paste recipes and the short
  troubleshooting table.
* `openspec/specs/metrics/*` — the normative behaviour contract per capability.
* [`architecture.md`](architecture.md) — where metrics sits in the runtime.
* `docs/adr/0002-telemetry-handle-lifetime.md` — why handles are borrowed and
  what shutdown guarantees.
* `examples/metrics/*.cpp` — five runnable, self-verifying programs covering
  counters, gauges, states, statistics, histograms and the full
  provider-to-file pipeline.
