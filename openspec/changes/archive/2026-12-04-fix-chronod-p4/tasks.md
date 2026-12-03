# Tasks

## 1. Extract the history step

- [x] 1.1 Add `TimeBasePublisher::record_history_changes` and call it from
  `publish()` in place of the inline gap/changed/removed loops.
  Verify: `time_base_publisher`, `time_base_history_writer`,
  `time_base_history_restart`, and `publisher_holdover` suites pass.

## 2. De-duplicate the Kalman fixed-point multiply-shift

- [x] 2.1 Add `core::detail::mul_shift_i64_signed` to `int128.hpp`.
  Verify: `nexigen_chrono_time_base_tests` builds; `kalman2` and
  `domain_map_saturation` suites pass.
- [x] 2.2 Remove the Kalman filter's local `mul_shift` and call the core helper.
  Verify: `kalman2`, `kalman2_overflow_safety`, and `kalman2_sigma` suites pass.

## 3. Verification

- [x] 3.1 Compile and pass `nexigen_chrono_time_base_tests` and `nexigen-chronod`
  under Debug with ASan+UBSan (`build-asan-com`): 757 checks, 0 failed.
- [x] 3.2 Compile and pass the same targets under Release (`build-verify-lto`)
  and ThreadSanitizer (`build-verify-tsan`): 757 checks, 0 failed, 0 TSan warnings.
- [x] 3.3 Pass `ctest -R nexigen_chronod` (help + smoke) under ASan.

## Workflow follow-up

- Archive the change after the project's review requirements are met.
