# Tasks

## 1. Decompose `ShardPool::claim_slot`

- [x] 1.1 Extract `lookup_cached_slot()`, `reserve_cache_entry()`, `claim_free_slot()`, `publish_active_high_water(std::int32_t)` and `install_registration(std::int32_t, ThreadCache*)` as private `noexcept` members of `core::ShardPool` per design D2, preserving the exact statement order, the two `slot_exhausted` relaxed bumps, the `Free → Active` CAS and the release high-water mark. Verify `python3 cmake/check_complexity.py` reports `claim_slot` ≤ 10 and no new violation (exit 0).
- [x] 1.2 Add Doxygen comments (`/// @brief`, `@param`, `@return`) to the five new helpers in `include/nexigen/core/shard_pool.hpp`. Verify the header builds by compiling `tests/core` (`scripts/build.sh <build-dir>` then the core test target).

## 2. Decompose `Producer::emit`

- [x] 2.1 Extract `account_window_budget(core::ShardPoolState&, const chrono::Timestamp&, std::size_t)` and `apply_suppression(Record&, core::LogLevel, const chrono::Timestamp&, std::uint32_t, std::size_t)` as private `noexcept` members of `detail::Producer` per design D1, keeping the window-transition, summary, anti-spam and meter-bump statements in their current order. Verify `python3 cmake/check_complexity.py` reports `emit` ≤ 10 and no new violation.
- [x] 2.2 Add Doxygen comments to the two new helpers in `include/nexigen/logging/detail/producer.hpp`. Verify the header builds by compiling `tests/logging` (producer/logger targets) with `scripts/build.sh <build-dir>`.

## 3. Verification

- [x] 3.1 Build Debug and run 100 % of unit tests (`ctest`), confirming the logging drop-cause suites (`producer_test`, `spam_protection_test`, `logger_counters_test`, `throughput_test`) and `core_test` pass unchanged — no test files edited.
- [x] 3.2 Build Release (`-O3 -march=native -flto`) with latency gates and run the same suites, confirming no latency-gate regression.
- [x] 3.3 Build with `-DNEXIGEN_ENABLE_TSAN=ON` and run the logging + core suites, confirming no data-race reports.
- [x] 3.4 Build with `-DNEXIGEN_ENABLE_ASAN=ON` and run the logging + core suites, confirming no sanitizer reports.
- [x] 3.5 Run `python3 cmake/check_complexity.py` on the final tree and confirm exit 0 (gate green) with `emit` ≤ 10 and `claim_slot` ≤ 10.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied (this is a `skip_specs` refactor, so no spec sync is required).
- Run `graphify update .` after the code change lands.
