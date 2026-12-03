# Design

## Context

See `proposal.md` — Why. The change-detection generation counter added in `metrics-change-detection-publishing` is bumped only on the finite-value recording path:

```
record(value)
  NaN/negative  -> ignored_++        (no generation bump)
  == 0 (expo)   -> zero_count_++     (no generation bump)
  beyond-32 (MT)-> dropped_++        (no generation bump)
  finite        -> value + generation++   (the only bump)
```

So `generation()` is a *value* counter. The published `MetricRecord` also carries `ignored_samples`, `dropped_samples`, and `zero_count`, which change independently of the value; under `publish_unchanged == false` a change to one of those is silently omitted. Reset semantics differ per counter:

| counter | reset on `ResetOnRead`? | monotonic? |
|---|---|---|
| `ignored_` (stats/explicit/expo) | no (cumulative) | yes |
| `dropped_` (stats) | no (cumulative) | yes |
| `zero_count_` (expo) | **yes** (`exchange(0)`) | no |

## Goals / Non-Goals

**Goals:**

- `generation()` advances on every published-observable mutation, including `ignored_samples`, `dropped_samples`, and `zero_count`.
- The counter stays monotonic across `ResetOnRead` resets (including `zero_count`'s exchange).

**Non-Goals:**

- No change to `publish_unchanged` default, `change_detection_active` gating, or the finite-value hot path.
- No change to `counter`/`gauge`/`state` (their generation already tracks every mutation).

## Decisions

### D1. Fold the cumulative diagnostic counters into `generation()`

`ignored_` and `dropped_` are cumulative and never reset, so they are already monotonic. Fold them directly into the aggregate generation, so no new state or hot-path write is needed:

- `DescriptiveStatistics::generation()`: `value_generation + ignored_.load(relaxed) + dropped_.load(relaxed)`.
- `ExplicitBucketHistogram::generation()`: `value_generation + ignored_.load(relaxed)`.
- `ExponentialHistogram::generation()`: `value_generation + ignored_.load(relaxed) + zero_generation_.load(relaxed)` (see D2).

A NaN/negative sample bumps `ignored_`, so `generation()` advances and the record is published; a statistics sample beyond the shard pool bumps `dropped_` likewise.

### D2. Monotonic `zero_generation_` for the exponential zero count

`zero_count_` resets on `ResetOnRead` (exchanged to 0 at harvest), so it cannot be folded into `generation()` without making the counter non-monotonic (a reset would drop the aggregate and cause a false publish). Add a monotonic `std::atomic<std::uint64_t> zero_generation_{0}` bumped with `fetch_add(1, relaxed)` on the exponential zero path (shared, exactly like the `zero_count_` write it accompanies), and read it in `generation()` as D1. A new zero after a reset still advances `generation()`.

### D3. Tests

Add change-detection tests in `metric_provider_test.cpp`:

- Exponential histogram: record only zeros between harvests → the next batch includes the instrument with an updated `zero_count`.
- Statistics: record only NaN (and, under MT, a dropped sample) → the next batch includes the instrument with the updated diagnostic counter.
- `ResetOnRead` statistics/histogram: idle harvest after a published window → omitted; record → published.

## Risks / Trade-offs

- **[Cold-path cost]** `generation()` now sums extra shared atomics (`ignored_`/`dropped_`/`zero_generation_`). → Mitigation: `generation()` runs on the harvest cold path, not the recording path; the extra loads are relaxed.
- **[Zero-path RMW]** the exponential zero path gains one relaxed `fetch_add` on a shared atomic. → Mitigation: the path already performs `zero_count_.fetch_add` (shared RMW), so the added RMW matches the existing contention profile; zeros are rare.
- **[Monotonicity]** folding a counter that were ever reset would break the "changed" signal. → Mitigation: only the cumulative counters are folded; `zero_count_` is deliberately excluded in favor of `zero_generation_`.

## Migration Plan

1. Fold `ignored_`/`dropped_` into `generation()` for statistics/explicit/exponential; build + test.
2. Add `zero_generation_` to the exponential histogram and bump it on the zero path; build + test.
3. Add the change-detection diagnostic and `ResetOnRead` tests.
4. Full matrix: Debug/Release/ASan/TSan, `nexigen_complexity_gate`, `graphify update .`, `openspec validate`.

Rollback: revert the `generation()` folds and the `zero_generation_` bump; behavior returns to the previous (buggy) omission.
