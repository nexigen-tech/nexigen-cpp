# Spec Delta

## MODIFIED Requirements

### Requirement: Pre-allocated per-thread shard array

Each async logger SHALL own a pre-allocated `SpscShardRing` array with compile-time
count and per-shard capacity. `LoggerOptions::max_producer_threads` (default 32) and
`spsc_ring_buffer_capacity` (default 128) are validated requests only; explicit requests
above instantiation SHALL be rejected. Each shard carries `LogRecord`s with power-of-two
`ShardCapacity`. All storage SHALL exist before any thread's first log call; steady
state SHALL allocate nothing.

#### Scenario: Shards are static storage

- **WHEN** a logger is constructed and initialized
- **THEN** all `MaxThreads` ring arrays are resident (verified by a steady-state allocation counter showing zero growth across multi-thread logging)

#### Scenario: Each shard keeps SPSC wait-free layout

- **WHEN** shard internals are inspected in static assertions
- **THEN** every shard is a distinct cache-line-aligned SPSC ring with its own producer and consumer index cells (no shared write index across shards)

### Requirement: Sharded drop accounting without contention

Throttle/buffer-full drops SHALL count per shard by its owning producer via relaxed
atomic `fetch_add` on that shard's pending and cumulative cells (no cross-shard counter
or non-atomic RMW). Slot-exhaustion drops SHALL count in global cells since a slotless
thread owns no shard. `dropped()` SHALL return cumulative `rate_limited`, `buffer_full`,
`slot_exhausted`, `throttled` totals over all shards and global cell; a monotonic
snapshot, not linearized.

#### Scenario: Full shard drops only that shard's producer

- **WHEN** one thread's shard is full while other threads' shards have room
- **THEN** only the full-shard producer's records are dropped and counted, and
  the other threads continue accepting

#### Scenario: Snapshot aggregates all shards

- **WHEN** `dropped()` is called from any thread after drops on several shards,
  including token-bucket throttled drops
- **THEN** the returned statistics are the sum over all shards for the
  per-shard causes plus the global slot-exhaustion total, and a later summary
  reset of pending cells does not make the cumulative totals decrease

#### Scenario: Consumer is the only resetter of reported cells

- **WHEN** an owner thread commits new drops with `fetch_add` while a snapshot
  or reset of the same pending cell happens on the consumer thread
- **THEN** each increment survives as an atomic update, TSan reports no race,
  and no reset can observe a torn or self-decremented value

#### Scenario: Throttled drops are a separate audited cause

- **WHEN** three token-bucket drops occur on one shard
- **THEN** `dropped().throttled` and the `suppressed_rate_total` meter each grow
  by three, independently of `rate_limited`

### Requirement: Drop summaries are synthesized by the worker

On a flush control barrier, the background worker SHALL synthesize the drop summary for
shards with pending drops — same text contract, one per flush — only to the sink. It
SHALL report pending per-shard `rate_limited`, `buffer_full`, `throttled` counts plus
the pending global `slot_exhausted` claim, taken atomically so one summary reports it.
Non-owner threads SHALL NOT push into shards they do not own; only the owner
`try_push`-es, other access being consumer `pop`.

#### Scenario: Foreign-thread flush never touches another shard's ring

- **WHEN** a producer thread has pending buffer-full drops and a different
  application thread (not the ring owner) completes the flush barrier under
  ThreadSanitizer while the owner keeps logging
- **THEN** no summary is pushed into the owner's ring by the flushing thread,
  TSan reports no data race on the shard ring's cells, and the summary appears
  exactly once in the sink stream after the barrier returns

#### Scenario: Flush-time summary content is unchanged

- **WHEN** records were dropped (rate-limited, buffer-full, throttled or
  slot-exhausted) before the flush and the flush barrier completes
- **THEN** the sink stream contains one warning line reporting the exact pending
  per-cause counts, followed by the sink synchronization

#### Scenario: No drops means no summary

- **WHEN** the flush barrier completes while all pending drop cells are zero
- **THEN** no summary record is added to the sink stream

### Requirement: Reported drop cells reset after synthesis

After synthesis a summary SHALL reset exactly the cells it carried: the shard's
`rate_limited`, `buffer_full`, `throttled` cells and claimed `slot_exhausted` count.
Cumulative totals SHALL never reset. Drop counters persist between barriers so later
drops reach the next summary, which SHALL NOT repeat counts when no new drops occurred.
A failed owner `try_push` SHALL preserve pending cells and restore the `slot_exhausted`
claim.

#### Scenario: Reported counters are not re-reported

- **WHEN** a flush barrier reports and resets a shard's pending cells and the
  owner logs no further drops before a second flush barrier
- **THEN** the second flush produces no duplicate summary for the same counts

#### Scenario: Slot exhaustion is reported once

- **WHEN** one slot-exhaustion drop occurs and two flush barriers complete with
  no new drops in between
- **THEN** exactly one summary carries `slot-exhausted: 1`, the second flush
  emits no summary, and `dropped().slot_exhausted` remains cumulative

#### Scenario: Drops accumulating after a summary reach the next summary

- **WHEN** the owner thread commits further drops after a flush summary was
  synthesized and then stops, and a second flush barrier completes
- **THEN** the second summary reports only the counts accumulated after the
  first summary

#### Scenario: Owner and worker summaries do not double-report

- **WHEN** an owner window summary and a worker flush summary claim the same
  pending per-shard cells concurrently
- **THEN** exactly one summary owns the counts, the other observes zero, and
  the sink stream carries each drop exactly once

#### Scenario: Failed owner push retries the same counts

- **WHEN** the owner's summary `try_push` fails because its ring is full
- **THEN** the per-shard pending cells and the slot-exhausted claim are
  preserved, and a later summary after the ring drains reports them once

### Requirement: Consumer sink contract

The sink SHALL satisfy `core::concepts::LifecycleSink<Sink, Record>`, with
`on_event(const Record&) noexcept`, `flush() noexcept -> core::Status` and
`start`/`stop`; `handle`/`synchronize` SHALL NOT remain. The worker SHALL inspect
`on_event`'s `Status`: the first non-OK since the previous flush SHALL be returned and
cleared by the next `flush()` earlier event failure beats flush failure. Sinks MAY
expose `on_batch_end() noexcept`, called after each non-empty batch and shutdown.

#### Scenario: Sink is checked at compile time

- **WHEN** a logger is instantiated with a consumer sink
- **THEN** the sink is constrained by `core::concepts::LifecycleSink` and a missing member fails the
  build

#### Scenario: Delivery uses on_event

- **WHEN** the worker drains a record
- **THEN** it invokes `on_event(record)` and never `handle`

#### Scenario: Flush uses the shared name

- **WHEN** a flush barrier completes
- **THEN** the worker invokes `flush()` and surfaces its `core::Status`

#### Scenario: Start and stop are part of the contract

- **WHEN** a sink owns setup or teardown
- **THEN** the worker calls `start()` before the first record and `stop()` after the final drain

#### Scenario: Sink event failure is surfaced by the next flush

- **WHEN** `on_event()` returns a non-OK status for a drained record and a flush barrier follows
- **THEN** the flush returns that error, no later successful event masks it, and the failure is
  reported once

#### Scenario: Failure report is cleared and draining continues

- **WHEN** a flush reports an event failure and the sink accepts later records without a new
  failure
- **THEN** the next flush returns OK, and the later records were still delivered to the sink

#### Scenario: Batch-aware sink receives the batch boundary

- **WHEN** a sink exposes `on_batch_end()` and the worker drains a non-empty bounded batch
- **THEN** the hook is called once after the batch, and again after the final shutdown drain

### Requirement: Meter counters for accepted and dropped records

Async loggers SHALL take the meter as last template parameter (default
`core::NullMeter`), with `MultiThreaded` counters for `accepted`,
`dropped.rate_limited`, `dropped.buffer_full`, `dropped.slot_exhausted`,
`suppressed_repeat_total`, `suppressed_rate_total`. Single-threaded cells are invalid.
`dropped()` stays unchanged; suppression totals only via meter. With a meter,
counter-creation failure SHALL fail `initialize`/`bind_meter` with provider error;
`NullMeter` loggers have no counter code.

#### Scenario: Accepted record increments the counter

- **WHEN** a record is accepted into the producer shard
- **THEN** `accepted` advances by one

#### Scenario: Each drop cause has its own counter

- **WHEN** a record is dropped by the throttle, by a full shard, or by slot
  exhaustion
- **THEN** only the matching `dropped.*` counter advances

#### Scenario: Suppression causes have their own counters

- **WHEN** records are suppressed by repeat suppression or by the token bucket
- **THEN** `suppressed_repeat_total` and `suppressed_rate_total` advance for
  their own cause and the drop counters do not

#### Scenario: Snapshot and counters agree

- **WHEN** a test drops a known number of records per cause
- **THEN** the cumulative drop counters and the `dropped()` snapshot report the
  same totals

#### Scenario: Multi-threaded producers count without a race

- **WHEN** several producer threads record through one logger with a meter
- **THEN** the counters use multi-threaded storage, ThreadSanitizer reports no
  data race, and the aggregate equals the number of recorded events

#### Scenario: Counter creation failure fails initialization

- **WHEN** the supplied meter cannot create one of the required counters
- **THEN** logger initialization returns the provider error and the worker does
  not start

#### Scenario: Null meter removes counter code

- **WHEN** a logger is instantiated without an explicit meter
- **THEN** it uses `core::NullMeter` and the counter code compiles away

### Requirement: Adopted slots start from clean producer state

On adoption the shard's throttle window, token window and repeat-suppression tracking
SHALL start empty, never inheriting previous suppression state. Pending drop cells and
cumulative totals SHALL survive adoption so unreported drops are reported exactly once
by the next summary. The thread-local cache SHALL bind to pool instance identity so a
destroyed pool's entry never resolves to another pool at the same address; a destructor
whose pool is gone SHALL do nothing.

#### Scenario: New owner is not suppressed by the previous owner's repeats

- **WHEN** a thread with repeat suppression enabled logs the same message many
  times, exits, and a new thread with the same message adopts the slot
- **THEN** the new thread's first record is accepted and no suppression count
  from the previous owner leaks into its window

#### Scenario: Unreported throttled drops survive adoption

- **WHEN** a thread is throttled, exits before a summary reports the pending
  `throttled_count`, and a new thread adopts the slot
- **THEN** the pending throttled count is preserved, the next summary reports it
  exactly once, and the cumulative `dropped().throttled` total is unchanged

#### Scenario: Stale cache entry never adopts another pool's slot

- **WHEN** a pool is destroyed and a new pool is constructed at the same
  address, and the old thread-local entry is consulted
- **THEN** the stale entry is discarded and the new pool hands out its own slot,
  with no record routed into the destroyed pool's shard

#### Scenario: Destructor after pool destruction is a no-op

- **WHEN** a producer thread exits after its logger has been destroyed
- **THEN** the registration destructor performs no memory access through the
  destroyed pool and the process does not crash
