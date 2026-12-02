# Tasks

## 1. Global flag

- [x] 1.1 Add `include/nexigen/metrics/detail/change_detection.hpp` with `inline std::atomic<bool> change_detection_active{false}` and set it in `MetricProvider`'s owning constructor (`if (!config_.publish_unchanged) ... store(true, relaxed)`). Verify: `build-debug` compiles and `config_validation`/`change_detection` suites still pass.

## 2. Gate the generation bump

- [x] 2.1 In `ShardedScalar::add/sub/assign`, bump `shard.generation` only when `change_detection_active` is true. Verify: `counter_test`/`gauge_test` pass unchanged under Debug and TSan.
- [x] 2.2 In `SeqLockBank::record`, bump `generation` only when `change_detection_active` is true. Verify: `explicit_histogram`/`statistics`/`exponential_histogram` suites pass unchanged under Debug, TSan, and ASan.
- [x] 2.3 Gate the single-threaded `++generation` bumps in `CounterCell`/`GaugeStorage<ST>`/`StateCell` and the statistics/explicit/exponential single-threaded cells behind `change_detection_active`. Verify: the same suites pass unchanged.
- [x] 2.4 Confirm change-detection still works when enabled: run the `change_detection`/`change_detection_delivery_lock` suites (they construct a `publish_unchanged == false` provider, which must still set the flag). Verify: both pass.

## 3. Latency gates

- [x] 3.1 Restore `st_inc <= 2.0`, `mt_inc <= 6.0`, `gauge_set <= 8.0`, `gauge_add <= 6.0` in `tests/metrics/latency_test.cpp` and re-measure in Release. Verify: the `latency` suite passes with the restored gates.

## 4. Verification

- [x] 4.1 Build and pass 100% of unit tests under Debug, Release (with latency gates), TSan, and ASan. Verify: 59/59 suites pass in each build.
- [x] 4.2 Run `nexigen_complexity_gate`, `openspec validate gate-metrics-generation-counter --strict`, and `graphify update .`. Verify: gate green, change valid, graph rebuilt.
