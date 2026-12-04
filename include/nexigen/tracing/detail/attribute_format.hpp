// nexigen::tracing — shared cold-path rendering of one span attribute's value.
#pragma once

#include <nexigen/tracing/detail/json_writer.hpp>
#include <nexigen/tracing/span_record.hpp>

namespace nexigen::tracing::detail {

/// @brief Append the JSON representation of a `SpanAttribute`'s active value arm.
///
/// Single source for the `Int64`/`Uint64`/`Double`/`Bool`/`String` value switch
/// shared by the JSON-producing sinks (JSONL and Chrome/Perfetto). The `String`
/// arm is quoted and escaped; an out-of-range tag renders the JSON literal
/// `null`. Bounds-checked by `FixedWriter`; never allocates.
///
/// @param writer Destination writer (caller-owned fixed storage).
/// @param attr Attribute whose value is rendered.
/// @note Cold path only (sink rendering). The JSONL and Chrome sinks must keep
///       identical output, so any change to the vocabulary updates this one arm
///       instead of two copies.
inline void append_attribute_value(FixedWriter& writer, const SpanAttribute& attr) noexcept {
    switch (attr.type) {
        case SpanAttributeType::Int64:
            static_cast<void>(writer.append_i64(attr.value.i64));
            break;
        case SpanAttributeType::Uint64:
            static_cast<void>(writer.append_u64(attr.value.u64));
            break;
        case SpanAttributeType::Double:
            static_cast<void>(writer.append_double(attr.value.f64));
            break;
        case SpanAttributeType::Bool:
            static_cast<void>(writer.append_sv(attr.value.b ? "true" : "false"));
            break;
        case SpanAttributeType::String:
            static_cast<void>(writer.append_char('"'));
            static_cast<void>(writer.append_escaped(attr.text_view()));
            static_cast<void>(writer.append_char('"'));
            break;
        default:
            static_cast<void>(writer.append_sv("null"));
            break;
    }
}

} // namespace nexigen::tracing::detail
