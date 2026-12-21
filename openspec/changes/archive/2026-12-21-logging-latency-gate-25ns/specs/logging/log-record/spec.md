# Spec Delta

## MODIFIED Requirements

### Requirement: Hot-path latency budget

An accepted log call — level check, timestamp, thread-id read, shard routing, argument packing into the record, and `try_push` — SHALL complete in at most 25 ns median latency in a Release (`-O3 -march=native`) build on dedicated hardware with strict latency gates enabled. The 25 ns gate absorbs host frequency-step noise while still detecting structural latency regressions; shared CI runners keep `NEXIGEN_STRICT_LATENCY_TESTS=OFF` and are outside the numeric gate.

#### Scenario: Release benchmark proves the bound

- **WHEN** the latency benchmark enqueues thousands of records under Release optimization with strict latency gates enabled on dedicated hardware
- **THEN** the measured median per-record enqueue latency is ≤ 25 ns

#### Scenario: Budget excludes background work

- **WHEN** the benchmark window overlaps active consumer draining, deferred formatting, JSON rendering, or file writes
- **THEN** the producer median still satisfies the budget (consumer work is never billed to the producer path)
