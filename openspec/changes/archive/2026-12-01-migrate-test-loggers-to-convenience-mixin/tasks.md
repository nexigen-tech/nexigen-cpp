# Tasks

## 1. Migrate the capture loggers

- [x] 1.1 Migrate `CaptureLogger` in `tests/canopen/observability/observability_test_support.hpp`: add the mixin include, inherit `nexigen::logging::detail::LoggerConvenience<CaptureLogger>`, delete the six convenience methods. Verify: the file's `static_assert(concepts::Logger<CaptureLogger>)` still holds and `nexigen_canopen_observability_tests` builds.
- [x] 1.2 Migrate `CaptureLogger` in `tests/synchro/synchro_test_support.hpp` the same way. Verify: its `static_assert(concepts::Logger<CaptureLogger>)` still holds and the synchro test target builds.
- [x] 1.3 Migrate `CaptureLogger` and `SequencedLogger` in `tests/app/app_test_support.hpp` (leave `FlushFailLogger` untouched — it inherits `CaptureLogger`). Verify: both `static_assert`s hold and `nexigen_app_tests` builds.

## 2. Migrate the template logger

- [x] 2.1 Migrate `CountingQuiesceLogger<Fail>` in `tests/logging/quiescence_test.cpp`: inherit `LoggerConvenience<CountingQuiesceLogger<Fail>>`, delete the six convenience methods. Verify: `static_assert(concepts::Logger<OkQuiesceLogger>)` and `QuiescableLogger` assertions still hold, and `nexigen_logging_tests` builds.

## 3. Verification

- [x] 3.1 Debug build (`scripts/build.sh build-debug`) and full `ctest` green, including `nexigen_complexity_gate`. Verify: 100% pass (59 tests, 1 skipped).
- [x] 3.2 Build the four trees (`scripts/build.sh build-debug build-release build-tsan build-asan`) and run the affected suites in each (`ctest -R 'logging|app|canopen_observability|synchro'`). Verify: all pass.
- [x] 3.3 `openspec validate "migrate-test-loggers-to-convenience-mixin"` clean. Verify: change remains valid with `skip_specs: true`.

## Workflow follow-up

- Archive the change after review; `skip_specs: true` means the archive performs no spec-update operations.
