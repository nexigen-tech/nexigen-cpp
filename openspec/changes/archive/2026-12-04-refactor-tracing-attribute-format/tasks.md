# Tasks

## 1. Shared attribute-value renderer

- [x] 1.1 Add `include/nexigen/tracing/detail/attribute_format.hpp` with `detail::append_attribute_value(FixedWriter&, const SpanAttribute&)` (verbatim move of the JSON value switch); verify the header compiles via `cmake --build build --target nexigen_tracing_tests -j 64`.

## 2. Use the helper from the JSON sinks

- [x] 2.1 Replace the inline value switch in `JsonFileTraceSink::write_record_line` (`src/tracing/sink_format.cpp`) with `detail::append_attribute_value`; verify `nexigen_tracing_tests` builds and the JSONL sink tests still pass.
- [x] 2.2 Replace the inline value switch in `ChromeTraceSink::on_event` (`include/nexigen/tracing/chrome_trace_sink.hpp`) with `detail::append_attribute_value`; verify `nexigen_tracing_tests` builds and the Chrome sink tests still pass.

## 3. Verification

- [x] 3.1 Run the full tracing suite (`./tests/nexigen_tracing_tests`); verify 0 failures and no sanitizer reports.
