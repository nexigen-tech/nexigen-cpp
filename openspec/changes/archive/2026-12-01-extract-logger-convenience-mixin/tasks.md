# Tasks

## 1. Add the mixin

- [x] 1.1 Create `include/nexigen/logging/detail/logger_convenience.hpp` with `LoggerConvenience<Derived>` providing `verbose`/`debug`/`info`/`warning`/`error`/`fatal`, each forwarding `static_cast<Derived*>(this)->log(level, fmt, std::forward<Args>(args)...)`, `noexcept`, with a `/// @brief`/`@tparam`/`@param` comment. Verify: the header compiles standalone in a scratch TU.

## 2. Adopt the mixin in the three library types

- [x] 2.1 Make `detail::LoggerCore` inherit `LoggerConvenience<LoggerCore>` and delete its six convenience methods. Verify: `tests/logging/logger_core_test.cpp` still passes unchanged.
- [x] 2.2 Make `NullLogger` inherit `LoggerConvenience<NullLogger>` and delete its six convenience methods. Verify: `tests/logging/null_logger_test.cpp` still passes unchanged.
- [x] 2.3 Make `CompositeLogger` inherit `LoggerConvenience<CompositeLogger>` (as a second base) and delete its six convenience methods. Verify: `tests/logging/composite_logger_test.cpp` still passes unchanged.

## 3. Contract and location verification

- [x] 3.1 Confirm the `static_assert(concepts::Logger<T>)` lines in the three headers still hold (build proves it), and that call-site location is unchanged: run the logging suite and confirm the location-sensitive test (`log_record_test.cpp`, and any `app.cpp`-style source-location scenario) still reports the caller's file/line/function, not a mixin frame.

## 4. Verification

- [x] 4.1 Debug build (`scripts/build.sh build-debug`) and full `ctest` green, including `nexigen_complexity_gate`. Verify: 100% pass (59 tests, 1 skipped).
- [x] 4.2 Build the four trees (`scripts/build.sh build-debug build-release build-tsan build-asan`) and run the logging suite in each (`ctest -R logging`). Verify: 5/5 logging tests pass in each tree.
- [x] 4.3 `openspec validate "extract-logger-convenience-mixin"` clean. Verify: change remains valid with `skip_specs: true`.

## Workflow follow-up

- Archive the change after review; `skip_specs: true` means the archive performs no spec-update operations.
- Follow-up (out of scope): migrate the test-support fake loggers under `tests/` to the same mixin.
