// nexigen::tracing — ChromeTraceSink event rendering (cold consumer path).
#include <nexigen/tracing/chrome_trace_sink.hpp>
#include <nexigen/core/fixed_writer.hpp>
#include <nexigen/tracing/detail/attribute_format.hpp>

namespace nexigen::tracing {

core::Status ChromeTraceSink::on_event(const SpanRecord& record) noexcept {
    if (fd_ < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (!base_set_) {
        base_ns_ = record.start.nanoseconds(); // the first drained span
        base_set_ = true;
    }
    // (start - base) / 1000 in unsigned 64-bit; spans record after the
    // base, so the subtraction is well-ordered (a record that somehow
    // pre-dates the base clamps to 0 — non-negative by contract).
    const std::uint64_t ts_us = record.start.nanoseconds() >= base_ns_
                                    ? (record.start.nanoseconds() - base_ns_) / 1000U
                                    : 0ULL;
    const std::uint64_t dur_us = record.duration_ns() / 1000U;

    core::FixedWriter writer{scratch_, detail::json_scratch_capacity};
    if (!first_event_) {
        static_cast<void>(writer.append_char(','));
    }
    static_cast<void>(writer.append_sv("\n{\"name\":\""));
    static_cast<void>(writer.append_escaped(record.name_view()));
    static_cast<void>(writer.append_sv("\",\"cat\":\""));
    static_cast<void>(writer.append_sv(tracing::to_string(record.kind)));
    static_cast<void>(writer.append_sv("\",\"ph\":\"X\",\"ts\":"));
    static_cast<void>(writer.append_u64(ts_us));
    static_cast<void>(writer.append_sv(",\"dur\":"));
    static_cast<void>(writer.append_u64(dur_us));
    static_cast<void>(writer.append_sv(",\"pid\":"));
    static_cast<void>(writer.append_u64(pid_));
    static_cast<void>(writer.append_sv(",\"tid\":"));
    static_cast<void>(writer.append_u64(record.thread_id));
    static_cast<void>(writer.append_sv(",\"args\":{\"trace_id\":\""));
    static_cast<void>(writer.append_hex16(record.trace_id.value()));
    static_cast<void>(writer.append_sv("\",\"span_id\":\""));
    static_cast<void>(writer.append_hex16(record.span_id.value()));
    static_cast<void>(writer.append_sv("\",\"parent_span_id\":\""));
    static_cast<void>(writer.append_hex16(record.parent_span_id.value()));
    static_cast<void>(writer.append_char('"'));
    for (std::size_t i = 0; i < record.attribute_count && i < MaxAttributes; ++i) {
        const SpanAttribute& attr = record.attributes[i];
        static_cast<void>(writer.append_sv(",\""));
        static_cast<void>(writer.append_escaped(attr.key_view()));
        static_cast<void>(writer.append_sv("\":"));
        detail::append_attribute_value(writer, attr);
    }
    static_cast<void>(writer.append_sv("}}"));
    if (!writer.ok()) {
        return std::unexpected(core::ErrorCode::BufferFull); // no partial line
    }
    if (!write_bytes(static_cast<const char*>(scratch_), writer.size())) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    first_event_ = false;
    return {};
}

} // namespace nexigen::tracing
