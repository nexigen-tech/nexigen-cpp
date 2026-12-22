# Spec Delta

## MODIFIED Requirements

### Requirement: Drop reporting moves to snapshots

Drops SHALL be reported only via logger snapshots (`dropped()` covering rate-limited,
buffer-full, slot-exhausted, throttled causes) and the in-stream summary record.
`dropped()` SHALL return cumulative monotonic totals; summary resets affect only pending
cells, never totals. `DroppedStats` SHALL provide `to_string()`, `std::formatter`,
non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, including every cause.

#### Scenario: Silent drop is still auditable

- **WHEN** producers keep logging while one thread's shard ring is full and its
  calls return normally
- **THEN** `dropped()` reflects a growing buffer-full total and the drop summary
  appears in the sink once the window transitions

#### Scenario: A summary does not shrink the public totals

- **WHEN** a flush summary reports and resets a shard's pending buffer-full
  cells
- **THEN** a subsequent `dropped()` still reports the same or a larger
  buffer-full total

#### Scenario: Throttled drops are auditable

- **WHEN** token-bucket drops occur on one shard
- **THEN** `dropped().throttled` and the in-stream summary both account for
  them, and the meter exposes `suppressed_rate_total`

#### Scenario: DroppedStats formats and serializes every cause

- **WHEN** a `DroppedStats` value with non-zero rate-limited, buffer-full,
  slot-exhausted and throttled counts is rendered, formatted and JSON
  round-tripped
- **THEN** `to_string()`, `std::format("{}", stats)` and `to_json`/`from_json`
  all preserve the four counts and the total
