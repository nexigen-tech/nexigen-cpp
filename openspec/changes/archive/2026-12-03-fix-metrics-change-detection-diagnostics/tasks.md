# Tasks

## 1. Fold cumulative diagnostic counters into generation()

- [x] 1.1 In `DescriptiveStatistics::generation()`, add `ignored_.load(relaxed) + dropped_.load(relaxed)` to the value generation. Verify: `descriptive_statistics_test` passes unchanged and a NaN-only record now advances `generation()` (covered by task 3.2).
- [x] 1.2 In `ExplicitBucketHistogram::generation()`, add `ignored_.load(relaxed)` to the value generation. Verify: `explicit_histogram_test` passes unchanged.
- [x] 1.3 In `ExponentialHistogram::generation()`, add `ignored_.load(relaxed)` to the value generation. Verify: `exponential_histogram_test` passes unchanged.

## 2. Monotonic zero generation

- [x] 2.1 Add `std::atomic<std::uint64_t> zero_generation_{0}` to `ExponentialHistogram` and bump it (`fetch_add(1, relaxed)`) on the zero path in `record()` (both ST and MT), and include it in `generation()`. Verify: `exponential_histogram_test` (including the ResetOnRead exact-total and scale-restore cases) passes under Debug, TSan, and ASan.

## 3. Change-detection diagnostic tests

- [x] 3.1 Add a test that with `publish_unchanged = false`, an exponential histogram recording only zeros between harvests is published with an updated `zero_count`. Verify: the new test passes.
- [x] 3.2 Add a test that a statistics instrument recording only NaN (and, under MT, a dropped sample) between harvests is published with the updated diagnostic counter. Verify: the new test passes.
- [x] 3.3 Add a test that a `ResetOnRead` statistics/histogram is omitted when idle after a published window and published again after recording. Verify: the new test passes under TSan.

## 4. Verification

- [x] 4.1 Build and pass 100% of unit tests under Debug, Release (with latency gates), TSan, and ASan. Verify: 59/59 suites pass in each build.
- [x] 4.2 Run `nexigen_complexity_gate`, `openspec validate fix-metrics-change-detection-diagnostics --strict`, and `graphify update .`. Verify: gate green, change valid, graph rebuilt.
