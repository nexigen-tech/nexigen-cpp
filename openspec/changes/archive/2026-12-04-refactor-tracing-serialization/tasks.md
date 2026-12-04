# Tasks

## 1. Deduplicate the id JSON surface

- [x] 1.1 Replace the four `TraceId`/`SpanId` `to_json`/`from_json` bodies in `src/tracing/record_format.cpp` with shared file-local helpers; verify `cmake --build build --target nexigen_tracing_tests -j 64` succeeds and the identifier round-trip tests in `record_format_test.cpp` still pass.

## 2. Make the long-string drop visible

- [x] 2.1 Add `detail::attribute_string_drop_count` and `detail::attribute_string_drops()` to `include/nexigen/tracing/detail/attribute_format.hpp`; verify the header compiles.
- [x] 2.2 Increment the counter on the over-capacity string branch of `parse_attribute_value` (`src/tracing/record_format.cpp`); verify `nexigen_tracing_tests` builds.

## 3. Regression test

- [x] 3.1 Add a test in `tests/tracing/record_format_test.cpp` that deserializes a `SpanRecord` whose attribute value exceeds 23 bytes and asserts the destination is unchanged and `attribute_string_drops()` increments; verify the new test passes.

## 4. Verification

- [x] 4.1 Run the full tracing suite (`./tests/nexigen_tracing_tests`); verify 0 failures and no sanitizer reports.
