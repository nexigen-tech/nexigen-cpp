# Tasks

## 1. Single parse-success signal for `SpanAttribute`

- [x] 1.1 In `include/nexigen/tracing/span_record.hpp`, declare `[[nodiscard]] bool parse_attribute(const nlohmann::json&, SpanAttribute&) noexcept` next to the existing `from_json(SpanAttribute&)` hook, with Doxygen (`@brief`, `@param`, `@return`, `@note` referencing the all-or-nothing contract). Verify: the project still compiles (declaration only, no behavior change yet).
- [x] 1.2 In `src/tracing/record_format.cpp`, extract the staging-commit core of `from_json(SpanAttribute&)` into `parse_attribute` (returning `true` on commit) and make `from_json(SpanAttribute&)` a thin `static_cast<void>(parse_attribute(...))`. Verify: the existing `tests/tracing/record_format_test.cpp` attribute cases still pass (no behavior change to the ADL hook).

## 2. Fix the `SpanRecord` attribute-array reader

- [x] 2.1 In `src/tracing/record_format.cpp`, rewrite `from_json_attributes` to stage into a fresh `SpanAttribute staged{}` and commit `out.attributes[count] = staged; ++count;` only when `parse_attribute` returns `true`; remove the `key_view().empty() && type == Int64` heuristic. Verify: the existing round-trip and hostile-document cases in `tests/tracing/record_format_test.cpp` pass.
- [x] 2.2 Add a regression case to `tests/tracing/record_format_test.cpp` that round-trips a `SpanRecord` carrying an empty-key `Int64` attribute and asserts it is preserved (not dropped). Verify: the new case passes and fails against the previous heuristic.

## 3. Fix the `SpanFrame` attribute-array reader

- [x] 3.1 In `src/tracing/span_frame_format.cpp`, rewrite `read_attributes` to stage into a fresh `SpanAttribute staged{}`, skip when `parse_attribute` returns `false`, and assign only valid attributes (clipped inline first). Verify: the existing `tests/tracing/span_frame_test.cpp` frame round-trip cases pass.
- [x] 3.2 Add a regression case to `tests/tracing/span_frame_test.cpp` that parses a `SpanFrame` whose attribute array contains a malformed element and asserts the malformed element is skipped and the frame's other fields are unchanged. Verify: the new case passes and fails against the previous direct-write reader.

## 4. Full build and verification matrix

- [x] 4.1 Build Debug and run the tracing suite: `scripts/build.sh build-debug-com && ctest -R tracing`. Verify: 0 failures.
- [x] 4.2 Build Release (`-O3 -march=native -flto`, latency gates) and run the tracing suite. Verify: 0 failures and all latency gates pass.
- [x] 4.3 Build with ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and run the tracing suite. Verify: 0 failures, no TSan reports.
- [x] 4.4 Build with AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) and run the tracing suite. Verify: 0 failures, no ASan reports.

## Workflow follow-up

- Archive the change after review and a green verification matrix (task group 4).
