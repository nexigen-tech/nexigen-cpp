# Tasks

## 1. Align absent-array handling

- [x] 1.1 Make `SpanRecord::from_json_attributes` clear the attribute slots only when `attributes` is a non-array or `attribute_count` is declared without an `attributes` array (preserving the declared count); verify `cmake --build build --target nexigen_tracing_tests -j 64` succeeds and the existing record-format tests still pass.
- [x] 1.2 Narrow `SpanFrame::read_attributes` to the same condition (clear only on a present non-array `attributes` or a declared `attribute_count` without the array); verify the span-frame tests still pass.

## 2. Unify the numeric-parsing style

- [x] 2.1 Read `start_ns`/`end_ns` in `from_json_header` via `core::detail::read_unsigned`; verify `nexigen_tracing_tests` builds and the timing-field round-trip tests still pass.

## 3. Regression test

- [x] 3.1 Add a test in `tests/tracing/record_format_test.cpp` that deserializes a reused record from JSON declaring `attribute_count` but omitting `attributes`, and asserts the slots are cleared while the count is preserved; verify the new test passes.

## 4. Verification

- [x] 4.1 Run the full tracing suite (`./tests/nexigen_tracing_tests`); verify 0 failures and no sanitizer reports.
