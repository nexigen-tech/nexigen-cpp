// nexigen::tracing — sink/config serialization bodies (design D2/D11): the
// cold to_string/to_json/from_json surfaces of the file sinks and their
// configuration value types, plus the JSONL line/window rendering. All of
// this runs on the consumer thread or at configuration time — never on a
// producer hot path.
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/chrono/utc_offset.hpp>
#include <nexigen/tracing/chrome_trace_sink.hpp>
#include <nexigen/tracing/console_trace_sink.hpp>
#include <nexigen/tracing/detail/attribute_format.hpp>
#include <nexigen/tracing/json_writer.hpp>
#include <nexigen/tracing/detail/text_format.hpp>
#include <nexigen/tracing/json_file_trace_sink.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>

namespace nexigen::tracing {
namespace {

/// Append a UTC ISO-8601 JSON string, or the JSON literal `null` when no
/// calibration covers the instant.
///
/// @param writer Destination writer.
/// @param utc UTC nanoseconds, or empty.
/// @note Hot path safe: fixed buffer, no allocation.
void append_utc_or_null(detail::FixedWriter& writer, std::optional<std::int64_t> utc) noexcept {
    if (!utc.has_value()) {
        static_cast<void>(writer.append_sv("null"));
        return;
    }
    char stamp[31];
    chrono::format_utc_iso8601_ns(*utc, stamp);
    static_cast<void>(writer.append_char('"'));
    static_cast<void>(writer.append_sv(std::string_view(stamp, 30U)));
    static_cast<void>(writer.append_char('"'));
}

/// Zero-padded decimal append into a char buffer (fixed-width fields).

/// Append the identity fields of one span (app, ids, kind, status, thread id).
void append_identity_fields(detail::FixedWriter& writer, const SpanRecord& record,
                            std::string_view app) noexcept {
    static_cast<void>(writer.append_sv("{\"app\":\""));
    static_cast<void>(writer.append_escaped(app));
    static_cast<void>(writer.append_sv("\",\"trace_id\":\""));
    static_cast<void>(writer.append_hex16(record.trace_id.value()));
    static_cast<void>(writer.append_sv("\",\"span_id\":\""));
    static_cast<void>(writer.append_hex16(record.span_id.value()));
    static_cast<void>(writer.append_sv("\",\"parent_span_id\":\""));
    static_cast<void>(writer.append_hex16(record.parent_span_id.value()));
    static_cast<void>(writer.append_sv("\",\"kind\":\""));
    static_cast<void>(writer.append_sv(tracing::to_string(record.kind)));
    static_cast<void>(writer.append_sv("\",\"status\":\""));
    static_cast<void>(writer.append_sv(tracing::to_string(record.status)));
    static_cast<void>(writer.append_sv("\",\"thread_id\":"));
    static_cast<void>(writer.append_u64(record.thread_id));
}

/// Append the timing fields (start/end UTC, mono stamps, boot token, duration).
void append_timing_fields(detail::FixedWriter& writer, const SpanRecord& record,
                          std::string_view boot_text, std::optional<std::int64_t> utc,
                          std::optional<std::int64_t> end_utc) noexcept {
    static_cast<void>(writer.append_sv(",\"start\":"));
    append_utc_or_null(writer, utc);
    static_cast<void>(writer.append_sv(",\"end\":"));
    append_utc_or_null(writer, end_utc);
    static_cast<void>(writer.append_sv(",\"start_mono_ns\":"));
    static_cast<void>(writer.append_u64(record.start.nanoseconds()));
    static_cast<void>(writer.append_sv(",\"end_mono_ns\":"));
    static_cast<void>(writer.append_u64(record.end.nanoseconds()));
    static_cast<void>(writer.append_sv(",\"boot\":\""));
    static_cast<void>(writer.append_sv(boot_text));
    static_cast<void>(writer.append_sv("\",\"duration_ns\":"));
    static_cast<void>(writer.append_u64(record.duration_ns()));
}

/// Append the name and source-location fields of one span.
void append_location_fields(detail::FixedWriter& writer, const SpanRecord& record) noexcept {
    static_cast<void>(writer.append_sv(",\"name\":\""));
    static_cast<void>(writer.append_escaped(record.name_view()));
    static_cast<void>(writer.append_sv("\",\"file\":\""));
    static_cast<void>(writer.append_escaped(
        record.file_name != nullptr ? std::string_view(record.file_name) : std::string_view{}));
    static_cast<void>(writer.append_sv("\",\"function\":\""));
    static_cast<void>(writer.append_escaped(record.function_name != nullptr
                                                ? std::string_view(record.function_name)
                                                : std::string_view{}));
    static_cast<void>(writer.append_sv("\",\"line\":"));
    static_cast<void>(writer.append_u64(record.line));
    static_cast<void>(writer.append_sv(",\"column\":"));
    static_cast<void>(writer.append_u64(record.column));
}

/// Append the attribute array and the closing `}\n` of one span line.
void append_attributes(detail::FixedWriter& writer, const SpanRecord& record) noexcept {
    static_cast<void>(writer.append_sv(",\"attributes\":["));
    for (std::size_t i = 0; i < record.attribute_count && i < MaxAttributes; ++i) {
        const SpanAttribute& attr = record.attributes[i];
        if (i > 0U) {
            static_cast<void>(writer.append_char(','));
        }
        static_cast<void>(writer.append_sv("{\"key\":\""));
        static_cast<void>(writer.append_escaped(attr.key_view()));
        static_cast<void>(writer.append_sv("\",\"type\":\""));
        static_cast<void>(writer.append_sv(tracing::to_string(attr.type)));
        static_cast<void>(writer.append_sv("\",\"value\":"));
        detail::append_attribute_value(writer, attr);
        static_cast<void>(writer.append_char('}'));
    }
    static_cast<void>(writer.append_sv("]}\n"));
}

} // namespace

// --- ConsoleTraceSink -------------------------------------------------------

void to_json(nlohmann::json& j, const ConsoleTraceSink& sink) {
    j = nlohmann::json{{"type", "ConsoleTraceSink"}, {"fd", sink.descriptor()}};
}

// --- NullTraceSink ----------------------------------------------------------

void to_json(nlohmann::json& j, const NullTraceSink&) {
    j = nlohmann::json{{"type", "NullTraceSink"}};
}

// --- JsonFileTraceSinkConfig -----------------------------------------------

std::string JsonFileTraceSinkConfig::to_string() const {
    return "JsonFileTraceSinkConfig(path=" + path + ", app_name=" + app_name +
           ", rotation=" + std::string(tracing::to_string(rotation)) +
           ", max_spans_per_window=" + std::to_string(max_spans_per_window) +
           ", window_ns=" + std::to_string(window_ns) + ")";
}

std::string to_string(const JsonFileTraceSinkConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const JsonFileTraceSinkConfig& config) {
    j = nlohmann::json{
        {"path", config.path},           {"app_name", config.app_name},
        {"rotation", config.rotation},   {"max_spans_per_window", config.max_spans_per_window},
        {"window_ns", config.window_ns},
    };
}

void from_json(const nlohmann::json& j, JsonFileTraceSinkConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto path = j.find("path");
    if (path != j.end() && path->is_string()) {
        out.path = path->get<std::string>();
    }
    const auto app_name = j.find("app_name");
    if (app_name != j.end() && app_name->is_string()) {
        out.app_name = app_name->get<std::string>();
    }
    const auto rotation = j.find("rotation");
    if (rotation != j.end()) {
        nlohmann::from_json(*rotation, out.rotation);
    }
    const auto max_spans = j.find("max_spans_per_window");
    if (max_spans != j.end() && max_spans->is_number_unsigned()) {
        out.max_spans_per_window = max_spans->get<std::uint64_t>();
    }
    const auto window_ns = j.find("window_ns");
    if (window_ns != j.end() && window_ns->is_number_unsigned()) {
        out.window_ns = window_ns->get<std::uint64_t>();
    }
}

// --- JsonFileTraceSink ------------------------------------------------------

std::string_view JsonFileTraceSink::window_filename(std::int64_t utc_ns) noexcept {
    // Label: Hourly "YYYYMMDDTHH", Daily "YYYYMMDD" (fixed-width digits).
    const chrono::CivilTime civil = chrono::civil_from_utc_ns(utc_ns);
    char label[16];
    std::size_t label_len = 0;
    detail::append_padded_decimal(label, sizeof label, label_len, civil.year, 4U);
    detail::append_padded_decimal(label, sizeof label, label_len, civil.month, 2U);
    detail::append_padded_decimal(label, sizeof label, label_len, civil.day, 2U);
    if (rotation_ == RotationPolicy::Hourly) {
        if (label_len < sizeof label) {
            label[label_len++] = 'T';
        }
        detail::append_padded_decimal(label, sizeof label, label_len, civil.hour, 2U);
    }
    // "<prefix>.<label>" into the build buffer; empty view when it does
    // not fit (open_for_window maps that to InvalidArgument).
    if (path_len_ + 1U + label_len >= sizeof(file_)) {
        return std::string_view{};
    }
    std::size_t len = 0;
    for (std::size_t i = 0; i < path_len_; ++i) {
        file_[len++] = path_[i];
    }
    file_[len++] = '.';
    for (std::size_t i = 0; i < label_len; ++i) {
        file_[len++] = label[i];
    }
    file_[len] = '\0';
    return std::string_view(file_, len);
}

core::Status JsonFileTraceSink::write_record_line(const SpanRecord& record,
                                                  std::optional<std::int64_t> utc) noexcept {
    const std::uint64_t end_mono = record.end.nanoseconds();
    const std::optional<std::int64_t> end_utc =
        chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(end_mono));

    detail::FixedWriter writer{scratch_, detail::json_scratch_capacity};
    append_identity_fields(writer, record, std::string_view(app_, app_len_));
    append_timing_fields(writer, record, std::string_view(boot_text_, chrono::boot_token_text_size),
                         utc, end_utc);
    append_location_fields(writer, record);
    append_attributes(writer, record);

    if (!writer.ok()) {
        // The line does not fit the scratch: nothing partial is written
        // (spec "Open and write failures are visible" — no invalid JSON),
        // and the loss is counted (spec trace-sinks "Scratch overflow
        // discards the line and counts it" — analysis #17).
        ++discarded_lines_;
        return std::unexpected(core::ErrorCode::BufferFull);
    }
    return write_all(writer.size());
}

std::string JsonFileTraceSink::to_string() const {
    std::string out = "JsonFileTraceSink(rotation=";
    out += tracing::to_string(rotation_);
    out += ", open=" + std::string(is_open() ? "true" : "false");
    out += ", file=\"" + std::string(path_, path_len_) + "\"";
    out += ", max_spans_per_window=" + std::to_string(max_per_window_);
    out += ", window_ns=" + std::to_string(window_ns_);
    out += ", dropped_in_window=" + std::to_string(dropped_in_window_);
    out += ", discarded_lines=" + std::to_string(discarded_lines_);
    out += ")";
    return out;
}

std::string to_string(const JsonFileTraceSink& sink) {
    return sink.to_string();
}

void to_json(nlohmann::json& j, const JsonFileTraceSink& sink) {
    j = nlohmann::json{
        {"type", "JsonFileTraceSink"},
        {"open", sink.is_open()},
        {"diagnostic", sink.to_string()},
    };
}

// --- ChromeTraceSinkConfig -------------------------------------------------

std::string ChromeTraceSinkConfig::to_string() const {
    return "ChromeTraceSinkConfig(path=" + path + ")";
}

std::string to_string(const ChromeTraceSinkConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const ChromeTraceSinkConfig& config) {
    j = nlohmann::json{{"path", config.path}};
}

void from_json(const nlohmann::json& j, ChromeTraceSinkConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto path = j.find("path");
    if (path != j.end() && path->is_string()) {
        out.path = path->get<std::string>();
    }
}

// --- ChromeTraceSink --------------------------------------------------------

std::string ChromeTraceSink::to_string() const {
    return "ChromeTraceSink(path=" + config_.path +
           ", open=" + std::string(is_open() ? "true" : "false") + ")";
}

std::string to_string(const ChromeTraceSink& sink) {
    return sink.to_string();
}

void to_json(nlohmann::json& j, const ChromeTraceSink& sink) {
    j = nlohmann::json{
        {"type", "ChromeTraceSink"}, {"open", sink.is_open()}, {"diagnostic", sink.to_string()}};
}

} // namespace nexigen::tracing
