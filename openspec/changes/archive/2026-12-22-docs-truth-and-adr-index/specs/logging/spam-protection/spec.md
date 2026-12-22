# Spec Delta

## MODIFIED Requirements

### Requirement: Repeat suppression collapses identical messages

With `enable_repeat_suppression == true`, the producer SHALL compare `source_location`,
format pointer and `arg_payload_` bytes with the previous shard message; on a match the
slot SHALL NOT be occupied and the repeat run counter SHALL increment. Each suppressed
occurrence SHALL increment cumulative `repeat_suppressed_count` for that shard. With a
meter, the logger SHALL expose the aggregate as `suppressed_repeat_total`; without one
the count stays internal.

#### Scenario: Identical consecutive messages are collapsed

- **WHEN** the same message is logged repeatedly from one thread with repeat
  suppression enabled
- **THEN** only the first message occupies a ring slot; subsequent identical
  messages increment the repeat run counter without enqueuing

#### Scenario: Suppressed summary is emitted on transition

- **WHEN** a different message arrives after repeated identical messages
- **THEN** a `[SUPPRESSED] Last message repeated N times` record precedes the
  new message in the sink output

#### Scenario: Suppressed repeats accumulate in the counter

- **WHEN** ten identical messages are logged from one thread with repeat
  suppression enabled
- **THEN** `suppressed_repeat_total` equals nine when a meter is bound, and the
  transition summary still reports the run length

#### Scenario: Disabled repeat suppression keeps every message

- **WHEN** `enable_repeat_suppression` is `false`
- **THEN** identical messages are accepted normally and
  `suppressed_repeat_total` does not advance

### Requirement: Per-shard token-bucket rate limiter

Each shard SHALL check a per-second count against `max_messages_per_sec_per_shard` (`0`
= no limit). Messages under `bypass_min_level` (default `LogLevel::Fatal`) over quota
SHALL drop in place, counted in `throttled_count_` (`alignas(64) std::atomic<uint64_t>`,
relaxed) and `throttled_total`. Pending `throttled_count_` SHALL survive adoption and
reset only when summarized; `throttled_total` never resets. Throttled records advance
`suppressed_rate_total` with a meter; at/above bypass passes.

#### Scenario: Messages at or above bypass_min_level always pass

- **WHEN** `bypass_min_level` is `LogLevel::Fatal` and the token bucket is
  exhausted
- **THEN** a `LogLevel::Fatal` record is still enqueued while a `LogLevel::Info`
  record is dropped

#### Scenario: Rate limiting is wait-free

- **WHEN** the token bucket is checked on the hot path
- **THEN** the check completes with a bounded number of relaxed atomic reads and
  compares, with no mutex, spin, yield, sleep, or CAS loop

#### Scenario: Throttled records are counted

- **WHEN** three `Info` records beyond the quota are rejected from one shard
- **THEN** `throttled_count_`, `throttled_total` and `suppressed_rate_total`
  each grow by three

#### Scenario: Unreported throttled count survives slot adoption

- **WHEN** a thread is throttled, exits before a summary reports the pending
  count, and a new thread adopts the slot
- **THEN** `throttled_count_` is preserved for the next summary and
  `throttled_total` is unchanged by the adoption
