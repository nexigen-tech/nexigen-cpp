# Spec Delta

## MODIFIED Requirements

### Requirement: ex_stopwatch_histogram records measured scopes into a histogram

The example SHALL measure per-tick work with a `ScopedStopwatch` bound to a calibrated `nexigen::chrono::StampSource` and record each scope's elapsed nanoseconds into an `ExplicitBucketHistogram` created through the `MetricProvider`/`Meter` factory, with bucket bounds derived from light/heavy probe measurements so the distribution is usable in every build mode.

#### Scenario: Every tick produces exactly one histogram sample

- **WHEN** the example completes its measurement loop
- **THEN** the histogram count equals the number of measured ticks, no sample is rejected as non-finite, and the bucket counts sum to the total

#### Scenario: Bucket bounds reflect the measured envelope

- **WHEN** the histogram is created after the probe phase
- **THEN** the bounds are finite, positive and strictly increasing, and the snapshot reports them as its bucket edges
