# Proposal

## Why

Two deferred cleanups round out the `nexigen-chronod` refactor: the cadence
loop's absolute-deadline arithmetic is buried in `main.cpp` and untestable, and
the "scale moved by more than 1 ppm" predicate is duplicated between the
publisher and the estimator. Extracting the deadline arithmetic and sharing the
scale predicate improve testability and remove duplication.

## What Changes

- Add `detail::deadline.hpp` (`deadline_less`, `add_interval`, `next_deadline`)
  and use `next_deadline` in the daemon's `run_loop`, so the backlog-skip
  behavior is a pure, unit-tested function.
- Add `detail::scale_moved_ppm` and use it in both `TimeBasePublisher::row_changed`
  and `TimeBaseEstimator::is_significant_change`, removing the local
  `scale_difference` helper and the duplicated 1-ppm comparison.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are refactors and testability improvements with no spec-level
behavior change (`skip_specs: true`).

## Impact

- `include/nexigen/chrono/detail/deadline.hpp` (new),
  `include/nexigen/chrono/detail/domain_map.hpp` (new `scale_moved_ppm`).
- `tools/nexigen-chronod/main.cpp` — `run_loop` uses `next_deadline`.
- `src/chrono/time_base_publisher.cpp`,
  `src/chrono/time_base_estimator.cpp` — shared 1-ppm predicate.
- `tests/chrono/time_base_test.cpp` — new `deadline_arithmetic` suite.

Performance and allocation: none; the loop stays cold and the comparison is now
overflow-free (division instead of a 64-bit product).
