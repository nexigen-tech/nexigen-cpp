# Tasks

## 1. Add the overflow counter

- [x] 1.1 Add `detail::location_drop_count` and `detail::location_drops()` to a new `include/nexigen/tracing/detail/location_intern.hpp`; verify the header compiles via `cmake --build build --target nexigen_tracing_tests -j 64`.

## 2. Count the overflow

- [x] 2.1 Increment the counter on the `used_ >= slot_count_max` branch of `LocationIntern::intern` (`src/tracing/record_format.cpp`); verify `nexigen_tracing_tests` builds.

## 3. Regression test

- [x] 3.1 Add a test in `tests/tracing/record_format_test.cpp` that deserializes more than 64 distinct `file`/`function` names and asserts the overflow is observed and `location_drops()` increments; verify the new test passes.

## 4. Verification

- [x] 4.1 Run the full tracing suite (`./tests/nexigen_tracing_tests`); verify 0 failures and no sanitizer reports.
