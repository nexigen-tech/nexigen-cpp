# Tasks

## 1. Testable deadline arithmetic

- [x] 1.1 Add `detail/deadline.hpp` (`deadline_less`, `add_interval`,
  `next_deadline`) and use `next_deadline` in `run_loop`.
  Verify: `nexigen-chronod` builds; smoke test passes.
- [x] 1.2 Add `test_deadline_arithmetic` (ordering, steady state, backlog skip,
  nanosecond carry) and register it.
  Verify: `deadline_arithmetic` suite passes (9 checks).

## 2. Shared 1-ppm scale predicate

- [x] 2.1 Add `detail::scale_moved_ppm` and use it in `row_changed` and
  `is_significant_change`; remove the local `scale_difference` helper.
  Verify: `time_base_publisher`, `time_base_estimator`, and
  `domain_map_saturation` suites pass.

## 3. Verification

- [x] 3.1 Compile and pass `nexigen_chrono_time_base_tests` and `nexigen-chronod`
  under Debug with ASan+UBSan (`build-asan-com`): 766 checks, 0 failed.
- [x] 3.2 Compile and pass the same targets under Release (`build-verify-lto`)
  and ThreadSanitizer (`build-verify-tsan`): 766 checks, 0 failed, 0 TSan warnings.
- [x] 3.3 Pass `ctest -R nexigen_chronod` (help + smoke) under ASan.

## Workflow follow-up

- Archive the change after the project's review requirements are met.
