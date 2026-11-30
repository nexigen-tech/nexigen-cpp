# Spec Delta

## MODIFIED Requirements

### Requirement: Drop reporting moves to snapshots

Because record methods no longer return a per-call `Status`, the system SHALL
report every drop exclusively through logger-level snapshot surfaces
(`dropped()` statistics covering rate-limited, buffer-full, slot-exhausted and
throttled causes) and the in-stream drop-summary record, so a caller never
needs a per-call return value to audit losses. `dropped()` SHALL return
cumulative, monotonic totals; summary resets SHALL affect only the pending
cells, never the public totals. `DroppedStats` SHALL provide `to_string()`,
`std::formatter`, and non-throwing `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`, and the serialized form SHALL include every drop cause,
including `throttled`.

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
