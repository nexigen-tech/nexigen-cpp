# Tasks

## 1. Overflow-safe Kalman gains

- [x] 1.1 Add `mul_div_shift(value, shift, divisor)` (128-bit multiply-then-divide)
  in `src/chrono/kalman2.cpp` and use it for the `k0`/`k1` gains, replacing the
  UB-prone `(p00_ << 20) / s` and `(p01_ << 20) / s`.
  Verify: `cmake --build build-asan-com -j 64 --target nexigen_chrono_time_base_tests`
  builds clean with no UBSan signed-overflow report.
- [x] 1.2 Replace `2 * mul_shift(dt_q12, p01_, kQ12)` with saturating
  `add_sat(dt_p01, dt_p01)` in `Kalman2::update`.
  Verify: `kalman2` suite passes (17 checks).
- [x] 1.3 Add `test_kalman2_overflow_safety` (a large measurement prior drives
  `p00` high enough to overflow the old shift) and register it.
  Verify: `kalman2_overflow_safety` suite passes (6 checks).

## 2. Clock-failure publication

- [x] 2.1 Skip the publication tick when `Timestamp::now()` fails in
  `nexigen-chronod` `publish_once` (drop the fabricated `generation * 1e9` fallback).
  Verify: `nexigen-chronod` builds; `ctest -R nexigen_chronod` passes (help + smoke).

## 3. UTC uncertainty units

- [x] 3.1 Add `Kalman2::offset_sigma_ns()` (integer `floor(sqrt(p00 >> 12))`) with
  full Doxygen comments, plus the `isqrt_u64` helper in `src/chrono/kalman2.cpp`.
  Verify: `kalman2_sigma` suite passes (4 checks).
- [x] 3.2 Write the standard deviation (ns), not the variance (ns^2), into
  `utc_unc_ns` in `TimeBasePublisher::feed_system_filters`.
  Verify: `time_base_publisher` and `time_base_step_detection` suites still pass.

## 4. Verification

- [x] 4.1 Compile and pass `nexigen_chrono_time_base_tests` and `nexigen-chronod`
  under Debug with ASan+UBSan (`build-asan-com`): 755 checks, 0 failed.
- [x] 4.2 Compile and pass the same targets under Release
  (`-O3 -march=native -flto`, `build-verify-lto`) and ThreadSanitizer
  (`build-verify-tsan`): 755 checks, 0 failed in each.

## Workflow follow-up

- Archive the change after task 4.2 and the project's review requirements are met.
