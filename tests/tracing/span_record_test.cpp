// Split from tracing_test.cpp: nexigen::tracing span record.

#include "tracing_test_support.hpp"

namespace {

bool same_attribute(const tracing::SpanAttribute& a, const tracing::SpanAttribute& b) {
    using tracing::SpanAttributeType;
    if (a.type != b.type || a.text_inline != b.text_inline) {
        return false;
    }
    if (a.key_view() != b.key_view()) {
        return false;
    }
    switch (a.type) {
        case SpanAttributeType::Int64:  return a.value.i64 == b.value.i64;
        case SpanAttributeType::Uint64: return a.value.u64 == b.value.u64;
        case SpanAttributeType::Double: return a.value.f64 == b.value.f64;
        case SpanAttributeType::Bool:   return a.value.b == b.value.b;
        case SpanAttributeType::String:
            if (a.text_inline) {
                return a.value.inline_text.length == b.value.inline_text.length &&
                       std::string_view(a.value.inline_text.text, a.value.inline_text.length) ==
                           std::string_view(b.value.inline_text.text, b.value.inline_text.length);
            }
            return a.value.view.data == b.value.view.data &&
                   a.value.view.length == b.value.view.length;
    }
    return false;
}

bool same_record_identity(const tracing::SpanRecord& a, const tracing::SpanRecord& b) {
    return a.trace_id == b.trace_id && a.span_id == b.span_id &&
           a.parent_span_id == b.parent_span_id && a.kind == b.kind && a.status == b.status &&
           a.flags == b.flags && a.attribute_count == b.attribute_count &&
           a.thread_id == b.thread_id;
}

bool same_record_location(const tracing::SpanRecord& a, const tracing::SpanRecord& b) {
    if (a.start != b.start || a.end != b.end || a.line != b.line || a.column != b.column ||
        a.name_view() != b.name_view()) {
        return false;
    }
    return std::string_view(a.file_name) == std::string_view(b.file_name) &&
           std::string_view(a.function_name) == std::string_view(b.function_name);
}

bool same_record(const tracing::SpanRecord& a, const tracing::SpanRecord& b) {
    if (!same_record_identity(a, b) || !same_record_location(a, b)) {
        return false;
    }
    for (std::size_t i = 0; i < tracing::MaxAttributes; ++i) {
        if (!same_attribute(a.attributes[i], b.attributes[i])) {
            return false;
        }
    }
    return true;
}

void test_span_record() {
    using tracing::SpanRecord;
    using tracing::SpanAttributeType;

    // Compile-time pins mirrored in the test TU (public layout = wire shape).
    // @scenario tracing/span-context#Record shape is pinned at compile time
    static_assert(sizeof(SpanRecord) == 320);
    static_assert(alignof(SpanRecord) == 64);
    static_assert(std::is_trivially_copyable_v<SpanRecord>);
    static_assert(offsetof(SpanRecord, trace_id) == 0);
    static_assert(offsetof(SpanRecord, span_id) == 8);
    static_assert(offsetof(SpanRecord, parent_span_id) == 16);
    static_assert(offsetof(SpanRecord, kind) == 24);
    static_assert(offsetof(SpanRecord, status) == 25);
    static_assert(offsetof(SpanRecord, flags) == 26);
    static_assert(offsetof(SpanRecord, attribute_count) == 27);
    static_assert(offsetof(SpanRecord, thread_id) == 28);
    static_assert(offsetof(SpanRecord, start) == 32);
    static_assert(offsetof(SpanRecord, end) == 40);
    static_assert(offsetof(SpanRecord, file_name) == 48);
    static_assert(offsetof(SpanRecord, function_name) == 56);
    static_assert(offsetof(SpanRecord, line) == 64);
    static_assert(offsetof(SpanRecord, column) == 68);
    static_assert(offsetof(SpanRecord, name) == 72);
    static_assert(offsetof(SpanRecord, attributes) == 120);

    // A fully populated record.
    SpanRecord record{};
    record.trace_id = tracing::TraceId{0x0123456789ABCDEFULL};
    record.span_id = tracing::SpanId{0xFEDCBA9876543210ULL};
    record.parent_span_id = tracing::SpanId{0x1ULL};
    record.kind = tracing::SpanKind::Server;
    record.status = tracing::SpanStatus::Error;
    record.flags = SpanRecord::flag_ended_explicit;
    record.thread_id = 4242;
    record.start = chrono::Timestamp{1'000};
    record.end = chrono::Timestamp{2'500};
    record.file_name = "engine.cpp";
    record.function_name = "void run_engine()";
    record.line = 77;
    record.column = 13;
    const std::string_view name_text = "simulation-step";
    for (std::size_t i = 0; i < name_text.size(); ++i) {
        record.name[i] = name_text[i];
    }
    record.name[name_text.size()] = '\0';
    static_cast<void>(record.attributes[0].store("retries", std::int64_t{3}));
    static_cast<void>(record.attributes[1].store("ratio", 0.5));
    static_cast<void>(record.attributes[2].store("ok", true));
    static_cast<void>(record.attributes[3].store("tag", std::string_view("hil")));
    record.attribute_count = 4;

    NX_CHECK(record.duration_ns() == 1'500);
    NX_CHECK(record.name_view() == "simulation-step");

    // Lossless byte-for-byte copy: every field equal.
    {
        SpanRecord copy{};
        std::memcpy(&copy, &record, sizeof(SpanRecord));
        // @scenario tracing/span-context#Records copy losslessly
        NX_CHECK(copy.trace_id == record.trace_id);
        NX_CHECK(copy.span_id == record.span_id);
        NX_CHECK(copy.parent_span_id == record.parent_span_id);
        NX_CHECK(copy.kind == record.kind);
        NX_CHECK(copy.status == record.status);
        NX_CHECK(copy.flags == record.flags);
        NX_CHECK(copy.attribute_count == record.attribute_count);
        NX_CHECK(copy.thread_id == record.thread_id);
        NX_CHECK(copy.start == record.start);
        NX_CHECK(copy.end == record.end);
        NX_CHECK(std::string_view(copy.file_name) == "engine.cpp");
        NX_CHECK(std::string_view(copy.function_name) == "void run_engine()");
        NX_CHECK(copy.line == record.line && copy.column == record.column);
        NX_CHECK(copy.name_view() == record.name_view());
        for (std::size_t i = 0; i < tracing::MaxAttributes; ++i) {
            NX_CHECK(copy.attributes[i].type == record.attributes[i].type);
            NX_CHECK(copy.attributes[i].key_view() == record.attributes[i].key_view());
            NX_CHECK(same_attribute(copy.attributes[i], record.attributes[i]));
        }
    }

    // Diagnostics: member/free agreement, std::format equality, content.
    {
        const std::string member = record.to_string();
        // @scenario tracing/span-enums#Member and free functions agree
        NX_CHECK(member == tracing::to_string(record));
        // @scenario tracing/span-enums#Class instances format as their diagnostic string
        NX_CHECK(std::format("{}", record) == member);
        NX_CHECK(member.find("0123456789abcdef") != std::string::npos);
        NX_CHECK(member.find("fedcba9876543210") != std::string::npos);
        NX_CHECK(member.find("Server") != std::string::npos);
        NX_CHECK(member.find("Error") != std::string::npos);
        NX_CHECK(member.find("simulation-step") != std::string::npos);
    }

    // JSON round-trip: ids as 16-char hex, kind/status canonical, timestamps
    // and location and all four typed attributes survive.
    {
        // @scenario tracing/span-context#Record serialization round-trips
        const nlohmann::json j = record;
        NX_CHECK(j.at("trace_id").get<std::string>() == "0123456789abcdef");
        NX_CHECK(j.at("span_id").get<std::string>() == "fedcba9876543210");
        NX_CHECK(j.at("parent_span_id").get<std::string>() == "0000000000000001");
        NX_CHECK(j.at("kind").get<std::string>() == "Server");
        NX_CHECK(j.at("status").get<std::string>() == "Error");
        NX_CHECK(j.at("thread_id").get<std::uint32_t>() == 4242);
        NX_CHECK(j.at("start_ns").get<std::uint64_t>() == 1'000);
        NX_CHECK(j.at("end_ns").get<std::uint64_t>() == 2'500);
        NX_CHECK(j.at("name").get<std::string>() == "simulation-step");
        NX_CHECK(j.at("file").get<std::string>() == "engine.cpp");
        NX_CHECK(j.at("line").get<std::uint32_t>() == 77);

        SpanRecord back{};
        nlohmann::from_json(j, back);
        NX_CHECK(back.trace_id == record.trace_id);
        NX_CHECK(back.span_id == record.span_id);
        NX_CHECK(back.parent_span_id == record.parent_span_id);
        NX_CHECK(back.kind == record.kind);
        NX_CHECK(back.status == record.status);
        NX_CHECK(back.flags == record.flags);
        NX_CHECK(back.thread_id == record.thread_id);
        NX_CHECK(back.start == record.start && back.end == record.end);
        NX_CHECK(back.name_view() == record.name_view());
        NX_CHECK(back.attribute_count == 4);
        NX_CHECK(back.attributes[0].type == SpanAttributeType::Int64 &&
                 back.attributes[0].value.i64 == 3);
        NX_CHECK(back.attributes[1].type == SpanAttributeType::Double &&
                 back.attributes[1].value.f64 == 0.5);
        NX_CHECK(back.attributes[2].type == SpanAttributeType::Bool && back.attributes[2].value.b);
        NX_CHECK(back.attributes[3].type == SpanAttributeType::String &&
                 back.attributes[3].text_view() == "hil");
        NX_CHECK(back.line == 77 && back.column == 13);
        // Location text restores through the intern table (stable storage).
        NX_CHECK(std::string_view(back.file_name) == "engine.cpp");
        NX_CHECK(std::string_view(back.function_name) == "void run_engine()");
    }

    // Hostile JSON: scalars/arrays/null/wrong-typed fields on the populated
    // record — returns normally, record unchanged.
    {
        // @scenario tracing/span-context#Hostile JSON leaves the record unchanged
        const SpanRecord before = record;
        const std::array<nlohmann::json, 5> hostile{
            nlohmann::json(5), nlohmann::json{1, 2}, nlohmann::json(nullptr),
            nlohmann::json{{"trace_id", 12}, {"kind", 7}, {"name", false}, {"start_ns", "text"}},
            nlohmann::json{{"name", nullptr}}};
        for (const nlohmann::json& bad : hostile) {
            nlohmann::from_json(bad, record);
            NX_CHECK(same_record(record, before));
        }
        // A valid attributes array with only unparseable elements resets the
        // count but leaves the rest of the record untouched.
        SpanRecord attr_record = before;
        nlohmann::from_json(
            nlohmann::json{
                {"attributes", nlohmann::json::array({{"key", "x"}, {"type", "Unknown"}})}},
            attr_record);
        NX_CHECK(attr_record.attribute_count == 0U);
        NX_CHECK(attr_record.trace_id == before.trace_id);
    }

    // Bounded views never read past the fixed arrays when a peer/caller
    // leaves a field without a NUL terminator.
    {
        tracing::SpanAttribute raw_key{};
        std::memset(raw_key.key, 'k', sizeof raw_key.key);
        NX_CHECK(raw_key.key_view().size() == tracing::attribute_key_capacity);

        SpanRecord raw_name{};
        std::memset(raw_name.name, 'n', sizeof raw_name.name);
        NX_CHECK(raw_name.name_view().size() == SpanRecord::name_capacity);
    }
}

// --- parent_stack suite (task 4.1 / design D7; spec tracing/span-context
// "Automatic intra-thread parent tracking"): nested/sibling frame chaining,
// explicit-parent override semantics, roots on empty stacks, over-deep
// bounded roots, end-with-active-children truncation — plus the affinity
// pin/read round-trip with error paths on a probe thread. Provider-level
// automatic chains land in the scoped_span suite (task 6.2).

} // namespace

void suite_span_record() {
    run_suite("span_record", test_span_record);
}
