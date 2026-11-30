# Spec Delta

## MODIFIED Requirements

### Requirement: Per-shard token-bucket rate limiter

Each shard SHALL check a per-second message counter against
`max_messages_per_sec_per_shard` (0 = no limit). Messages below
`bypass_min_level` (default `LogLevel::Fatal`) exceeding the quota SHALL be
dropped in place (~1 ns) and counted in `throttled_count_`
(`alignas(64) std::atomic<uint64_t>`, relaxed) and in the cumulative
`throttled_total` (`std::atomic<uint64_t>`, relaxed). The pending
`throttled_count_` SHALL persist across slot adoption and SHALL be reset only
when a summary carries it; `throttled_total` SHALL never be reset. Every
throttled record SHALL also advance the `suppressed_rate_total` meter counter
when a meter is bound. Messages at or above the bypass level SHALL always pass.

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
