# Tasks

## 1. Extract the barrier helpers

- [x] 1.1 Add private `accept_pending_barrier(FlushTargets&, std::uint64_t&, bool&) noexcept` carrying the barrier-accept block (`requested > drained && (!active || supersede)` plus the capture). Verify: lizard reports it at CCN ≤ 4 and its body is byte-for-byte the old block.
- [x] 1.2 Add private `publish_if_drained(Sink&, const FlushTargets&, std::uint64_t, bool&) noexcept -> bool` carrying the `flush_active && drained_to` publish. Verify: CCN ≤ 3.

## 2. Extract the drain, idle and shutdown helpers

- [x] 2.1 Add private `drain_batch(Sink&, record_type&) noexcept -> std::size_t` carrying the bounded pop loop. Verify: CCN ≤ 3.
- [x] 2.2 Add private `wait_for_work(std::stop_token, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t) noexcept` carrying the idle wait. Verify: CCN ≤ 2 (the predicate lambda counts separately).
- [x] 2.3 Add private `drain_and_stop(Sink&, record_type&) noexcept` carrying the shutdown drain, final batch boundary, sync and stop. Verify: CCN ≤ 2.

## 3. Rewire run_loop

- [x] 3.1 Replace the `run_loop` body with thin orchestration over the five helpers, preserving the accept → publish → drain → idle → shutdown order and the `continue` exits. Verify: `lizard -l cpp -C 12 include/nexigen/logging/detail/async_worker.hpp` emits no `run_loop` warning.

## 4. Verification

- [x] 4.1 Debug build (`scripts/build.sh build-debug`) and `nexigen_complexity_gate` green — the prior `run_loop` CCN 16 violation is gone and no other function exceeds 15. Verify: `ctest --test-dir build-debug -R nexigen_complexity_gate` passes.
- [x] 4.2 Build the four trees (`scripts/build.sh build-debug build-release build-tsan build-asan`) and run the logging suite in each (`ctest -R logging`). Verify: 5/5 logging tests pass in each tree.
- [x] 4.3 Full `ctest` green in Debug (`build-debug`), zero failures. Verify: `ctest --test-dir build-debug` reports 100% pass (the complexity gate is the previously-red entry).
- [x] 4.4 `openspec validate "reduce-run-loop-complexity"` clean. Verify: change remains valid with `skip_specs: true`.

## Workflow follow-up

- Archive the change after review; `skip_specs: true` means the archive performs no spec-update operations.
