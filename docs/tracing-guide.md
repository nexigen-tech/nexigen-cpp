# `nexigen::tracing` — a complete usage guide

`nexigen::tracing` is the C++23 distributed-tracing half of the nexigen
telemetry stack. It turns the execution of your code into a tree of **spans** —
named, timed, attributed intervals — and streams them, wait-free, to sinks that
render them to a console, a JSON-lines file, a Perfetto/Chrome trace, or
zero-copy shared memory for a central daemon.

This guide is the exhaustive reference: the object model, every public type,
the concurrency contract, all six sinks, and runnable examples for each common
pattern. It assumes C++23 (concepts, `std::source_location`, `std::jthread`) and
a project built with `-fno-exceptions` always and RTTI following the build mode
(COM-free `-fno-rtti`; COM-on `-frtti` for every TU through `nexigen_options`,
ADR 0048); production code never uses RTTI constructs and is checked by
`cmake/check_rtti_policy.py` (tests may opt in only for ABI pins). Every
fallible call returns a `core::Result<T>` or `core::Status` (test with
`has_value()` / the explicit `bool`, recover with `*result`, read the error
with `.error()`; never call `.value()`).

Companions: [`trace-daemon.md`](trace-daemon.md) covers the central daemon;
`openspec/specs/tracing/*` is the normative behaviour contract.

## 1. The model

A **trace** is a causally related group of spans, identified by a `TraceId`. A
**span** is one timed unit of work with a name, a kind, a status, and up to four
attributes; each span has a parent (or is a root). Spans started on the same
thread nest automatically; spans handed to another thread link through an
explicit **context**. The whole trace shares one id, so a backend can
reassemble the tree across threads and processes.

| Type | Role | Size |
|---|---|---|
| `TraceId` / `SpanId` | strong 64-bit ids; `0` = unset; render 16-char hex | 8 B |
| `SpanContext` | `{trace_id, span_id, sampled}` — cross-thread handoff | ≤ 24 B |
| `SpanRecord` | the value that crosses to the sink | 320 B |
| `SpanAttribute` | one typed key/value | 48 B |
| `ScopedSpan` | the RAII guard you write to | 320 B inline record |

Recording is split cleanly: a **hot path** (span start and end, attribute
stores) that never allocates, locks, or makes a syscall; and a **cold path**
(provider setup, the background consumer, sinks) that does all serialization.

## 2. Quick start

The shortest complete pipeline: one provider, one console sink, one tracer, one
span.

```cpp
#include <nexigen/tracing/console_trace_sink.hpp>
#include <nexigen/tracing/tracer_provider.hpp>

namespace tracing = nexigen::tracing;

int main() {
    static tracing::ConsoleTraceSink sink{1};                 // stdout
    const auto config = tracing::ValidatedTracerProviderConfig::Builder{}.build();
    if (!config) { return 1; }
    static tracing::TracerProvider<1024, 32> provider{        // ~10 MiB, static!
        *config, sink};

    if (!provider.initialize().has_value()) { return 1; }

    const auto tracer = provider.get_tracer("app");
    if (!tracer) { return 1; }

    {
        auto span = (*tracer)->start_span("do-work", tracing::SpanKind::Internal);
        span.set_attribute("iteration", 42);
        span.set_status(tracing::SpanStatus::Ok);
    }                                                          // ends here (RAII)

    if (!provider.flush().has_value()) { return 1; }           // drain + fsync
}
```

The console prints one line per span:

```text
[trace 00000000001a2b3c] span=00000000004d5e6f parent=0000000000000000 (root) kind=Internal status=Ok name="do-work" dur=1234ns tid=42 at=main.cpp:12 attrs={iteration=42}
```

Three things about that snippet are load-bearing:

* **`static` storage.** `TracerProvider<1024, 32>` is roughly 10 MiB (32 shards
  × 1024 records × 320 B). It is documented to live in static storage or on the
  heap — never on the stack.
* **`initialize()` before recording.** It calibrates each shard's stamp source
  and launches the background consumer. The consumer is what actually delivers
  spans to the sink.
* **The span ends at scope exit.** The guard is RAII; destruction enqueues the
  record exactly once. `flush()` is the drain barrier that makes everything
  durable before you read it back.

## 3. The lifecycle

`TracerProvider` owns the entire footprint inline and is neither copyable nor
movable. Its lifecycle has a strict shape:

| Phase | Call | Notes |
|---|---|---|
| construct | `TracerProvider(config, sink[, meter][, diagnostics])` | no heap, no thread; sink erased to function pointers |
| arm | `get_tracer(scope)` | placement-constructs a pooled handle |
| start | `initialize()` | calibrate stamps, launch CPU-pinned consumer (idempotent) |
| run | `start_span(...)` / `set_*` | the hot path |
| barrier | `flush()` | waits until every accepted span is sink-durable |
| stop | `quiesce()` | drain, stop worker, seal (idempotent) |
| destroy | `~TracerProvider()` | drains on join if not quiesced, then stops the sink |

The destruction guarantee is the important one: an accepted span is never lost.
The destructor stops the worker (whose shutdown path drains every shard), or —
if the provider was never initialized — drains inline on the destroying thread.
After `quiesce()`, the provider is **sealed**: `get_tracer`/`flush` return
`NotInitialized`, already-issued handles remain memory-safe, and the destructor
skips a second drain. A handle used after the provider is *destroyed* reports
`NotInitialized` through the guard's `error()` rather than faulting.

Lifetime rules, in order:

1. the sink must outlive the provider;
2. the provider must outlive every tracer and every span guard;
3. destroy the provider only after producer threads stop.

## 4. Tracers and the factory hierarchy

A `Tracer` is a named scope — the same name returns the same handle, and the
name is copied into the pool slot. Instruments can only be made by a `Tracer`,
and a `Tracer` only by `TracerProvider::get_tracer`, enforced by a private
`SpanPasskey` so user code cannot construct a span directly.

```cpp
const auto tracer = provider.get_tracer("simulation");
if (!tracer) { /* InvalidArgument: name > 47; BufferFull: pool exhausted;
                  NotInitialized: provider destroyed */ }
(*tracer)->scope_name();       // "simulation"
```

The scope name is at most 47 characters (the record's inline name bound); a
longer name is rejected. The effective tracer limit is
`min(config.max_tracers, 64)`.

## 5. Spans

### 5.1 Starting a span

```cpp
[[nodiscard]] ScopedSpan<SC, MT>
start_span(std::string_view name, SpanKind kind, const SpanContext* parent = nullptr,
           std::source_location location = std::source_location::current()) noexcept;
```

`name` is stored inline (truncated at 47); `location` defaults to the call site,
so file/function/line/column are captured automatically. `parent` overrides the
thread's active span — used for cross-thread linking (§7).

The guard is constructed in your storage under C++17 guaranteed elision: no
copy, no move. It is **single-owner-thread**: mutate it, and destroy it, on the
thread that started it.

### 5.2 Attributes

`set_attribute(key, value)` has six overloads — `int`, `std::int64_t`,
`std::uint64_t`, `double`, `bool`, `std::string_view` — each returning `bool`
(`true` = stored). A rejected store mutates nothing.

```cpp
auto span = (*tracer)->start_span("query", tracing::SpanKind::Server);
span.set_attribute("retries", 3);              // int   → Int64 arm
span.set_attribute("bytes", std::uint64_t{1} << 40); // Uint64
span.set_attribute("ratio", 0.5);              // double
span.set_attribute("ok", true);                // bool
span.set_attribute("tag", "hil");              // string, inline-copied
```

The limits, and what happens at each boundary:

| Bound | Value | Behaviour |
|---|---|---|
| attribute count | `MaxAttributes = 4` | a 5th `set_attribute` returns `false`, nothing mutated |
| key length | 15 chars | a longer key is rejected whole (never truncated) |
| string value | ≤ 23 chars | copied into the inline arm |
| string value | > 23 chars | stored as a **zero-copy view** |

The zero-copy string rule is the one trap to internalize: a string value longer
than 23 bytes is *viewed*, not copied. The storage must outlive the span's
drain — string literals and program-static tables qualify; a temporary buffer
dangles by the time the consumer renders it.

```cpp
span.set_attribute("config", std::string_view{computed_name.data(),
                                              computed_name.size()}); // WRONG: temp
span.set_attribute("config", "literal-or-static");                    // RIGHT
```

### 5.3 Status and end

```cpp
span.set_status(tracing::SpanStatus::Ok);   // or Error; Unset is the start default
span.end();                                 // explicit, idempotent
```

`set_status` returns `false` if the span is inactive or already ended. `end()`
enqueues once and returns `true` on that call; destruction afterwards is a
no-op (it also sets the `flag_ended_explicit` bit so the record records *how* it
ended). `active()` reports whether the span is still live, and `context()`
hands off `{trace_id, span_id, sampled}` for cross-thread linking (§7).

### 5.4 The inactive guard

Not every `start_span` produces a recording span. When the provider is
disabled, sampling is `Drop`, the shard pool is exhausted, the rate budget is
hit, or the handle is dead, `start_span` returns an **inactive** guard
(`owner_ == nullptr`): every mutator returns `false` and does nothing,
destruction enqueues nothing, and no thread-local stack was touched. Check
`span.error()` to distinguish the one failure that matters: `Ok` for a
decision-based short-circuit, `NotInitialized` for a dead provider handle.

## 6. The data model, in detail

### 6.1 Identifiers

`TraceId` and `SpanId` are 8-byte wrappers over `std::uint64_t`. The all-zero
value is the unset sentinel (zero is also the "no parent" marker in a record).
Generation is thread-local, wait-free, allocation-free, and never yields zero.

```cpp
const tracing::TraceId t = tracing::TraceId::generate();
t.value();        // raw uint64
t.is_unset();     // == 0
t.to_string();    // "00000000001a2b3c" (16-char lowercase hex)
```

### 6.2 The record

`SpanRecord` is a fixed 320-byte (five cache-line), `alignas(64)`, trivially
copyable value. Its layout is pinned by `static_assert`s so a refactor that
shifts a field fails the build instead of silently changing the wire format.
You rarely construct one directly — the guard fills it with fixed-offset stores
— but you *do* read it in sinks:

```cpp
record.trace_id; record.span_id; record.parent_span_id;
record.kind; record.status; record.thread_id;          // cached SYS_gettid
record.start; record.end;                              // monotonic nanoseconds
record.file_name; record.function_name; record.line; record.column; // source_location
record.name_view();                                    // span name
record.duration_ns();                                  // end - start (0 if inverted)
record.attributes[0 .. record.attribute_count - 1];
```

### 6.3 Attributes

`SpanAttribute` is a 48-byte tagged union: a 16-byte inline key, a 1-byte type
tag (`SpanAttributeType::{Int64, Uint64, Double, Bool, String}`), and a 24-byte
value union. Strings are further split into the inline arm (≤ 23 bytes) and the
zero-copy view arm, distinguished by an internal `text_inline` flag.

```cpp
const tracing::SpanAttribute& attr = record.attributes[i];
attr.key_view();       // the key
attr.type;             // which value arm is live
attr.text_view();      // the string payload (empty for non-String)
```

### 6.4 Kinds and status

`SpanKind` is OTel-compatible: `Internal` (default), `Server`, `Client`,
`Producer`, `Consumer`. `SpanStatus` is `Unset` (start default), `Ok`, `Error`.
Both are `std::uint8_t` enums with `to_string`/`from_string`, non-throwing JSON,
and `std::formatter`.

## 7. Hierarchies and propagation

### 7.1 Same-thread nesting

With no explicit parent, a span inherits from the top of the calling thread's
**active span stack**. Open a span, and the next span on the same thread is its
child, automatically.

```cpp
auto root = (*tracer)->start_span("step", tracing::SpanKind::Internal);
{
    auto child = (*tracer)->start_span("sub", tracing::SpanKind::Server);
    // child.parent_span_id == root.span_id, same trace_id
}
```

The stack is depth-bounded at 16. A span started beyond that depth is recorded
as a **bounded root** — a fresh trace id and a zero parent — so a runaway
recursion produces a bounded number of linked spans instead of an ever-growing
frame.

### 7.2 Cross-thread linking

To link a child on another thread, capture the live span's context and pass it
as the explicit parent:

```cpp
const tracing::SpanContext ctx = root.context();   // {trace_id, span_id, sampled}
std::jthread worker([tracer = *tracer, &ctx] {
    auto child = tracer->start_span("worker", tracing::SpanKind::Client, &ctx);
    // child shares ctx.trace_id; child.parent_span_id == ctx.span_id
});
```

`SpanContext` is trivially copyable and ≤ 24 bytes, so it fits a bounded queue
between threads. An explicit parent always wins over the active stack, and the
new span pushes its own frame — so a worker's *next* same-thread span links to
the worker's span, not back to the origin.

### 7.3 Cross-process propagation

A trace received from another process links the first local span via the
thread-local `TraceContext`:

```cpp
// The subscriber extracts ids from a received TraceHeader into the thread's
// TraceContext; the next local span inherits them.
auto span = (*tracer)->start_span("handle-message", tracing::SpanKind::Consumer);
```

Publishers attach the header with `make_trace_header(sequence)`, and a fresh
trace starts with `NEXIGEN_TRACE_NEW_ROOT(name)`. See §10.3 and
[`trace-daemon.md`](trace-daemon.md) for the full cross-process story.

## 8. Runtime control, rate limiting, and drops

### 8.1 Enable and sampling

The provider keeps a single relaxed control byte: bit 0 is "enabled", bits 1–2
are the `SamplingDecision` (`Drop` or `RecordAndSample`). One relaxed load per
span start — changing it costs nothing on the producer side.

```cpp
provider.set_enabled(false);                       // spans short-circuit (~1 ns)
provider.set_enabled(true);
provider.set_sampling(tracing::SamplingDecision::Drop);   // no recording
provider.set_sampling(tracing::SamplingDecision::RecordAndSample);
const bool on = provider.is_enabled();
const tracing::SamplingDecision s = provider.sampling();
```

There is no sampling *policy* engine — `Drop`/`RecordAndSample` is the whole
vocabulary, applied uniformly.

### 8.2 The span-rate budget

`ValidatedTracerProviderConfig::max_spans_per_window()` and `window_ns()` (both
non-zero) enable a per-thread token budget: at most N spans per window, enforced before
any queue interaction. A rejected span returns an inactive guard and counts
`rate_limited`.

### 8.3 Drop visibility

Spans are never silently lost. `DroppedStats` reports the three drop causes:

```cpp
const tracing::DroppedStats d = provider.dropped();
d.rate_limited;    // the span-rate budget rejected it
d.buffer_full;     // the thread's shard ring was full
d.slot_exhausted;  // no free shard slot (more than MaxThreads producers)
d.total();
```

Sampling `Drop` and a disabled provider are *decisions*, not drops, so they
never appear here. If you pass a `core::concepts::MeterLike` meter to the
provider constructor, it also binds three counters — `started`,
`dropped.buffer_full`, `dropped.slot_exhausted` — so the drops show up in your
metrics pipeline. `ring_size()` and `ring_empty()` give a relaxed pending-count
snapshot for diagnostics.

## 9. The concurrency model

`TracerProvider<ShardCapacity, MaxThreads>` owns `MaxThreads` SPSC ring buffers
of `ShardCapacity` records, one single-writer `StampSource` per slot, and
per-shard accounting cells. Thread `N` writes only its own shard; a single
background consumer drains all shards round-robin.

On the accepted hot path there is **no lock, no CAS, and no allocation**: a span
start touches one relaxed control load, the thread-local slot map, its own
stamp source and its own state cell; a span end touches its shard's `try_push`
and truncates the thread-local stack. A full shard is a counted `buffer_full`
drop, never a block. Threads beyond `MaxThreads` (32 by default) get no shard
and are counted as `slot_exhausted` — again never blocked.

The consumer self-pins to the configured CPU, drains in bounded batches with
idle backoff, answers flush requests, and on shutdown drains everything still
queued before stopping the sink.

## 10. Sinks

The sink contract is `concepts::TraceSink` — a structural concept, no base
class, no virtual dispatch:

```cpp
[[nodiscard]] core::Status start() noexcept;                  // cold, once
[[nodiscard]] core::Status on_event(const SpanRecord&) noexcept; // hot (consumer)
[[nodiscard]] core::Status flush() noexcept;                  // barrier
void stop() noexcept;                                          // cold
std::string to_string() const;                                 // diagnostic
```

The provider type-erases the sink into five function pointers at construction,
so the consumer never pays a virtual call. `on_event` runs on the background
consumer thread; do not allocate or block there — the batch of a shard drain
waits on it.

### 10.1 `NullTraceSink`

The cheapest conforming sink: accepts and discards everything, no syscall, no
allocation. Useful for benchmarks and for disabling output while keeping the
pipeline live.

### 10.2 `ConsoleTraceSink`

One human-readable line per span to a descriptor (stdout by default), rendered
through fixed 1024-byte stack buffers and `std::to_chars` — no iostreams, no
per-record allocation. Control bytes in names/attributes are escaped so a span
cannot inject newlines or terminal escapes. Lines truncate at 1024 bytes.

### 10.3 `JsonFileTraceSink`

Rotating, rate-limited JSON-lines: one complete JSON object per span, UTC
ISO-8601 timestamps, hexadecimal ids, canonical kind/status, typed attributes.

```cpp
tracing::JsonFileTraceSinkConfig config{};
config.path = "/var/log/nexigen/traces/spans";
config.app_name = "sim";
config.rotation = tracing::RotationPolicy::Hourly; // None | Hourly | Daily
config.max_spans_per_window = 100'000;             // 0 = unlimited
config.window_ns = 1'000'000'000;                  // 1 s window
tracing::JsonFileTraceSink file_sink{config};
```

Rotation is driven by incoming spans' own UTC time (no timer, no polling):
`Hourly` names the next file `<prefix>.<YYYYMMDDTHH>`, `Daily`
`<prefix>.<YYYYMMDD>`, and `None` keeps one file. Rate limiting drops the excess
spans *without writing them* and emits an exact drop-summary line at the window
boundary. `flush()` is `fsync`. A line that exceeds the fixed scratch is
discarded whole and counted (visible in `to_string()`), and an unopenable path
surfaces as `SystemError` — records are never silently lost.

### 10.4 `ChromeTraceSink`

Writes a single Perfetto-loadable JSON object for the whole run:

```cpp
tracing::ChromeTraceSinkConfig config{};
config.path = "/tmp/trace.json";
tracing::ChromeTraceSink chrome_sink{config};
```

`start()` writes `{"traceEvents":[`, each span becomes one `"ph":"X"` complete
event (integer microseconds relative to the first drained span), `stop()` writes
the closing `]}` so the file parses as one value. `args` carry the trace/span/
parent ids as hex plus every attribute. Open the result at ui.perfetto.dev.
The microsecond truncation is display-resolution only — the JSONL sink keeps
full nanosecond stamps.

### 10.5 `CompositeTraceSink`

Fan-out over heterogeneous sinks, no virtual table, no short-circuit:

```cpp
using Sink = tracing::CompositeTraceSink<tracing::ConsoleTraceSink,
                                         tracing::JsonFileTraceSink,
                                         tracing::NullTraceSink>;
static Sink sink{
    tracing::ConsoleTraceSink{1},
    tracing::JsonFileTraceSink{{"/tmp/spans.jsonl", "sim",
                                tracing::RotationPolicy::Daily, 0, 0}},
    tracing::NullTraceSink{}};
```

Every member receives every span; a failing member does not starve the others,
and the composite returns the first failure. `start`/`flush`/`stop` visit every
member; `get<Index>()` / `get<Type>()` reach a member by position or type.

### 10.6 `Iceoryx2TraceSink` (separate target `nexigen_tracing_com`)

Publishes one pointer-free `SpanFrame` per span over iceoryx2 zero-copy shared
memory. It needs a `com::Node` and an explicit `start()`:

```cpp
tracing::ValidatedIceoryx2TraceSinkConfig::Builder config_builder;
config_builder.set_service_name("Nexigen/<run_id>/Tracing") // or standalone explicit name
    .set_app_id(core::AppId::from_literal("TRCE"));
const auto config = config_builder.build(); // service_name, app_id, buffer depth
if (!config) { return 1; }
tracing::Iceoryx2TraceSink sink{*config, &node};
if (!sink.start().has_value()) { /* ... */ }
```

A frame that cannot be published (no slot, or a receiver's full queue) is
dropped and counted, never blocking the consumer; the per-publisher sequence
number makes the gap observable. Source locations cross as memoized FNV-1a
hashes. `published()`, `dropped()`, `hash_hits()`, `hash_misses()` expose the
sink's own accounting.

### 10.7 Writing your own sink

Any type with the five members above satisfies `concepts::TraceSink`. The
nested-and-cross-thread example ships exactly such a sink as its verification
fixture:

```cpp
// examples/tracing/ex_nested_and_cross_thread_spans.cpp (condensed)
class TimelineSink {
public:
    core::Status start() noexcept { return {}; }
    core::Status on_event(const tracing::SpanRecord& record) noexcept {
        records_.push_back(record);
        return {};
    }
    core::Status flush() noexcept { return {}; }
    void stop() noexcept {}
    std::string to_string() const {
        return "TimelineSink(records=" + std::to_string(records_.size()) + ")";
    }
    const std::vector<tracing::SpanRecord>& records() const noexcept { return records_; }
private:
    std::vector<tracing::SpanRecord> records_{};
};
```

That is the full contract — the provider does the rest.

## 11. Configuration

`ValidatedTracerProviderConfig` is an immutable private-storage value built
through its nested `Builder`, validated `from_json` or
`make_validated_tracer_provider_config()`; the former raw `TracerProviderConfig`
DTO is removed (ADR 0120). Its accessors:

| Accessor | Default | Meaning |
|---|---|---|
| `background_cpus()` | empty | consumer CPU pool (configured through the builder) |
| `max_tracers()` | 16 | effective tracer-pool limit (≤ 64) |
| `max_spans_per_window()` | 0 | span-rate budget (0 = unlimited) |
| `window_ns()` | 0 | rate-window length (0 = unlimited) |
| `worker_poll_interval_us()` | tuning default | consumer idle-sleep ceiling (clamped 50–100 000 µs) |

`load_tracing_settings(path, out)` reads an explicit JSON file and applies
environment overrides, field by field, always populating `out` best-effort.

```cpp
tracing::Settings settings{};
const core::Status status = tracing::load_tracing_settings(path, settings);
// settings.options     — best-effort provider loader options
// settings.sinks.file  — JsonFileTraceSinkConfig
// settings.loaded   — the file existed and parsed
// settings.diagnostics — every non-fatal problem, with source and field
```

```json
{
  "max_tracers": 32,
  "max_spans_per_window": 100000,
  "window_ns": 1000000000,
  "worker_thread": { "name": "trace-consumer", "cpus": [3] },
  "sinks": {
    "file": { "path": "/var/log/nexigen/traces/spans", "rotation": "Daily",
              "max_spans_per_window": 0, "window_ns": 0 }
  }
}
```

The retired top-level `sink` object is diagnosed and ignored; only the nested
`sinks.file` schema is accepted. Environment overrides:
`NEXIGEN_TRACING_CORE_MASK`,
`NEXIGEN_TRACING_MAX_TRACERS` (clamped 1–64),
`NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW`, `NEXIGEN_TRACING_WINDOW_NS`. Precedence
is defaults → file → environment; a missing file is not a failure, and an
invalid value keeps the previous one.

## 12. Failure model and troubleshooting

| Symptom | Cause / fix |
|---|---|
| `initialize()` fails | invalid worker spec, or a required affinity step, or stamp calibration failed |
| `get_tracer` → `InvalidArgument` | scope name > 47 chars |
| `get_tracer` → `BufferFull` | raise `max_tracers` (≤ 64) |
| `get_tracer`/`flush` → `NotInitialized` | provider quiesced/destroyed |
| `span.error()` → `NotInitialized` | the tracer's provider was destroyed |
| no spans delivered | `initialize()` never ran, or `set_enabled(false)` / sampling `Drop` |
| spans vanish under load | `dropped()` shows `buffer_full` (raise `ShardCapacity`) or `slot_exhausted` (raise `MaxThreads`) |
| spans vanish at a steady rate | the span-rate budget rejected them (`rate_limited`) |
| attribute `set_attribute` returns `false` | 5th attribute, key > 15 chars, or span inactive/ended |
| long string attribute is garbage | it is a zero-copy view over storage that went out of scope — use literals/static storage |
| deep recursion produces many roots | the active-span stack is bounded at 16; deeper spans are recorded as bounded roots |
| JSONL line missing | exceeded the scratch (discarded whole, counted) or the rate budget dropped it |
| no UTC in JSONL | no published time base covers the span's instants (timestamp is `null`, never fabricated) |

## 13. Rules of thumb

1. Put the provider in **static storage or the heap** — it is ~10 MiB.
2. **Initialize before recording, flush before reading, destroy after joining.**
3. One `Tracer` per logical scope; cache the handle and the `SpanContext` — the
   hot path never resolves names.
4. Prefer RAII spans; call `end()` explicitly only when the end must precede
   scope exit.
5. Keep attributes to the four that matter; use string literals for long
   string values.
6. Never allocate, format, or lock in `on_event`, and never call `to_string()`
   on the recording path.
7. Read `dropped()` / the provider counters in your shutdown report — drops are
   a telemetry signal, not a crash.
8. Branch on every `Result` with `has_value()` / `*result` / `.error()`.

## Where to go next

* [`trace-daemon.md`](trace-daemon.md) — the central flight-recorder daemon.
* `examples/tracing/*.cpp` — two runnable, self-verifying examples.
* `openspec/specs/tracing/*` — the normative behaviour contract per capability.
