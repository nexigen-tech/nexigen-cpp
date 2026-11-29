# Tasks

## 1. Slot lifecycle in `ShardPool`

- [x] 1.1 Replace the monotonic `next_slot` registration with per-slot
      `ShardPool::SlotState` atomic cells in `include/nexigen/core/shard_pool.hpp`;
      keep `active` as the consumer high-water mark and publish it after a
      successful claim.
- [x] 1.2 Implement `release_slot(std::size_t)` (owner side, `Draining` store)
      and the consumer-side `Draining -> Free` transition once a sweep observes
      the shard ring empty.
- [x] 1.3 Extend `claim_slot()` with the optional `bool* fresh` out-parameter and
      the instance-identity check; keep the thread-local steady path free of
      shared atomics.
- [x] 1.4 Add the bounded live-pool registry and the instance id; ensure the
      registration destructor is a no-op when the pool is gone or the id differs.
- [x] 1.5 Document the state machine, the memory orders and the quiescence
      precondition in `logging/shard_state.hpp` (public mirror) and `shard_pool.hpp`.

## 2. Producer adoption

- [x] 2.1 Reset the throttle window (`ShardPoolState::window_start_ns`,
      `tokens_used`) and the slot's `SpamShardState` when `emit` sees `fresh`;
      leave the drop counters cumulative.
- [x] 2.2 Keep `stamps_` untouched and document why (global TSC anchor,
      forward-only clamp).

## 3. Honest options

- [x] 3.1 Delete `include/nexigen/logging/overflow_policy.hpp` and remove the
      `overflow_policy` include/field from `LoggerOptions`.
- [x] 3.2 Remove `sync_flush_on_critical` from `LoggerOptions`.
- [x] 3.3 Update `src/logging/logger_options.cpp` (JSON, `to_string`,
      formatter) and `src/logging/settings.cpp` (drop both sanitizers and their
      call sites).
- [x] 3.4 Update the affected tests (`logger_options_test`, `json_format_test`,
      `settings_test`, `enum_vocabulary_test` if it enumerates the policy) and
      add a case proving the removed keys are ignored by `from_json`.

## 4. Tests for the lifecycle

- [x] 4.1 Core: thread churn beyond `MaxThreads` sequentially — every thread's
      records reach the consumer, no `slot_exhausted` when slots are drained.
- [x] 4.2 Core: a draining shard is not claimable before the consumer drains it;
      reuse preserves every record exactly once (order, no duplication).
- [x] 4.3 Core: destroyed pool then new pool at the same address — the stale
      cache entry is discarded; a destructor after pool destruction is a no-op.
- [x] 4.4 Logging: reused slot does not inherit repeat suppression or the token
      window from the previous owner; drop counters stay cumulative.
- [x] 4.5 Run the affected suites under ThreadSanitizer and AddressSanitizer.

## 5. Verification and docs

- [x] 5.1 Update Doxygen in every touched header (`@brief`, `@param`,
      `@return`, `@tparam`) and the `ShardState` docs to describe the live
      lifecycle.
- [x] 5.2 Update `docs/architecture.md`: drop the overflow-policy wording and
      describe slot reuse and the options contract.
- [x] 5.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates included),
      ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer
      (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 5.4 Confirm the accepted-record latency gates still pass (accepted <=
      20 ns, metered <= 20 ns) and that no shared atomic appeared on the steady
      path.
- [x] 5.5 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 5.6 Run `openspec validate --strict` for the change.
