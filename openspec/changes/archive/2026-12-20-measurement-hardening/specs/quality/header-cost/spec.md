## ADDED Requirements

### Requirement: Compile-cost decisions separate graph metrics from timing

Deterministic include-graph metrics SHALL decide compile-surface budget changes; sampled timing SHALL be corroborating evidence only. Sampled runs SHALL discard a warmup, interleave headers across repeated rounds, and record per-header spread; an unchanged control header drifting beyond the documented noise bound SHALL make timing inconclusive and SHALL NOT justify a budget change.

#### Scenario: Graph metrics remain the decision authority

- **WHEN** a compile-surface change proposes a build-budget, closure, JSON-free or floor adjustment
- **THEN** the decision and gate are based on deterministic include-graph metrics, and sampled timing is reported only as corroboration

#### Scenario: Interleaved warmup measurement records spread

- **WHEN** the header-cost measurement runs with the protocol enabled
- **THEN** each header has one discarded warmup, the measured rounds interleave headers in rotated order, and each row records its run count and `spread_pct`

#### Scenario: Noisy timing is inconclusive

- **WHEN** unchanged control headers drift by more than the documented 15 % median bound between before and after measurements, or a run reports an unstable spread
- **THEN** the timing result is recorded as inconclusive and is not cited as evidence for a budget change
