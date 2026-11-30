# Design

## Context

See `proposal.md` - Why. The current worker answers a barrier only in the
`n == 0` branch:

```cpp
while (n < 64 && producer_->pop(rec)) { ... }
if (n != 0) {
    call_batch_end(sink);
    continue;                 // flush_.requested is not examined
}
const std::uint64_t req = flush_.requested.load(std::memory_order_acquire);
```

A producer that keeps the rings populated prevents the branch forever. The same
`FlushCell` holds one `sync_error` byte for all callers, and `flush()` polls
`drained` every 200 us while an idle worker sleeps up to the poll ceiling.

The new design keeps the producer and sink contracts unchanged. It changes what a
barrier waits for and how callers are serialized.

## Goals / Non-Goals

**Goals:**

- A barrier completes after the records accepted before its snapshot, even if
  producers keep enqueueing.
- Each concurrent caller receives its own barrier status.
- An idle worker wakes for a flush and for stop.
- No producer-path instruction, allocation, or atomic added.
- No new error code or sink API.

**Non-Goals:**

- Changing sink error latching or drop-summary content.
- Per-request lock-free error slots; flush calls are serialized.
- Changing `quiesce()` or the shutdown drain.
- Adding a new `Timeout` code; the existing 10 s escape hatch stays.

## Decisions

### D1: Bound the barrier with per-shard producer positions

`SpscRingBuffer` gains two relaxed snapshot accessors:

```cpp
[[nodiscard]] std::size_t producer_position() const noexcept {
    return producer_.tail.load(std::memory_order_relaxed);
}
[[nodiscard]] std::size_t consumer_position() const noexcept {
    return consumer_.head.load(std::memory_order_relaxed);
}
```

Both are non-linearizable observations, readable from any thread, and never used
as synchronization. The snapshot order matches the existing diagnostics
(`relaxed`), because the flush request's release/acquire pair publishes the
caller's own accepted records; other producers are concurrent by definition.

`ShardPool` gains:

```cpp
using FlushTargets = std::array<std::size_t, MaxThreads>;

[[nodiscard]] FlushTargets capture_flush_targets() const noexcept;
[[nodiscard]] bool drained_to(const FlushTargets& targets) const noexcept;
```

`capture_flush_targets()` records every shard's `producer_position()`;
`drained_to()` returns true when every shard's `consumer_position()` is at least
its target. Free shards captured at zero therefore never block a barrier. A ring
whose consumer already passed a target also satisfies it.

`Producer` exposes the same alias and forwards the two calls to its pool.

Why not wait for the rings to be empty: the producer refills them, so the barrier
has no bound. Why not drain a captured `ring_size()` count: round-robin pops can
consume newer records from another shard, so a count of pops does not identify the
records accepted before the snapshot. Absolute per-shard positions do.

The target is a local `std::array<std::size_t, MaxThreads>` on the worker stack
during a barrier; it allocates nothing and is not touched by producers.

### D2: Serialize flush callers with a control-plane mutex

`AsyncWorker` gains a `std::mutex flush_mutex_`. `flush()` holds it from the
request through the status read:

```cpp
std::lock_guard lock{flush_mutex_};
const std::uint64_t seq = flush_.requested.fetch_add(1U, std::memory_order_release) + 1U;
// wait for drained >= seq, then read sync_error
```

Because a condition-variable wait releases its own mutex while blocked,
serialization uses this separate `flush_mutex_` for the whole call and a second
`flush_wait_mutex_` only for the wait handoff; the worker takes
`flush_wait_mutex_` briefly before notifying.

This makes the single `sync_error` cell correct: no other flush can request,
publish, or read while the owner is waiting. Each caller gets its own status.

Alternative considered: a small per-request ring of `(seq, error)` slots.
Rejected because flush is cold, the ring needs collision handling, and the
mutex's only cost is serialization of an already blocking control-plane call.
The mutex is never taken by a producer or by the worker's record path.

The 10-second escape hatch remains: if the worker is stuck or the sink never
returns, the caller returns `SystemError`. With a healthy sink and a finite
target, the barrier completes.

### D3: Wake mechanism

`FlushCell` keeps its three atomics and cache-line padding. The idle worker
waits on the request counter through a condition variable so the wait has both
a timeout (the poll cadence for records) and an immediate wake for flush/stop.
`std::atomic::wait` has no timed overload in C++20, so the portable realization
uses `idle_cv_`/`idle_mutex_` with the atomic counter as the predicate:

```cpp
const std::uint64_t observed = flush_.requested.load(std::memory_order_acquire);
idle_cv_.wait_for(idle_lock, std::chrono::microseconds(backoff_us), [&] {
    return st.stop_requested() ||
           flush_.requested.load(std::memory_order_acquire) != observed;
});
```

A request does `fetch_add(release)` and then acquires `idle_mutex_` before
`notify_all()`, so a request that arrives before the wait makes the predicate
false and the wait returns at once, while one that arrives during the wait is
not lost. Spurious wake-ups simply loop through the stop-token check.

`publish_sync` keeps `sync_error.store(relaxed)` followed by
`drained.store(seq, release)`, then acquires `flush_wait_mutex_` and calls
`flush_cv_.notify_all()` (plus `drained.notify_all()`), so a waiting caller is
woken without a lost-handoff window. The caller reads `drained` with acquire
inside the predicate and then `sync_error`; the release/acquire pair publishes
the error and all writes the sink synchronization covered. The caller keeps its
10 s escape hatch with `flush_cv_.wait_until`.

`AsyncWorker::stop()` and the destructor become:

```cpp
worker_.request_stop();
wake_idle();
worker_.join();
```

so a stop request also leaves the idle wait promptly. Producers still do not
notify the worker; their shards are polled through the existing idle backoff.

### D4: Worker loop

Locals in `run_loop` hold the active barrier:

```cpp
std::uint64_t active_seq = 0;
typename Producer::FlushTargets targets{};
bool flush_active = false;
```

At the top of each sweep, if `requested > drained` and no matching barrier is
active, capture `targets` and record `active_seq`. Before popping and after each
non-empty batch, if `flush_active && producer_->drained_to(targets)`:

1. clear `flush_active`;
2. synthesize the flush drop summary (same contract as today) and signal a batch
   boundary;
3. `publish_sync(active_seq)`.

The normal round-robin drain still runs when no barrier is active. While a
barrier is active, `drained_to` scans `MaxThreads` relaxed head positions once per
batch; that is a cold scan relative to a 64-record batch and is not on the
producer path.

Records accepted after the snapshot remain in the rings and are drained by the
normal loop or the next barrier. The shutdown drain is unchanged: it pops
everything, signals a final batch boundary, publishes the latest sequence, and
stops the sink.

### D5: Status and summary ownership

`pending_event_error_` remains worker-thread only. At the target, `publish_sync`
consumes it once, calls `sink.flush()`, and publishes the combined status. With
flush serialization there is no second caller that can overwrite the cell before
the owner reads it. The existing "first event failure wins" rule is unchanged.

### D6: Tests

- `core` tests: producer/consumer positions advance on push/pop; third-thread
  snapshots; `ShardPool` target capture and `drained_to` across active/free/
  draining slots.
- `async_worker_test`: sustained producer does not starve a barrier; later
  records are not waited for; two concurrent flushes with one sink failure yield
  exactly one error and one OK; idle worker with a long poll ceiling wakes for a
  flush and for stop.
- `file_logger_test` and `console_logger_test`: a producer keeps logging while a
  flush is in progress; pre-barrier records are durable/visible and later records
  are handled by the next flush.
- Existing `flush_summary_race`, `shutdown_drain_race`, stress and quiescence
  suites remain green.

## Risks / Trade-offs

- **Flush callers serialize** -> a second caller waits behind the first. Flush is
  an explicit control-plane checkpoint, not a hot-path call; this is the chosen
  trade for exact error ownership.
- **A very slow sink still bounds the barrier by the target size** -> the 10 s
  escape hatch remains for a stuck worker; a healthy sink completes the finite
  target.
- **Mutex lock failure under `-fno-exceptions`** -> the process terminates rather
  than continuing with undefined state, consistent with other cold-path
  allocation failures. The mutex is never on a producer path.
- **A target snapshot can include records accepted concurrently with the
  request** -> the barrier waits for slightly more than the caller's own records.
  That is safe, bounded, and already allowed by "records accepted before the
  snapshot".
- **Position accessors widen the public ring surface** -> they are documented as
  relaxed diagnostics/targeting only and do not alter the SPSC contract.

## Migration Plan

1. Add the ring position snapshots and pool target methods with core tests.
2. Expose the target on `Producer` and integrate it into `AsyncWorker`.
3. Serialize `flush()`, add the wait/notify wake, and update the stop path.
4. Update the logger specs/article and run the full matrix.

Rollback is a revert; no file format, ring layout, or sink contract changes.

## Open Questions

None.
