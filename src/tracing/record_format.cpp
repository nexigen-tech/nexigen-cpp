// nexigen::tracing — cold serialization bodies for the data-model value
// types (design D2/D4): TraceId/SpanId/SpanContext (task 3.1) and later in
// this file SpanAttribute/SpanRecord (task 3.2). Every allocating/std::string
// /nlohmann operation for the record model lives here, OFF the hot headers —
// span start/attribute/status/enqueue never include this TU's machinery.
//
// Hex contract: identifiers render as zero-padded 16-character lowercase hex
// (std::to_chars, base 16) in to_string and JSON; from_json accepts any-case
// hex of at most 16 digits and leaves the value untouched otherwise.
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include <nexigen/tracing/detail/attribute_format.hpp>
#include <nexigen/tracing/detail/location_intern.hpp>
#include <nexigen/tracing/span_context.hpp>
#include <nexigen/tracing/span_record.hpp>
#include <nexigen/tracing/trace_header.hpp>
#include <nexigen/tracing/tracer_provider.hpp>

#include "generated/json_schema_validation.hpp"
#include "tracing_config_validation.hpp"

namespace nexigen::tracing {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace
namespace {

/// Render a 64-bit id as exactly 16 zero-padded lowercase hex characters.
void format_hex16(std::uint64_t value, char (&out)[16]) noexcept {
    constexpr char digits[] = "0123456789abcdef";
    for (std::size_t i = 0; i < 16U; ++i) {
        // Most significant nibble first: nibble i occupies bits 60-4i.
        const unsigned shift = 60U - static_cast<unsigned>(i) * 4U;
        out[i] = digits[(value >> shift) & 0xFULL];
    }
}

/// Parse 1..16 hex digits into a 64-bit count; false on anything else.
[[nodiscard]] bool parse_hex16(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty() || text.size() > 16U) {
        return false;
    }
    std::uint64_t value = 0;
    for (const char c : text) {
        std::uint64_t digit = 0;
        if (c >= '0' && c <= '9') {
            digit = static_cast<std::uint64_t>(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = static_cast<std::uint64_t>(c - 'a') + 10U;
        } else if (c >= 'A' && c <= 'F') {
            digit = static_cast<std::uint64_t>(c - 'A') + 10U;
        } else {
            return false;
        }
        value = (value << 4U) | digit;
    }
    out = value;
    return true;
}

/// Stable-storage intern table for location strings restored by from_json:
/// file_name/function_name are pointers into PROGRAM-STATIC storage on the
/// producer side; deserialization cannot rebind that, so restored texts are
/// interned here (first-fit by content, capped, never allocating) and the
/// pointers stay stable for the process lifetime. Access is serialized because
/// cold-path deserialization may run on several threads. Distinct texts beyond
/// the cap are reported as `nullptr` (the caller clears the field) — a
/// documented bound, cold-path only.
class LocationIntern {
public:
    LocationIntern() noexcept {
        for (std::size_t i = 0; i < slot_count_max; ++i) {
            slots_[i] = storage_.data() + i * slot_capacity;
        }
    }

    /// Returns a stable NUL-terminated copy of `text`, or nullptr when the
    /// table is full or the text does not fit a slot.
    [[nodiscard]] const char* intern(std::string_view text) noexcept {
        if (text.empty() || text.size() >= slot_capacity) {
            return nullptr;
        }
        const std::lock_guard<std::mutex> lock{mutex_};
        for (std::size_t i = 0; i < used_; ++i) {
            if (std::string_view(slots_[i]) == text) {
                return slots_[i]; // already interned
            }
        }
        if (used_ >= slot_count_max) {
            detail::location_drop_count.fetch_add(1U, std::memory_order_relaxed);
            return nullptr;
        }
        char* const slot = slots_[used_++];
        for (std::size_t i = 0; i < text.size(); ++i) {
            slot[i] = text[i];
        }
        slot[text.size()] = '\0';
        return slot;
    }

private:
    static constexpr std::size_t slot_capacity = 128; ///< file/function names
    static constexpr std::size_t slot_count_max = 64;
    std::mutex mutex_{};
    std::array<char, slot_count_max * slot_capacity> storage_{};
    std::array<char*, slot_count_max> slots_{};
    std::size_t used_{0};
};

LocationIntern& location_intern() noexcept {
    static LocationIntern table{};
    return table;
}

/// Shared JSON writer for `TraceId`/`SpanId`: 16-char padded lowercase hex.
void to_json_hex_id(nlohmann::json& j, std::uint64_t value) {
    char hex[16];
    format_hex16(value, hex);
    j = std::string(hex, 16U);
}

/// Shared JSON reader for `TraceId`/`SpanId`: 1..16 any-case hex digits.
template <class Id> void from_json_hex_id(const nlohmann::json& j, Id& out) noexcept {
    const auto* const text = j.get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return; // non-string input: value untouched (no abort under -fno-exceptions)
    }
    std::uint64_t value = 0;
    if (parse_hex16(std::string_view(*text), value)) {
        out = Id{value};
    }
}

} // namespace

// --- TraceId / SpanId -------------------------------------------------------

std::string TraceId::to_string() const {
    char hex[16];
    format_hex16(value_, hex);
    return std::string(hex, 16U);
}

std::string SpanId::to_string() const {
    char hex[16];
    format_hex16(value_, hex);
    return std::string(hex, 16U);
}

std::string TraceHeader::to_string() const {
    return std::format("TraceHeader(trace_id={}, source_span_id={}, publish_timestamp_ns={}, "
                       "sequence_number={})",
                       trace_id.to_string(), source_span_id.to_string(), publish_timestamp_ns,
                       sequence_number);
}

std::string to_string(const TraceId& id) {
    return id.to_string();
}
std::string to_string(const SpanId& id) {
    return id.to_string();
}

void to_json(nlohmann::json& j, const TraceId& id) {
    to_json_hex_id(j, id.value());
}

void from_json(const nlohmann::json& j, TraceId& out) noexcept {
    from_json_hex_id(j, out);
}

void to_json(nlohmann::json& j, const SpanId& id) {
    to_json_hex_id(j, id.value());
}

void from_json(const nlohmann::json& j, SpanId& out) noexcept {
    from_json_hex_id(j, out);
}

// --- SpanContext ------------------------------------------------------------

std::string SpanContext::to_string() const {
    return "SpanContext(trace_id=" + trace_id.to_string() + ", span_id=" + span_id.to_string() +
           ", sampled=" + std::string(tracing::to_string(sampled)) + ")";
}

std::string to_string(const SpanContext& context) {
    return context.to_string();
}

void to_json(nlohmann::json& j, const SpanContext& context) {
    j = nlohmann::json{
        {"trace_id", context.trace_id},
        {"span_id", context.span_id},
        {"sampled", context.sampled},
    };
}

void from_json(const nlohmann::json& j, SpanContext& out) noexcept {
    if (!j.is_object()) {
        return; // wrong shape: everything untouched
    }
    const auto trace = j.find("trace_id");
    if (trace != j.end()) {
        nlohmann::from_json(*trace, out.trace_id);
    }
    const auto span = j.find("span_id");
    if (span != j.end()) {
        nlohmann::from_json(*span, out.span_id);
    }
    const auto sampled = j.find("sampled");
    if (sampled != j.end()) {
        nlohmann::from_json(*sampled, out.sampled);
    }
}

// --- SpanAttribute ----------------------------------------------------------

std::string SpanAttribute::to_string() const {
    std::string out = "SpanAttribute(key=" + std::string(key_view());
    out += ", type=" + std::string(tracing::to_string(type));
    out += ", value=";
    switch (type) {
        case SpanAttributeType::Int64:  out += std::to_string(value.i64); break;
        case SpanAttributeType::Uint64: out += std::to_string(value.u64); break;
        case SpanAttributeType::Double: out += std::to_string(value.f64); break;
        case SpanAttributeType::Bool:   out += value.b ? "true" : "false"; break;
        case SpanAttributeType::String:
            out += '"';
            out += std::string(text_view());
            out += '"';
            break;
        default: out += "Unknown"; break;
    }
    out += ")";
    return out;
}

std::string to_string(const SpanAttribute& attribute) {
    return attribute.to_string();
}

void to_json(nlohmann::json& j, const SpanAttribute& attribute) {
    nlohmann::json value;
    switch (attribute.type) {
        case SpanAttributeType::Int64:  value = attribute.value.i64; break;
        case SpanAttributeType::Uint64: value = attribute.value.u64; break;
        case SpanAttributeType::Double: value = attribute.value.f64; break;
        case SpanAttributeType::Bool:   value = attribute.value.b; break;
        case SpanAttributeType::String: value = std::string(attribute.text_view()); break;
        default:                        value = nullptr; break;
    }
    j = nlohmann::json{
        {"key", std::string(attribute.key_view())},
        {"type", attribute.type},
        {"value", value},
    };
}

[[nodiscard]] bool parse_attribute_value(const nlohmann::json& value, SpanAttributeType type,
                                         SpanAttribute& staged,
                                         std::string_view key_view) noexcept {
    switch (type) {
        case SpanAttributeType::Int64: {
            const auto* const number = value.get_ptr<const nlohmann::json::number_integer_t*>();
            if (number == nullptr) {
                return false;
            }
            static_cast<void>(staged.store(key_view, static_cast<std::int64_t>(*number)));
            return true;
        }
        case SpanAttributeType::Uint64: {
            const auto* const number = value.get_ptr<const nlohmann::json::number_unsigned_t*>();
            if (number == nullptr) {
                return false;
            }
            static_cast<void>(staged.store(key_view, static_cast<std::uint64_t>(*number)));
            return true;
        }
        case SpanAttributeType::Double: {
            const auto* const number = value.get_ptr<const nlohmann::json::number_float_t*>();
            if (number == nullptr) {
                return false;
            }
            static_cast<void>(staged.store(key_view, static_cast<double>(*number)));
            return true;
        }
        case SpanAttributeType::Bool: {
            const auto* const flag = value.get_ptr<const nlohmann::json::boolean_t*>();
            if (flag == nullptr) {
                return false;
            }
            static_cast<void>(staged.store(key_view, static_cast<bool>(*flag)));
            return true;
        }
        case SpanAttributeType::String: {
            const auto* const text = value.get_ptr<const nlohmann::json::string_t*>();
            if (text == nullptr) {
                return false;
            }
            const std::string_view text_view(*text);
            // Inline-representable strings restore exactly; LONGER strings
            // are producer-owned views that deserialization cannot rebind —
            // the attribute stays untouched (documented bound). The drop is
            // counted so the loss is observable.
            if (text_view.size() > attribute_inline_text_capacity) {
                detail::attribute_string_drop_count.fetch_add(1U, std::memory_order_relaxed);
                return false;
            }
            static_cast<void>(staged.store(key_view, text_view));
            return true;
        }
        default: return false; // unknown tag: untouched
    }
}

[[nodiscard]] bool parse_attribute(const nlohmann::json& j, SpanAttribute& out) noexcept {
    if (!j.is_object()) {
        return false; // wrong shape: untouched
    }
    const auto key = j.find("key");
    if (key == j.end() || !key->is_string()) {
        return false;
    }
    const auto* const key_text = key->get_ptr<const nlohmann::json::string_t*>();
    if (key_text == nullptr) {
        return false;
    }
    const std::string_view key_view(*key_text);
    if (key_view.size() > attribute_key_capacity) {
        return false; // oversized key: rejected whole, nothing changes
    }
    const auto type_field = j.find("type");
    if (type_field == j.end() || !type_field->is_string()) {
        return false;
    }
    const auto* const type_text = type_field->get_ptr<const nlohmann::json::string_t*>();
    if (type_text == nullptr) {
        return false;
    }
    // An unknown tag is a malformed element, not a silent fallback to the
    // destination's current type: reject the whole attribute.
    SpanAttributeType parsed_type{};
    if (!from_string(std::string_view(*type_text), parsed_type)) {
        return false;
    }
    const auto value_field = j.find("value");
    if (value_field == j.end()) {
        return false;
    }
    // Parse into a staging attribute; commit only on a clean field parse so a
    // wrong-typed value leaves the WHOLE attribute untouched.
    SpanAttribute staged = out;
    if (!parse_attribute_value(*value_field, parsed_type, staged, key_view)) {
        return false;
    }
    out = staged;
    return true;
}

void from_json(const nlohmann::json& j, SpanAttribute& out) noexcept {
    static_cast<void>(parse_attribute(j, out));
}

// --- SpanRecord -------------------------------------------------------------

std::string SpanRecord::to_string() const {
    std::string out = "SpanRecord(trace_id=" + trace_id.to_string();
    out += ", span_id=" + span_id.to_string();
    out += ", parent_span_id=" + parent_span_id.to_string();
    out += ", kind=" + std::string(tracing::to_string(kind));
    out += ", status=" + std::string(tracing::to_string(status));
    out += ", flags=" + std::to_string(flags);
    out += ", thread_id=" + std::to_string(thread_id);
    out += ", start_ns=" + std::to_string(start.nanoseconds());
    out += ", end_ns=" + std::to_string(end.nanoseconds());
    out += ", duration_ns=" + std::to_string(duration_ns());
    out += ", name=" + std::string(name_view());
    out += ", file=" + std::string(file_name != nullptr ? file_name : "");
    out += ":" + std::to_string(line);
    out += ", function=" + std::string(function_name != nullptr ? function_name : "");
    out += ", column=" + std::to_string(column);
    out += ", attributes=[";
    for (std::size_t i = 0; i < attribute_count && i < MaxAttributes; ++i) {
        if (i > 0U) {
            out += ", ";
        }
        out += attributes[i].to_string();
    }
    out += "])";
    return out;
}

std::string to_string(const SpanRecord& record) {
    return record.to_string();
}

namespace detail {

void write_tracer_json(nlohmann::json& j, std::string_view scope) {
    j = nlohmann::json{{"scope", std::string(scope)}};
}

void write_scoped_span_json(nlohmann::json& j, std::string_view name, SpanKind kind,
                            SpanStatus status, bool active) {
    j = nlohmann::json{
        {"name", std::string(name)},
        {"kind", kind},
        {"status", status},
        {"active", active},
    };
}

void write_composite_trace_sink_json(nlohmann::json& j, std::size_t members) {
    j = nlohmann::json{{"type", "CompositeTraceSink"}, {"members", members}};
}

} // namespace detail

void to_json(nlohmann::json& j, const SpanRecord& record) {
    nlohmann::json attributes = nlohmann::json::array();
    for (std::size_t i = 0; i < record.attribute_count && i < MaxAttributes; ++i) {
        attributes.push_back(record.attributes[i]);
    }
    j = nlohmann::json{
        {"trace_id", record.trace_id},
        {"span_id", record.span_id},
        {"parent_span_id", record.parent_span_id},
        {"kind", record.kind},
        {"status", record.status},
        {"flags", record.flags},
        {"attribute_count", record.attribute_count},
        {"thread_id", record.thread_id},
        {"start_ns", record.start.nanoseconds()},
        {"end_ns", record.end.nanoseconds()},
        {"name", std::string(record.name_view())},
        {"file", std::string(record.file_name != nullptr ? record.file_name : "")},
        {"function", std::string(record.function_name != nullptr ? record.function_name : "")},
        {"line", record.line},
        {"column", record.column},
        {"attributes", attributes},
    };
}

void from_json_header(const nlohmann::json& j, SpanRecord& out, bool allow_monotonic) noexcept {
    const auto trace = j.find("trace_id");
    if (trace != j.end()) {
        nlohmann::from_json(*trace, out.trace_id);
    }
    const auto span = j.find("span_id");
    if (span != j.end()) {
        nlohmann::from_json(*span, out.span_id);
    }
    const auto parent = j.find("parent_span_id");
    if (parent != j.end()) {
        nlohmann::from_json(*parent, out.parent_span_id);
    }
    const auto kind = j.find("kind");
    if (kind != j.end()) {
        nlohmann::from_json(*kind, out.kind);
    }
    const auto status = j.find("status");
    if (status != j.end()) {
        nlohmann::from_json(*status, out.status);
    }
    static_cast<void>(core::json_field::read_unsigned(j, "flags", out.flags));
    static_cast<void>(core::json_field::read_unsigned(j, "attribute_count", out.attribute_count));
    static_cast<void>(core::json_field::read_unsigned(j, "thread_id", out.thread_id));
    if (!allow_monotonic) {
        return;
    }
    std::uint64_t number = 0U;
    if (core::json_field::read_unsigned(j, "start_mono_ns", number) ||
        core::json_field::read_unsigned(j, "start_ns", number)) {
        out.start = chrono::Timestamp{number};
        number = 0U;
    }
    if (core::json_field::read_unsigned(j, "end_mono_ns", number) ||
        core::json_field::read_unsigned(j, "end_ns", number)) {
        out.end = chrono::Timestamp{number};
    }
}

void from_json_name(const nlohmann::json& j, SpanRecord& out) noexcept {
    const auto name = j.find("name");
    if (name == j.end() || !name->is_string()) {
        return;
    }
    const auto* const text = name->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return;
    }
    const std::size_t take =
        text->size() <= SpanRecord::name_capacity ? text->size() : SpanRecord::name_capacity;
    for (std::size_t i = 0; i < take; ++i) {
        out.name[i] = (*text)[i];
    }
    out.name[take] = '\0';
}

void from_json_location(const nlohmann::json& j, SpanRecord& out) noexcept {
    const auto file = j.find("file");
    if (file != j.end() && file->is_string()) {
        const auto* const text = file->get_ptr<const nlohmann::json::string_t*>();
        if (text != nullptr) {
            // Restored location text is interned into stable process-static
            // storage (see LocationIntern): pointers stay valid; a text that
            // does not fit is cleared instead of retaining a stale pointer.
            out.file_name = location_intern().intern(std::string_view(*text));
        }
    }
    const auto function = j.find("function");
    if (function != j.end() && function->is_string()) {
        const auto* const text = function->get_ptr<const nlohmann::json::string_t*>();
        if (text != nullptr) {
            out.function_name = location_intern().intern(std::string_view(*text));
        }
    }
    static_cast<void>(core::json_field::read_unsigned(j, "line", out.line));
    static_cast<void>(core::json_field::read_unsigned(j, "column", out.column));
}

void from_json_attributes(const nlohmann::json& j, SpanRecord& out) noexcept {
    const auto attributes = j.find("attributes");
    if (attributes == j.end() || !attributes->is_array()) {
        // Match SpanFrame::read_attributes: clear stale slots only when the
        // JSON signals an attribute reset — a present non-array `attributes`,
        // or a declared `attribute_count` without the array.
        const bool present_non_array = attributes != j.end();
        std::uint64_t count = 0U;
        const bool declares_count = core::json_field::read_unsigned(j, "attribute_count", count);
        if (present_non_array || declares_count) {
            for (auto& attribute : out.attributes) {
                attribute = SpanAttribute{};
            }
        }
        return;
    }
    std::uint8_t count = 0;
    for (const auto& element : *attributes) {
        if (count >= MaxAttributes) {
            break;
        }
        SpanAttribute staged{};
        // The explicit parse signal tells a valid empty-key attribute apart
        // from an element that did not parse; malformed elements are skipped.
        if (!parse_attribute(element, staged)) {
            continue;
        }
        out.attributes[count] = staged;
        ++count;
    }
    out.attribute_count = count;
}

void from_json_fields(const nlohmann::json& j, SpanRecord& out, bool allow_monotonic) noexcept {
    from_json_header(j, out, allow_monotonic);
    from_json_name(j, out);
    from_json_location(j, out);
    from_json_attributes(j, out);
}

void from_json(const nlohmann::json& j, SpanRecord& out) noexcept {
    if (!j.is_object()) {
        return; // scalar/array/null: the record is unchanged
    }
    from_json_fields(j, out, true);
}

bool parse_trace_line(std::string_view line, SpanRecord& out, std::string* start_iso,
                      std::string* end_iso, bool* legacy) noexcept {
    const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return false;
    }
    const bool is_legacy = !parsed.contains("start_mono_ns") || !parsed.contains("end_mono_ns") ||
                           !parsed.contains("boot");
    SpanRecord staged = out;
    if (is_legacy) {
        staged.start = chrono::Timestamp{0U};
        staged.end = chrono::Timestamp{0U};
    }
    from_json_fields(parsed, staged, !is_legacy);
    const auto read_iso = [&parsed](const char* key, std::string* destination) {
        if (destination == nullptr) {
            return;
        }
        destination->clear();
        const auto field = parsed.find(key);
        if (field == parsed.end() || !field->is_string()) {
            return;
        }
        const auto* const text = field->get_ptr<const nlohmann::json::string_t*>();
        if (text != nullptr) {
            *destination = *text;
        }
    };
    read_iso("start", start_iso);
    read_iso("end", end_iso);
    out = staged;
    if (legacy != nullptr) {
        *legacy = is_legacy;
    }
    return true;
}

// --- TracerProviderConfig / DroppedStats (declared in tracer_provider.hpp;

// bodies here so the hot headers stay free of cold serialization machinery).

ValidatedTracerProviderConfig::Builder& ValidatedTracerProviderConfig::Builder::set_background_cpus(
    nexigen::runtime::CpuSet value) noexcept {
    background_cpus_ = std::move(value);
    return *this;
}

ValidatedTracerProviderConfig::Builder&
ValidatedTracerProviderConfig::Builder::set_max_tracers(std::uint32_t value) noexcept {
    max_tracers_ = value;
    return *this;
}

ValidatedTracerProviderConfig::Builder&
ValidatedTracerProviderConfig::Builder::set_max_spans_per_window(std::uint64_t value) noexcept {
    max_spans_per_window_ = value;
    return *this;
}

ValidatedTracerProviderConfig::Builder&
ValidatedTracerProviderConfig::Builder::set_window_ns(std::uint64_t value) noexcept {
    window_ns_ = value;
    return *this;
}

ValidatedTracerProviderConfig::Builder&
ValidatedTracerProviderConfig::Builder::set_worker_poll_interval_us(std::uint32_t value) noexcept {
    worker_poll_interval_us_ = value;
    return *this;
}

core::Result<ValidatedTracerProviderConfig>
ValidatedTracerProviderConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedTracerProviderConfig out;
    out.background_cpus_ = background_cpus_;
    out.max_tracers_ = max_tracers_;
    out.max_spans_per_window_ = max_spans_per_window_;
    out.window_ns_ = window_ns_;
    out.worker_poll_interval_us_ = worker_poll_interval_us_;
    if (const core::Status valid =
            config_validation::tracer_provider_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedTracerProviderConfig::to_string() const {
    return std::format("TracerProviderConfig(background_cpus={}, "
                       "max_tracers={}, max_spans_per_window={}, "
                       "window_ns={}, worker_poll_interval_us={})",
                       background_cpus_.to_string(), max_tracers_, max_spans_per_window_,
                       window_ns_, worker_poll_interval_us_);
}

void to_json(nlohmann::json& j, const ValidatedTracerProviderConfig& config) {
    j = nlohmann::json{
        {"background_cpus", config.background_cpus()},
        {"max_tracers", config.max_tracers()},
        {"max_spans_per_window", config.max_spans_per_window()},
        {"window_ns", config.window_ns()},
        {"worker_poll_interval_us", config.worker_poll_interval_us()},
    };
}

core::Result<ValidatedTracerProviderConfig>
ValidatedTracerProviderConfig::from_json(const nlohmann::json& j,
                                         std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_tracer_provider_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    if (const auto background = j.find("background_cpus"); background != j.end()) {
        nexigen::runtime::CpuSet cpus{};
        if (!nexigen::runtime::parse_cpu_set_json(*background, cpus)) {
            if (failure_field != nullptr) {
                *failure_field = "background_cpus";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_background_cpus(std::move(cpus));
    }
    std::uint32_t max_tracers = 16;
    core::json_field::read_unsigned(j, "max_tracers", max_tracers);
    builder.set_max_tracers(max_tracers);
    std::uint64_t max_spans = 0;
    core::json_field::read_unsigned(j, "max_spans_per_window", max_spans);
    builder.set_max_spans_per_window(max_spans);
    std::uint64_t window = 0;
    core::json_field::read_unsigned(j, "window_ns", window);
    builder.set_window_ns(window);
    std::uint32_t poll = nexigen::runtime::WorkerTuning::default_poll_interval_us;
    if (const auto poll_it = j.find("worker_poll_interval_us"); poll_it != j.end()) {
        if (!poll_it->is_number_unsigned()) {
            if (failure_field != nullptr) {
                *failure_field = "worker_poll_interval_us";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        poll = static_cast<std::uint32_t>(std::min<std::uint64_t>(
            poll_it->get<std::uint64_t>(), std::numeric_limits<std::uint32_t>::max()));
    }
    builder.set_worker_poll_interval_us(poll);
    return builder.build(failure_field);
}

std::string DroppedStats::to_string() const {
    return "DroppedStats(rate_limited=" + std::to_string(rate_limited) +
           ", buffer_full=" + std::to_string(buffer_full) +
           ", slot_exhausted=" + std::to_string(slot_exhausted) +
           ", total=" + std::to_string(total()) + ")";
}

std::string to_string(const DroppedStats& stats) {
    return stats.to_string();
}

void to_json(nlohmann::json& j, const DroppedStats& stats) {
    j = nlohmann::json{
        {"rate_limited", stats.rate_limited},
        {"buffer_full", stats.buffer_full},
        {"slot_exhausted", stats.slot_exhausted},
    };
}

void from_json(const nlohmann::json& j, DroppedStats& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    static_cast<void>(core::json_field::read_unsigned(j, "rate_limited", out.rate_limited));
    static_cast<void>(core::json_field::read_unsigned(j, "buffer_full", out.buffer_full));
    static_cast<void>(core::json_field::read_unsigned(j, "slot_exhausted", out.slot_exhausted));
}

} // namespace nexigen::tracing
