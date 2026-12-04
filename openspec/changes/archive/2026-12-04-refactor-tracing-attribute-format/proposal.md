# Proposal

## Why

The "render a `SpanAttribute` value" switch over `SpanAttributeType` (`Int64`/`Uint64`/`Double`/`Bool`/`String`) is duplicated in the JSON-producing sinks: `JsonFileTraceSink::write_record_line` (`src/tracing/sink_format.cpp:190`) and `ChromeTraceSink::on_event` (`include/nexigen/tracing/chrome_trace_sink.hpp:187`) carry byte-identical arms. Any future change to the attribute vocabulary (a new value type, a formatting tweak) has to be made in every copy, and the copies are already free to drift apart. Consolidating the shared JSON-value rendering removes the duplication and makes the sink output contract single-source.

## What Changes

- Introduce one `detail::append_attribute_value(FixedWriter&, const SpanAttribute&)` helper in a new `include/nexigen/tracing/detail/attribute_format.hpp`.
- Use it from the JSONL and Chrome sinks in place of their inline value switches. Output is byte-for-byte unchanged.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — this is a pure internal refactor with no observable behavior change (`skip_specs: true`).

## Impact

- **Code:** new `include/nexigen/tracing/detail/attribute_format.hpp`; `src/tracing/sink_format.cpp` and `include/nexigen/tracing/chrome_trace_sink.hpp` replace their inline switches with the shared helper.
- **Performance / latency:** none — the helper is a `noexcept` inline switch over the same arms; the call sites remain cold-path sink rendering.
- **Memory allocation:** none.
- **APIs / wire formats:** none — JSONL and Chrome output are unchanged.
