# Spec Delta

## MODIFIED Requirements

### Requirement: Sharded drop accounting without contention

Ring-full drops, window-throttle drops and token-bucket throttled drops SHALL
be counted per shard by its own producer with relaxed atomic `fetch_add`
operations on that shard's own pending cell and cumulative total (no
cross-shard counter on the accepted path, no non-atomic read-modify-write).
Slot-exhaustion drops SHALL be counted in the pool's global pending and
cumulative exhaustion cells, because a thread that cannot claim a slot has no
owning shard. `dropped()` SHALL return the cumulative totals for
`rate_limited`, `buffer_full`, `slot_exhausted` and `throttled` aggregated over
all shards and the global exhaustion cell; the result is a monotonic snapshot,
not a linearized view.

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

When an application thread completes the flush control barrier, the background
worker SHALL synthesize the drop summary for shards with pending drops - same
text contract, same one-summary-per-flush rule - and deliver it only to the
sink. The summary SHALL report the pending per-shard `rate_limited`,
`buffer_full` and `throttled` counts plus the pending global `slot_exhausted`
claim, and the `slot_exhausted` claim SHALL be taken atomically so exactly one
summary reports it. The flushing thread and every other non-owner thread SHALL
NOT push any record into a ring shard they do not own; a shard's ring SHALL be
`try_push`-ed only by its owner thread, every other ring access being the
consumer's `pop`.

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

After a summary is synthesized it SHALL reset exactly the pending cells whose
values that summary carried: the reporting shard's `rate_limited`,
`buffer_full` and `throttled` cells, and the claimed `slot_exhausted` count.
Cumulative totals SHALL never be reset. Drop counters SHALL persist between
flush barriers, so drops accumulating after one summary are carried by the next
one, and a summary SHALL NOT repeat counts already carried by an earlier
summary when no new drops happened in between. An owner summary whose
`try_push` fails SHALL preserve its per-shard pending cells and restore the
`slot_exhausted` claim for the next attempt.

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

### Requirement: Adopted slots start from clean producer state

On adoption the shard's throttle window, anti-spam token window and
repeat-suppression tracking SHALL start empty, so a new thread never inherits
the previous owner's suppression state. The shard's pending drop cells and
cumulative drop totals SHALL be preserved across adoption, so drops that were
not yet reported by a summary survive and are reported exactly once by the next
summary. The thread-local cache SHALL be bound to the pool instance identity,
so an entry left by a destroyed pool SHALL never resolve to a slot of a
different pool created at the same address; a destructor whose pool is already
gone SHALL do nothing.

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
