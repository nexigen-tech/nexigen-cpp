// nexigen::tracing — shared cold-path helpers for span attribute serialization.
#pragma once

#include <atomic>
#include <cstdint>

#include <nexigen/tracing/detail/json_writer.hpp>
#include <nexigen/tracing/span_record.hpp>

namespace nexigen::tracing::detail {

/// @brief Process-wide count of over-capacity string attributes dropped by
///        deserialization.
///
/// `parse_attribute_value` rejects a `String` value longer than the 23-byte
/// inline capacity (a producer-owned zero-copy view cannot be rebound), and
/// increments this counter so the loss is observable. Relaxed only: it is a
/// diagnostic lifetime total, read by tests and tooling, never on a hot path.
inline std::atomic<std::uint64_t> attribute_string_drop_count{0};

/// @brief Current over-capacity string-attribute drop count.
///
/// @return The process-wide total, read with relaxed ordering.
[[nodiscard]] inline std::uint64_t attribute_string_drops() noexcept {
    return attribute_string_drop_count.load(std::memory_order_relaxed);
}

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
