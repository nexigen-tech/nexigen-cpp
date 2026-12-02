# Spec Delta

## MODIFIED Requirements

### Requirement: Exponential scale configuration

`ExponentialHistogram` SHALL be created through `Meter` with a configurable `scale` (nominal ratio `base = 2^(2^-scale)`, `0 <= scale <= 20`). Every snapshot SHALL report the configured scale and the effective scale in force; the effective scale SHALL be at most the configured scale. Out-of-range scales SHALL be rejected at creation with `core::ErrorCode::InvalidArgument`.

#### Scenario: Valid scale is accepted and reported

- **WHEN** a histogram is created with scale 10 and snapshotted
- **THEN** creation succeeds, and the snapshot reports configured scale 10 and effective scale 10

#### Scenario: Out-of-range scale is rejected

- **WHEN** creation is attempted with a negative scale or a scale above 20
- **THEN** the call returns `core::ErrorCode::InvalidArgument` and registers no instrument

#### Scenario: Coarsening keeps the configured scale visible

- **WHEN** a scale-10 histogram records a range that forces coarsening and is snapshotted
- **THEN** the snapshot reports configured scale 10 and an effective scale below 10

### Requirement: Exponential histogram reset windows

With `ResetPolicy::Cumulative`, bucket counts and summary SHALL persist across reads and harvests. With `ResetPolicy::ResetOnRead`, each observation SHALL report only the samples recorded since the previous one and reset the window, in both concurrency modes. A `ResetOnRead` observation SHALL also restore the configured scale for the next window.

#### Scenario: Cumulative buckets persist

- **WHEN** a cumulative histogram is read and harvested repeatedly after recording
- **THEN** every observation reports all samples recorded so far

#### Scenario: Reset-on-read reports window samples

- **WHEN** a reset-on-read histogram records values, is harvested, records more, and is harvested again
- **THEN** each batch carries only its own window's buckets and summary

#### Scenario: Records racing a reset land once

- **WHEN** recording threads run concurrently with periodic harvests on a `MultiThreaded` reset-on-read histogram
- **THEN** the per-window counts sum to the total number of accepted samples exactly and no sanitizer reports a race

#### Scenario: Reset restores the configured resolution

- **WHEN** a reset-on-read histogram coarsens after a wide window and that window is harvested
- **THEN** the next snapshot reports the configured scale as effective and the following window records at that resolution
