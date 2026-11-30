# Proposal

## Why

`flush()` promises that every record accepted before the call has reached the
sink, but the worker answers a barrier only when it observes every shard ring
empty. A producer that keeps the rings non-empty therefore starves the barrier:
the caller waits for the 10-second escape hatch and receives `SystemError` on a
healthy logger.

The same barrier also shares one `sync_error` byte between concurrent callers, so
one caller can consume another caller's failure, and it polls every 200 µs while
an idle worker may sleep for the full poll ceiling.

## What Changes

- Capture per-shard producer positions when the worker accepts a flush barrier.
  The worker drains every record accepted before that snapshot and publishes the
  barrier without waiting for records accepted afterwards. A continuously
  producing shard no longer extends the barrier.
- Serialize concurrent `flush()` callers so each caller receives the status of
  its own barrier; one caller's failure is never consumed by another.
- Wake an idle worker when a barrier arrives with atomic wait/notify instead of
  waiting for the poll ceiling, and notify on stop as well.
- Keep the existing 10-second escape hatch for a stuck worker; a healthy worker
  reaches a finite target even under sustained production.
- Expose the position snapshots needed by the target on the SPSC ring and the
  shard pool, and document the bounded barrier in the logging specs and article.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `core/spsc-ring-buffer`: add producer/consumer position snapshots used to bound
  a flush target.
- `logging/multi-producer`: define the target-bounded, serialized, wake-driven
  flush barrier.
- `logging/file-logger`: flush waits for records accepted before the barrier,
  not for a continuously refilled ring to become empty.
- `logging/console-logger`: same bounded barrier and per-caller status for the
  console writer.

## Impact

- **Code:** `include/nexigen/core/spsc_ring_buffer.hpp`,
  `include/nexigen/core/shard_pool.hpp`,
  `include/nexigen/logging/detail/producer.hpp`,
  `include/nexigen/logging/detail/async_worker.hpp`, and the logging/core tests.
- **Performance:** producer and worker record paths are unchanged apart from a
  rare `drained_to` scan while a barrier is active. No allocation, no new
  per-record atomic. Flush latency drops from the 200 µs poll/1 ms idle ceiling
  to a notification wake-up; throughput remains unchanged.
- **Concurrency:** `flush()` gains a cold-path mutex; it is control plane and
  already outside the never-block guarantee. The producer path remains
  wait-free.
- **Memory:** a `std::array<std::size_t, MaxThreads>` barrier target is held on
  the worker stack during a flush; no steady-state heap growth.
- **APIs:** additive position accessors and flush-target methods; no logger
  signature changes, no new `ErrorCode`.
- **Dependencies:** none.

## Non-Goals

- Adding a `Timeout`/`Busy` error code; the stuck-worker escape hatch stays
  `SystemError`.
- Changing sink error latching, drop-summary content, ring sizing, batching, or
  the file/console write formats.
- Per-request lock-free error rings; concurrent flush calls are serialized.
- Changing `quiesce()` or shutdown drain semantics.
