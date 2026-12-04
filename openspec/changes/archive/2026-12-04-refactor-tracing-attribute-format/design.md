# Design

## Context

The JSON-producing trace sinks (`JsonFileTraceSink` → JSONL, `ChromeTraceSink` → Perfetto) both render a `SpanAttribute`'s value through an identical five-arm `switch` over `SpanAttributeType`, writing into the shared `detail::FixedWriter`. See `proposal.md` — Why for the duplication. No spec or wire-format change: the goal is a single source for that rendering.

## Goals / Non-Goals

**Goals:**

- One `detail::append_attribute_value(FixedWriter&, const SpanAttribute&)` that renders the active value arm as JSON (signed/unsigned/decimal/bool/string) and is reused by both sinks.
- Byte-for-byte identical output for JSONL and Chrome.

**Non-Goals:**

- Do not touch the other `switch (attr.type)` occurrences that use different output mechanisms: `SpanAttribute::to_string` (`std::string`), `to_json(SpanAttribute)` (`nlohmann::json`), `parse_attribute_value` (the inverse parser), and `ConsoleTraceSink::on_event` (its own line buffer with terminal escaping). Those are single-site or semantically distinct and are not safely shareable with the `FixedWriter` path.
- Do not add new attribute types, change escaping, or alter the `default` (`null`) arm.

## Decisions

### D1 — A shared `detail/` header over two inline copies

Add `include/nexigen/tracing/detail/attribute_format.hpp` holding the `noexcept` inline helper, including `detail/json_writer.hpp` (re-exports `core::FixedWriter`) and `span_record.hpp` (`SpanAttribute`). Placement follows the file-per-entity rule: a cohesive helper owned by no single sink belongs in `detail/`, alongside `json_writer.hpp` and `text_format.hpp`.

The helper is a verbatim move of the two existing arms:

```cpp
inline void append_attribute_value(FixedWriter& writer, const SpanAttribute& attr) noexcept {
    switch (attr.type) {
        case SpanAttributeType::Int64:  writer.append_i64(attr.value.i64); break;
        case SpanAttributeType::Uint64: writer.append_u64(attr.value.u64); break;
        case SpanAttributeType::Double: writer.append_double(attr.value.f64); break;
        case SpanAttributeType::Bool:   writer.append_sv(attr.value.b ? "true" : "false"); break;
        case SpanAttributeType::String:
            writer.append_char('"');
            writer.append_escaped(attr.text_view());
            writer.append_char('"');
            break;
        default: writer.append_sv("null"); break;
    }
}
```

**Alternative considered:** a shared helper that also covers `to_string`/`to_json`/console by templating on the output sink. Rejected: those paths differ in output mechanism (string concatenation, `nlohmann`, terminal escaping) and forcing one abstraction would blur the hot/cold boundary for no dedup gain.

### D2 — Call sites drop their inline switch only

`JsonFileTraceSink::write_record_line` keeps its `{"key","type","value":...}` object framing and replaces only the value `switch` with `detail::append_attribute_value(writer, attr)`. `ChromeTraceSink::on_event` keeps its flat `"key":value` `args` framing and replaces only the value `switch` the same way. No other lines change.

## Risks / Trade-offs

- **[Output must stay byte-identical]** → The existing `sinks_test.cpp` JSONL overflow/rate-limit tests and `ChromeTraceSink` overflow test already pin the emitted lines; the refactor is a pure move, so those tests are the guard.
- **[A `detail/` header now depends on `span_record.hpp`]** → Already the case for the sinks themselves; the helper stays `noexcept` and allocation-free, matching the `FixedWriter` contract.
