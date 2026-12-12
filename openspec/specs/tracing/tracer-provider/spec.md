# tracing/tracer-provider Specification

## Purpose

Defines the TracerProvider → Tracer → ScopedSpan factory hierarchy: the pre-allocated per-thread SPSC shard pool, the CPU-pinned background consumer, runtime enable and sampling control, drop visibility, and shutdown drain.

## Requirements

### Requirement: Provider and tracer factory hierarchy

`TracerProvider` SHALL be the only source of `Tracer` instances: `get_tracer(scope_name)` returns an existing tracer for a repeated scope name and a distinct tracer for a new name; tracers are created from a pre-allocated pool sized by configuration, with pool exhaustion returning `BufferFull`; tracer and span construction outside the factory hierarchy SHALL fail at compile time; handles stay memory-safe until provider destruction, and once the provider is quiesced both `get_tracer` and span starts report `NotInitialized`.

#### Scenario: Repeated scope names return the same tracer

- **WHEN** `get_tracer("engine")` is called twice on one provider
- **THEN** both calls return the same tracer, whose diagnostic `to_string()` renders the scope name

#### Scenario: Distinct scope names return distinct tracers

- **WHEN** `get_tracer` is called with two different names
- **THEN** two distinct tracers are returned, each rendering its own scope name, and spans start through both concurrently

#### Scenario: Pool exhaustion is surfaced

- **WHEN** more distinct scope names are requested than the configured tracer pool holds
- **THEN** the excess request returns `BufferFull` and previously created tracers remain usable

#### Scenario: Factory-only construction is pinned at compile time

- **WHEN** a translation unit attempts to construct a `Tracer` or a `ScopedSpan` directly
- **THEN** compilation fails — only the provider hierarchy can create them

#### Scenario: Quiesced hierarchy is closed

- **WHEN** `get_tracer()` is called on a quiesced provider
- **THEN** it returns `ErrorCode::NotInitialized` and no tracer slot is claimed

### Requirement: Pre-allocated provider memory

`TracerProvider` SHALL pre-allocate its entire memory footprint at construction as one aligned block — a pool of up to `Max_threads` (32) per-thread `SpscRingBuffer` shards, each of `ShardCapacity` records, plus the per-shard accounting and tracer pool — so span recording, shard drain, and sink delivery never allocate.

#### Scenario: Recording runs allocation-free

- **WHEN** a provider is constructed and spans are started, updated, and ended across threads with the allocation counter armed
- **THEN** zero heap allocations occur after construction returns

### Requirement: Per-thread shard ownership

Each producer thread SHALL own exactly one exclusive shard acquired through `thread_local` slot registration with no lock and no CAS on the steady path; slots are never recycled, and threads beyond the `Max_threads` pool are dropped and counted rather than blocked.

#### Scenario: Up to 32 producer threads get exclusive shards

- **WHEN** 32 distinct threads each start and end spans on one provider
- **THEN** every span drains exactly once, and no thread's shard interleaves with another's slot storage

#### Scenario: Threads beyond the pool drop visibly

- **WHEN** a 33rd distinct thread starts spans on a pool whose 32 slots are claimed
- **THEN** those spans drop without blocking, `slot_exhausted` counts them, and the first 32 threads are unaffected

### Requirement: CPU-pinned background consumer

`TracerProvider` SHALL run its existing background consumer (`std::jthread`) with a configured `ThreadSpec` instead of a uint64 core mask. The consumer SHALL self-apply the spec before `binding_.start` and before its first delivery, supporting CPUs above 63, naming, and Other/FIFO/RR scheduling; a zero/empty set inherits OS placement. It SHALL drain registered shards round-robin with bounded slices while producers never wait. Best-effort failures SHALL remain visible without stopping delivery; required failures SHALL make `initialize()` fail and join the worker before its drain loop. Idle behavior SHALL retain `nexigen::runtime::WorkerTuning` unchanged.

#### Scenario: Worker affinity matches the configured mask

- **WHEN** a provider has valid worker attributes and its consumer delivers a span
- **THEN** the requested name, affinity, policy, and priority were applied before that delivery and are reflected in the startup report

#### Scenario: CPU above 63 is supported

- **WHEN** the worker spec contains a permitted CPU above 63
- **THEN** the consumer uses it without truncating to the compatibility mask

#### Scenario: Pin failures are visible without stopping the pipeline

- **WHEN** an affinity or scheduler request fails under `BestEffort`
- **THEN** the startup snapshot reports the failure, the consumer still runs with any applied attributes, and spans drain

#### Scenario: Required failure rolls back initialization

- **WHEN** an attribute request fails under `Required`
- **THEN** `initialize()` returns `SystemError`, the sink is not started, the worker does not enter its drain loop, and destruction is safe

#### Scenario: Idle consumer wake-ups are bounded by the ceiling

- **WHEN** a provider runs idle with the default ceiling
- **THEN** its consumer thread performs on the order of one wake-up per ceiling interval (≈1 ms), not one per 200 µs, and a raised ceiling reduces the rate proportionally

#### Scenario: Per-shard FIFO and fair drain hold

- **WHEN** multiple producer threads record spans concurrently and the sink drains them
- **THEN** each thread's spans drain in that thread's start order, and no shard is starved by a flooded sibling

#### Scenario: Producers never wait on the worker

- **WHEN** the worker is momentarily delayed and producers keep ending spans
- **THEN** every producer operation completes in bounded time — delays surface only as counted drops, never as blocking

### Requirement: Dynamic runtime control

`TracerProvider` SHALL support runtime enable/disable and sampling decision control through relaxed atomics read once per span start: a disabled provider or a `Drop` decision short-circuits at approximately 1 nanosecond, and a control change made by any thread is visible to subsequent spans on every thread without locks or ordering handshakes.

#### Scenario: Disable and re-enable mid-run

- **WHEN** a provider records spans, is disabled mid-run, records more spans, and is re-enabled
- **THEN** only the spans started while enabled drain, and the spans started after re-enable drain normally

#### Scenario: Sampling control is immediate

- **WHEN** the sampling decision is switched from `RecordAndSample` to `Drop` and back between span starts
- **THEN** exactly the spans started under `RecordAndSample` drain

#### Scenario: Control reads need no synchronization

- **WHEN** one thread repeatedly flips control while another repeatedly starts spans
- **THEN** no mutex, condition variable, or CAS loop participates in span start, and every drained record reflects the decision that was active at its start

### Requirement: Drop visibility

The provider SHALL expose a `dropped()` snapshot counting each drop cause separately — `buffer_full` (a caller's shard was full), `rate_limited` (the configured span-rate budget rejected the span), `slot_exhausted` (no free shard slot) — readable at any time from any thread as a relaxed aggregate observation, never as synchronization; sampling-filtered spans are not counted as drops.

#### Scenario: Full shards count as buffer_full

- **WHEN** spans end into a shard that is full while the consumer is stalled
- **THEN** each rejected push increments `buffer_full` and nothing else, and the count equals the number of rejected spans

#### Scenario: The span-rate budget counts rate_limited

- **WHEN** a provider has a per-window span budget configured and producers exceed it within one window
- **THEN** the excess spans are rejected before queue interaction and `rate_limited` counts them exactly

#### Scenario: Sampling is not a drop

- **WHEN** spans are short-circuited by disable or `Drop` sampling
- **THEN** all three drop counters remain at zero

### Requirement: Shutdown drain and flush barrier

`TracerProvider` destruction SHALL stop the worker, drain every accepted record to the sink, and leave no record accepted before destruction undelivered; a quiesced provider SHALL NOT drain or touch its sink again. A `flush()` control-plane barrier SHALL return only after every span accepted before the call is sink-durable. If the consumer is no longer running, `flush()` SHALL fail promptly instead of waiting the full escape-hatch timeout. A repeated `initialize()` on a provider whose consumer already exited SHALL report `SystemError` rather than claim initialization succeeded. Operations on handles after provider destruction or after quiescence SHALL fail with `NotInitialized` rather than corrupt state.

#### Scenario: Destruction does not lose accepted records

- **WHEN** producers end spans and the provider is destroyed immediately after
- **THEN** every span accepted before destruction is delivered to the sink before the destructor returns

#### Scenario: Flush waits for durability

- **WHEN** spans are ended and `flush()` is called
- **THEN** the call returns only after those spans have drained and the sink's flush has completed, surfacing sink errors

#### Scenario: Flush fails fast after the consumer stops

- **WHEN** `flush()` is called while or after the consumer has stopped
- **THEN** it returns `SystemError` promptly instead of sleeping for the full timeout

#### Scenario: Repeated initialization notices a dead consumer

- **WHEN** `initialize()` is called again after the consumer exited without quiescence
- **THEN** it returns `SystemError` and does not report a healthy initialized provider

#### Scenario: Dead handles report NotInitialized

- **WHEN** a tracer handle outlives its provider and starts a span
- **THEN** the operation fails with `NotInitialized` and no memory error or sanitizer diagnostic occurs

#### Scenario: Quiesced provider is not drained again

- **WHEN** a provider that has already been quiesced is destroyed
- **THEN** the destructor performs no drain, no sink flush, and no sink stop, and no duplicate record reaches the sink
### Requirement: Provider serialization surfaces

`TracerProvider`'s configuration SHALL provide member/free `to_string`, full `to_json`/`from_json` round-trip, and `std::formatter`, including its complete worker thread spec; the provider, its `Tracer` handles, and its drop snapshot SHALL provide member/free `to_string` and `std::formatter`, plus `to_json` with deliberately no `from_json` since they are factory-bound live objects.

#### Scenario: Provider config round-trips through JSON

- **WHEN** a configuration (worker thread spec with CPUs above 63 and RR priority, tracer pool size, span-rate budget, worker poll interval) is serialized and parsed back
- **THEN** every field survives the round-trip under `JSON_NOEXCEPTION=1`, and `std::format` renders the `to_string()` text

#### Scenario: Handles and snapshots render diagnostics

- **WHEN** `to_string()` is evaluated on the provider, a tracer, and a drop snapshot
- **THEN** the provider renders its configuration and state, the tracer renders its scope name, the snapshot renders per-cause counts, and in each case `std::format("{}", value)` equals the member's text

#### Scenario: Live provider objects are not deserializable

- **WHEN** a translation unit attempts `from_json` into a `TracerProvider`, `Tracer`, or the drop snapshot type where none exists
- **THEN** compilation fails for the provider and tracer (no overload exists), while the drop snapshot — a value type — parses successfully

### Requirement: Meter counters for started and dropped spans

`TracerProvider` SHALL take the meter as its last template parameter, defaulted to
`core::NullMeter`, and create counters for `started`, `dropped.buffer_full`, and
`dropped.slot_exhausted`. `dropped.rate_limited` SHALL remain in the `dropped()` snapshot only,
because it is counted inside `Tracer::start_span`. The existing `dropped()` snapshot SHALL remain
unchanged, and a `NullMeter` provider SHALL contain no counter code.

#### Scenario: Started span increments the counter

- **WHEN** a sampled span is started
- **THEN** `started` advances by one

#### Scenario: Each drop cause has its own counter

- **WHEN** a span is dropped by a full shard or by slot exhaustion
- **THEN** only the matching `dropped.*` counter advances

#### Scenario: Rate-limited drops stay in the snapshot

- **WHEN** the span-rate budget rejects a span
- **THEN** `dropped().rate_limited` advances and no metric counter is written

#### Scenario: Snapshot and counters agree

- **WHEN** a test produces a known number of spans and metered drops per cause
- **THEN** the cumulative counters and the corresponding `dropped()` fields report the same totals

#### Scenario: Null meter removes counter code

- **WHEN** a provider is instantiated without an explicit meter
- **THEN** it uses `core::NullMeter` and the span counters compile away

### Requirement: Explicit provider quiescence

`TracerProvider::quiesce() noexcept` SHALL return `core::Status`, drain accepted spans through the flush barrier, stop and join the consumer, close the sink, seal the provider, and publish the liveness flag while keeping pool and tracer storage alive. It SHALL be idempotent, allocate nothing, and throw nothing.

#### Scenario: Accepted spans are delivered

- **WHEN** spans are ended and `quiesce()` is called
- **THEN** every span accepted before the call is delivered to the sink and the sink is closed before the call returns

#### Scenario: Handles stay memory-safe while span starts close

- **WHEN** a tracer obtained before `quiesce()` starts a span afterwards
- **THEN** the call returns an inactive guard with `ErrorCode::NotInitialized` and no memory error or sanitizer diagnostic occurs

#### Scenario: Repeated quiescence is harmless

- **WHEN** `quiesce()` is called twice
- **THEN** the second call returns success, the sink is not contacted again, and no sanitizer reports a problem

#### Scenario: Destruction does not drain twice

- **WHEN** a quiesced provider is destroyed
- **THEN** the destructor skips the drain and sink control calls, and storage is released without allocating

#### Scenario: Spans already in flight

- **WHEN** a span started before `quiesce()` ends after it
- **THEN** the record is enqueued or dropped by the existing ring policy without a memory error, and it is never delivered

#### Scenario: Diagnostics remain available

- **WHEN** `to_string()`, the worker report, or the drop snapshot is read after `quiesce()`
- **THEN** each returns its normal content and no memory error occurs

### Requirement: Provider diagnostics binding

`TracerProvider` SHALL expose `bind_diagnostics(DiagnosticBinding) noexcept -> core::Status` with a templated logger convenience and `delivery_status() const noexcept -> core::Status` reporting the last consumer delivery and sink-flush result. The binding SHALL be installable only in configuration mode — before `initialize()` starts the consumer or while the provider is not running and not sealed; a bind attempt on a running or sealed provider SHALL return `ErrorCode::Conflict` and leave the previous binding unchanged. The status SHALL be readable without draining, flushing, or contacting the sink.

#### Scenario: Configuration binding succeeds

- **WHEN** a binding is installed before `initialize()`
- **THEN** it returns success and later transitions reach the callback

#### Scenario: Live rebinding is rejected

- **WHEN** `bind_diagnostics` is called while the consumer is running
- **THEN** it returns `ErrorCode::Conflict`, the previous binding stays installed, and the worker never observes a torn 16-byte binding

#### Scenario: Sealed provider rejects binding

- **WHEN** `bind_diagnostics` is called after quiescence
- **THEN** it returns `ErrorCode::Conflict` and no event is emitted

#### Scenario: A bound callback receives provider events

- **WHEN** a provider with a bound callback reports a transition
- **THEN** the callback receives exactly one event and the provider retains no ownership of the logger

#### Scenario: Unbound provider stays silent

- **WHEN** no binding is installed and delivery fails
- **THEN** no callback is invoked and `delivery_status()` still exposes the failure

#### Scenario: Status is pollable without I/O

- **WHEN** `delivery_status()` is read between spans
- **THEN** it returns the last result without draining, flushing, or contacting the sink

### Requirement: Provider diagnostic transitions

A bound provider SHALL emit `Started` once after the consumer starts, `Degraded` on the first failing transition, `Recovered` when delivery succeeds again, and `Quiesced` after sealing — at most one event per transition. Emission SHALL be cold-path only, SHALL allocate nothing, and SHALL stop after quiescence.

#### Scenario: Start is reported once

- **WHEN** a bound provider starts its consumer
- **THEN** exactly one `Started` event is delivered

#### Scenario: A failing delivery degrades once

- **WHEN** sink delivery or the flush barrier fails repeatedly
- **THEN** exactly one `Degraded` event carrying the first error is delivered, and later identical failures deliver nothing

#### Scenario: Recovery is reported

- **WHEN** delivery succeeds after a reported failure
- **THEN** exactly one `Recovered` event is delivered and the next failure reports again

#### Scenario: Quiescence is reported last

- **WHEN** `quiesce()` completes and the provider is sealed
- **THEN** exactly one `Quiesced` event is delivered and no later event is emitted

### Requirement: Decomposed tracer start path preserves hot-path latency

`Tracer::start_span` SHALL remain a single inline, allocation-free, lock-free function that returns the `ScopedSpan` guard as a prvalue (guaranteed copy elision). Helpers extracted from it SHALL be `inline` and `noexcept`, and SHALL NOT add heap allocation, locking, or virtual dispatch on the span-start path.

#### Scenario: Start-span latency benchmarks are unchanged

- **WHEN** the existing start-span latency benchmarks run after the decomposition
- **THEN** the gate time of `start_span` is unchanged within measurement noise

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 12 as measured by lizard over `include/nexigen/tracing/tracer.hpp`.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `include/nexigen/tracing/tracer.hpp`
- **THEN** no function in the file exceeds complexity 12
