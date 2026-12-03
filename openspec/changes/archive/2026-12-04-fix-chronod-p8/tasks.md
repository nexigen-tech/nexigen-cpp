# Tasks

## 1. snake_case time-sync vocabulary

- [x] 1.1 Rename the `TimeSyncStatus` wire names to snake_case and update the
  `to_string` doc and the `chrono_test.cpp` spelling assertion.
  Verify: `time_sync`, `enum_contracts`, `sinks`, `sink_edges` suites pass.

## 2. Ranged ConsoleSink descriptor parse

- [x] 2.1 Reject an out-of-range `fd` in `ConsoleSink::from_json` instead of
  narrowing.
  Verify: `sinks`, `sink_edges` suites pass.

## 3. Verification

- [x] 3.1 Compile and pass `nexigen_chrono_tests` (1524 checks) and
  `nexigen_chrono_time_base_tests` (779 checks) under Debug with ASan+UBSan.
- [x] 3.2 Same targets under Release and ThreadSanitizer: 0 failures, 0 TSan warnings.
- [x] 3.3 Pass `ctest -R nexigen_chronod` (help + smoke).

## Workflow follow-up

- Archive the change after the project's review requirements are met.
