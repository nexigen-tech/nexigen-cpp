# Proposal

## Why

The change-detection generation counter added in `metrics-change-detection-publishing` is a *value* counter, not a *record* counter: it is bumped only on the finite-value path, never on the early-return paths that increment the diagnostic counters. So `ignored_samples` (NaN/negative), `dropped_samples` (beyond the shard pool), and `zero_count` (exponential-histogram zeros) change without advancing `generation()`. Under `publish_unchanged == false` an instrument whose only mutation was to one of these counters is therefore omitted from the batch, and the change is silently dropped. `zero_count` is primary data — zeros rank below every bucket and enter percentiles — so this is not just a diagnostics gap, it loses real measurements.

## What Changes

- Make the change-detection generation a *record* counter: it advances on every `record()` call (finite, zero, NaN/negative, and dropped), so any published-observable mutation triggers a publish. Preserve the existing `publish_unchanged == true` default and the `change_detection_active` gating.
- Handle `zero_count`'s `ResetOnRead` exchange semantics so the counter stays monotonic (a new zero after a reset still advances the generation).
- Add change-detection tests for the diagnostic counters (exponential zero, statistics ignored/dropped) and a `ResetOnRead` idle→omit / record→publish sequence.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `metrics/metric-provider` — the "Harvest change-detection publishing" requirement, to state that changes to a record's diagnostic counters (`ignored_samples`, `dropped_samples`, `zero_count`) count as a change.

## Impact

- **Code**: the six instrument `record()` entry paths and their `generation()` methods (`counter`/`gauge` are unaffected — their counters already track every mutation), `descriptive_statistics.hpp`, `explicit_histogram.hpp`, `exponential_histogram.hpp`, `tests/metrics/metric_provider_test.cpp`.
- **Performance**: one extra relaxed RMW (or plain increment) only on the previously-untracked diagnostic paths, which are rare and already shared-RMW; the finite-value hot path is unchanged.
- **Memory**: none.
- **Tests**: existing suites unchanged; new diagnostic-counter and `ResetOnRead` change-detection cases.
