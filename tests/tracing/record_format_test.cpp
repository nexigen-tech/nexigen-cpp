// Split from tracing_test.cpp: nexigen::tracing record and JSON writer formats.

#include "tracing_test_support.hpp"
#include "../support/tracing_config_drafts.hpp"

#include <nexigen/core/fixed_writer.hpp>

#include <type_traits>
#include <bit>
#include <nexigen/tracing/detail/attribute_format.hpp>
#include <nexigen/tracing/detail/location_intern.hpp>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <thread>

#if !defined(JSON_NOEXCEPTION) || JSON_NOEXCEPTION != 1
#error "record_format tests require JSON_NOEXCEPTION=1"
#endif

namespace {

[[nodiscard]] std::filesystem::path record_format_test_root() {
    std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    if (!std::filesystem::exists(root / "include/nexigen/tracing/tracer.hpp")) {
        root = std::filesystem::current_path();
        while (root.has_parent_path() &&
               !std::filesystem::exists(root / "include/nexigen/tracing/tracer.hpp")) {
            root = root.parent_path();
        }
    }
    return root;
}

// --- extended trace writer/sink coverage (change improve-test-coverage):
// every escaped byte class through both JSON writers plus empty chrome trace.
void test_trace_writer_bounds_full() {
    char small[3]{};
    core::FixedWriter writer{small, sizeof small};
    NX_CHECK(writer.append_char('a'));
    NX_CHECK(writer.append_sv("bc"));
    NX_CHECK(!writer.append_char('d'));
    NX_CHECK(!writer.ok());
    NX_CHECK(!writer.append_sv("x"));
    NX_CHECK(!writer.append_u64(1));
    NX_CHECK(!writer.append_i64(-1));
    NX_CHECK(!writer.append_double(1.0));
    NX_CHECK(!writer.append_hex16(1));
    NX_CHECK(!writer.append_escaped("x"));

    char buffer[256]{};
    core::FixedWriter all{buffer, sizeof buffer};
    NX_CHECK(all.append_u64(std::numeric_limits<std::uint64_t>::max()));
    NX_CHECK(all.append_i64(std::numeric_limits<std::int64_t>::min()));
    NX_CHECK(all.append_double(-0.0));
    NX_CHECK(all.append_hex16(0x0123456789abcdefULL));
    NX_CHECK(all.append_escaped("q\"\\\b\f\n\r\t\x02 and UTF-8"));
    NX_CHECK(all.ok());

    char tiny[4]{};
    core::FixedWriter escaped{tiny, sizeof tiny};
    NX_CHECK(!escaped.append_escaped("\x01"));
    NX_CHECK(!escaped.ok());

    // Non-finite doubles have no JSON literal: they render as null exactly
    // like nlohmann::json, so a JSONL/Chrome line stays parseable.
    char nonfinite[8]{};
    core::FixedWriter nan_writer{nonfinite, sizeof nonfinite};
    NX_CHECK(nan_writer.append_double(std::numeric_limits<double>::quiet_NaN()));
    NX_CHECK(std::string_view(nonfinite) == "null");
    char infinity[8]{};
    core::FixedWriter inf_writer{infinity, sizeof infinity};
    NX_CHECK(inf_writer.append_double(std::numeric_limits<double>::infinity()));
    NX_CHECK(std::string_view(infinity) == "null");
    char negative_infinity[8]{};
    core::FixedWriter neg_inf_writer{negative_infinity, sizeof negative_infinity};
    NX_CHECK(neg_inf_writer.append_double(-std::numeric_limits<double>::infinity()));
    NX_CHECK(std::string_view(negative_infinity) == "null");
}

void test_trace_writer_escape_matrix() {
    const std::string json_path = std::string(sink_tmp_dir) + "/escape-matrix.jsonl";
    const std::string chrome_path = std::string(sink_tmp_dir) + "/escape-matrix.json";
    static_cast<void>(::unlink(json_path.c_str()));
    static_cast<void>(::unlink(chrome_path.c_str()));

    const std::string escaped = "a\b\f\r\t\x01\x1f\"\\Кириллица";
    tracing::SpanRecord record = crafted_record(1'000'000'000ULL, escaped);
    static_cast<void>(record.attributes[3].store("ctl", std::string_view(escaped)));

    {
        tracing::JsonFileTraceSinkConfig config{};
        config.path = json_path;
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.on_event(record).has_value());
        NX_CHECK(sink.flush().has_value());
        sink.stop();
        const std::string content = read_file(json_path.c_str());
        const nlohmann::json parsed = parse_json_noexcept(content);
        NX_CHECK(!parsed.is_discarded());
        if (!parsed.is_discarded()) {
            NX_CHECK(parsed.at("name").get<std::string>() == escaped);
        }
    }

    {
        tracing::ChromeTraceSinkConfig config{};
        config.path = chrome_path;
        tracing::ChromeTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.on_event(record).has_value());
        NX_CHECK(sink.flush().has_value());
        sink.stop();
        const std::string content = read_file(chrome_path.c_str());
        const nlohmann::json parsed = parse_json_noexcept(content);
        NX_CHECK(!parsed.is_discarded());
        if (parsed.is_object()) {
            NX_CHECK(parsed["traceEvents"].size() == 1U);
        }
    }

    // Empty chrome trace: header/footer with no events.
    {
        const std::string empty_path = std::string(sink_tmp_dir) + "/empty.json";
        static_cast<void>(::unlink(empty_path.c_str()));
        tracing::ChromeTraceSinkConfig config{};
        config.path = empty_path;
        tracing::ChromeTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.flush().has_value());
        sink.stop();
        const std::string content = read_file(empty_path.c_str());
        const nlohmann::json parsed = parse_json_noexcept(content);
        NX_CHECK(!parsed.is_discarded());
        if (parsed.is_object()) {
            NX_CHECK(parsed["traceEvents"].empty());
        }
    }
}

// --- record serialization matrix (change improve-test-coverage):
// ids/context/attributes/record/config/dropped_stats round-trips.
void test_record_serialization_full() {
    // @scenario tracing/span-enums#Value-type JSON round-trips
    {
        const tracing::TraceId trace{0x0123456789abcdefULL};
        const tracing::SpanId span{0xfedcba9876543210ULL};
        NX_CHECK(trace.to_string() == "0123456789abcdef");
        NX_CHECK(tracing::to_string(span) == "fedcba9876543210");
        nlohmann::json json;
        tracing::to_json(json, trace);
        tracing::TraceId trace_back{};
        tracing::from_json(json, trace_back);
        NX_CHECK(trace_back == trace);
        tracing::to_json(json, span);
        tracing::SpanId span_back{};
        tracing::from_json(json, span_back);
        NX_CHECK(span_back == span);
        tracing::from_json(nlohmann::json(7), trace_back);
        NX_CHECK(trace_back == trace);
    }
    {
        tracing::SpanContext context{};
        context.trace_id = tracing::TraceId{1};
        context.span_id = tracing::SpanId{2};
        context.sampled = tracing::SamplingDecision::RecordAndSample;
        nlohmann::json json;
        tracing::to_json(json, context);
        tracing::SpanContext back{};
        tracing::from_json(json, back);
        NX_CHECK(back.trace_id == context.trace_id);
        NX_CHECK(back.sampled == context.sampled);
        NX_CHECK(context.to_string().find("0000000000000001") != std::string::npos);
    }
    {
        tracing::SpanAttribute attribute{};
        NX_CHECK(attribute.store("i", std::int64_t{-3}));
        nlohmann::json json;
        tracing::to_json(json, attribute);
        tracing::SpanAttribute attr_back{};
        tracing::from_json(json, attr_back);
        NX_CHECK(attr_back.type == tracing::SpanAttributeType::Int64);
        NX_CHECK(attribute.to_string().find("key=i") != std::string::npos);

        NX_CHECK(attribute.store("u", std::uint64_t{7}));
        NX_CHECK(attribute.store("d", 1.5));
        NX_CHECK(attribute.store("b", true));
        NX_CHECK(attribute.store("u64", std::uint64_t{42}));
        NX_CHECK(attribute.to_string().find("u64") != std::string::npos);
        NX_CHECK(attribute.store("s", std::string_view{"short-value"}));
        tracing::to_json(json, attribute);
        tracing::from_json(json, attr_back);
        NX_CHECK(attr_back.type == tracing::SpanAttributeType::String);
        NX_CHECK(attr_back.text_view() == "short-value");
        NX_CHECK(attribute.store("long", std::string_view{"long-enough-string-value"}));
        tracing::to_json(json, attribute);
        tracing::SpanAttribute long_back{};
        const std::uint64_t drops_before = tracing::detail::attribute_string_drops();
        tracing::from_json(json, long_back);
        NX_CHECK(long_back.type != tracing::SpanAttributeType::String);
        NX_CHECK(tracing::detail::attribute_string_drops() == drops_before + 1U);
    }
    {
        // Uppercase hex is accepted; empty and over-long ids leave the value.
        tracing::TraceId upper{};
        tracing::from_json(nlohmann::json("ABCDEF"), upper);
        NX_CHECK(upper.to_string() == "0000000000abcdef");
        tracing::TraceId untouched{0x1234};
        tracing::from_json(nlohmann::json(""), untouched);
        tracing::from_json(nlohmann::json("0123456789abcdef0"), untouched);
        NX_CHECK(untouched.to_string() == "0000000000001234");
        NX_CHECK(tracing::to_string(upper) == "0000000000abcdef");

        // An unknown attribute tag renders as Unknown/null instead of aborting.
        tracing::SpanAttribute bogus{};
        bogus.type = std::bit_cast<tracing::SpanAttributeType>(
            static_cast<std::underlying_type_t<tracing::SpanAttributeType>>(200U));
        NX_CHECK(bogus.to_string().find("Unknown") != std::string::npos);
        nlohmann::json bogus_json;
        tracing::to_json(bogus_json, bogus);
        NX_CHECK(bogus_json["value"].is_null());

        // Malformed attribute documents are rejected whole.
        // @scenario tracing/record-format#Parsing runs under `-fno-exceptions`
        tracing::SpanAttribute stable{};
        NX_CHECK(stable.store("k", std::int64_t{5}));
        const tracing::SpanAttribute before = stable;
        for (const auto& bad : std::vector<nlohmann::json>{
                 nlohmann::json(7),
                 nlohmann::json{{"type", "string"}},
                 nlohmann::json{{"key", "k"}, {"type", "bogus"}},
                 nlohmann::json{{"key", std::string(80, 'k')}, {"type", "string"}},
             }) {
            tracing::SpanAttribute target = before;
            tracing::from_json(bad, target);
            NX_CHECK(target.type == before.type);
            NX_CHECK(target.key_view() == before.key_view());
        }
    }
    {
        tracing::SpanRecord record = crafted_record(1'000'000'000ULL, "serialize");
        nlohmann::json json;
        tracing::to_json(json, record);
        tracing::SpanRecord back{};
        tracing::from_json(json, back);
        NX_CHECK(back.name_view() == record.name_view());
        NX_CHECK(back.kind == record.kind);
        NX_CHECK(record.to_string().find("serialize") != std::string::npos);
        tracing::from_json(nlohmann::json(42), back);
        NX_CHECK(back.name_view() == record.name_view());

        // A non-string name is ignored, and a location that cannot be interned
        // is cleared instead of keeping a stale pointer.
        tracing::from_json(nlohmann::json{{"name", 5}}, back);
        NX_CHECK(back.name_view() == record.name_view());
        tracing::from_json(nlohmann::json{{"file", std::string(200, 'f')}}, back);
        NX_CHECK(back.file_name == nullptr);
        tracing::from_json(nlohmann::json{{"function", std::string(200, 'g')}}, back);
        NX_CHECK(back.function_name == nullptr);
    }
    {
        // @scenario tracing/config-api#Existing behavior and diagnostics are pinned
        tracing::TraceProviderDraft config{};
        config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(3);
        config.max_tracers = 8;
        config.max_spans_per_window = 10;
        config.window_ns = 11;
        nlohmann::json json;
        tracing::to_json(json, config);
        tracing::TraceProviderDraft back{};
        tracing::from_json(json, back);
        NX_CHECK(back.max_tracers == 8U);
        NX_CHECK(back.background_cpus == config.background_cpus);
        // Legacy placement inputs are ignored; only background_cpus applies.
        // @scenario tracing/record-format#Legacy core_mask is ignored
        tracing::TraceProviderDraft legacy{};
        legacy.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1);
        tracing::from_json(nlohmann::json{{"core_mask", 5U}}, legacy);
        NX_CHECK(legacy.background_cpus == nexigen::runtime::CpuSet::from_core_mask(1));
        const nlohmann::json legacy_worker{
            {"worker_thread", {{"name", "legacy"}, {"cpus", {1, 2}}}}};
        tracing::from_json(legacy_worker, legacy);
        NX_CHECK(legacy.background_cpus == nexigen::runtime::CpuSet::from_core_mask(1));
        NX_CHECK(config.to_string().find("max_tracers") != std::string::npos);
        tracing::DroppedStats dropped{1, 2, 3};
        tracing::to_json(json, dropped);
        tracing::DroppedStats dropped_back{};
        tracing::from_json(json, dropped_back);
        NX_CHECK(dropped_back.total() == 6U);
        NX_CHECK(dropped.to_string().find("total=6") != std::string::npos);
    }
    // Regression: a valid empty-key Int64 attribute looks exactly like the
    // default staging value, so the old heuristic dropped it. It must
    // round-trip in place and keep the following attributes ordered.
    {
        // @scenario tracing/record-format#Attribute array helper preserves an empty-key attribute
        tracing::SpanRecord record = crafted_record(1'000'000'000ULL, "empty-key");
        NX_CHECK(record.attributes[0].store(std::string_view{}, std::int64_t{42}));
        nlohmann::json json;
        tracing::to_json(json, record);
        tracing::SpanRecord back{};
        tracing::from_json(json, back);
        NX_CHECK(back.attribute_count == record.attribute_count);
        NX_CHECK(back.attributes[0].key_view().empty());
        NX_CHECK(back.attributes[0].type == tracing::SpanAttributeType::Int64);
        NX_CHECK(back.attributes[0].value.i64 == 42);
        NX_CHECK(back.attributes[1].key_view() == "ratio");
    }
    // Regression: an integer-valued element with an unknown type tag is
    // malformed and must be skipped, not accepted as the staged default.
    {
        // @scenario tracing/record-format#Attribute array helper skips malformed elements
        nlohmann::json json;
        tracing::to_json(json, crafted_record(1'000'000'000ULL, "unknown-type"));
        json["attributes"] = nlohmann::json::array(
            {nlohmann::json{{"key", "bogus"}, {"type", "Bogus"}, {"value", 1}},
             nlohmann::json{{"key", "kept"}, {"type", "Int64"}, {"value", 7}}});
        tracing::SpanRecord back{};
        tracing::from_json(json, back);
        NX_CHECK(back.attribute_count == 1U);
        NX_CHECK(back.attributes[0].key_view() == "kept");
        NX_CHECK(back.attributes[0].value.i64 == 7);
    }
    // The array helper stores at most MaxAttributes elements.
    {
        // @scenario tracing/record-format#Attribute array helper respects the maximum
        nlohmann::json json;
        tracing::to_json(json, crafted_record(1'000'000'000ULL, "max-attributes"));
        nlohmann::json attributes = nlohmann::json::array();
        for (int i = 0; i < 6; ++i) {
            attributes.push_back(
                nlohmann::json{{"key", "k" + std::to_string(i)}, {"type", "Int64"}, {"value", i}});
        }
        json["attributes"] = attributes;
        tracing::SpanRecord back{};
        tracing::from_json(json, back);
        NX_CHECK(back.attribute_count == tracing::MaxAttributes);
        for (std::size_t i = 0; i < tracing::MaxAttributes; ++i) {
            NX_CHECK(back.attributes[i].key_view() == "k" + std::to_string(i));
            NX_CHECK(back.attributes[i].value.i64 == static_cast<std::int64_t>(i));
        }
    }
    // A reused record clears stale attribute slots when a reset is declared
    // (spec "Attribute array helper clears stale slots when a reset is declared").
    {
        tracing::SpanRecord record{};
        tracing::from_json(
            nlohmann::json{{"attributes", nlohmann::json::array({nlohmann::json{
                                              {"key", "a"}, {"type", "Int64"}, {"value", 1}}})}},
            record);
        NX_CHECK(record.attribute_count == 1U);
        NX_CHECK(record.attributes[0].key_view() == "a");

        // Declared count but no attributes array: slots cleared, count kept.
        tracing::from_json(nlohmann::json{{"attribute_count", 2U}}, record);
        NX_CHECK(record.attribute_count == 2U);
        NX_CHECK(record.attributes[0].key_view().empty());
        NX_CHECK(record.attributes[1].key_view().empty());
    }
    // Wrong-typed readers leave the whole value untouched.
    {
        // @scenario tracing/span-enums#Malformed JSON never aborts
        tracing::SpanId span{7};
        tracing::from_json(nlohmann::json(1), span);
        NX_CHECK(span.value() == 7U);
        tracing::SpanContext context_keep{};
        context_keep.trace_id = tracing::TraceId{5};
        tracing::from_json(nlohmann::json(1), context_keep);
        NX_CHECK(context_keep.trace_id.value() == 5U);
        tracing::SpanAttribute attr_keep{};
        NX_CHECK(attr_keep.store("k", std::int64_t{1}));
        tracing::from_json(nlohmann::json(1), attr_keep);
        NX_CHECK(attr_keep.key_view() == "k");
        tracing::from_json(nlohmann::json{{"key", "k"}}, attr_keep);
        NX_CHECK(attr_keep.type == tracing::SpanAttributeType::Int64);
        tracing::from_json(
            nlohmann::json{{"key", std::string(16, 'x')}, {"type", "Int64"}, {"value", 1}},
            attr_keep);
        NX_CHECK(attr_keep.key_view() == "k");
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "Int64"}, {"value", "wrong"}},
                           attr_keep);
        NX_CHECK(attr_keep.value.i64 == 1);
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "Uint64"}, {"value", "wrong"}},
                           attr_keep);
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "Double"}, {"value", "wrong"}},
                           attr_keep);
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "Bool"}, {"value", "wrong"}},
                           attr_keep);
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "String"}, {"value", 1}},
                           attr_keep);
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "Bogus"}, {"value", 1}},
                           attr_keep);
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "Int64"}}, attr_keep);
        tracing::SpanRecord record_keep = crafted_record(1'000'000'000ULL, "keep");
        tracing::from_json(nlohmann::json{{"kind", 7}}, record_keep);
        NX_CHECK(record_keep.name_view() == "keep");
        tracing::TraceProviderDraft config_keep{};
        config_keep.max_tracers = 3;
        tracing::from_json(nlohmann::json{{"max_tracers", "x"}}, config_keep);
        NX_CHECK(config_keep.max_tracers == 3U);
        tracing::DroppedStats dropped_keep{1, 2, 3};
        tracing::from_json(nlohmann::json{{"rate_limited", "x"}}, dropped_keep);
        NX_CHECK(dropped_keep.total() == 6U);
    }
}

void test_location_intern() {
    // Parallel restores exercise the LocationIntern lock (TSan catches a
    // regression). The table starts with only the few entries earlier tests
    // interned, so 16 fresh names comfortably fit.
    {
        std::atomic<int> failures{0};
        const auto restore = [&failures](int base) {
            for (int i = 0; i < 4; ++i) {
                tracing::SpanRecord record{};
                const std::string file = "conc-file-" + std::to_string(base * 4 + i);
                const std::string function = "conc-fn-" + std::to_string(base * 4 + i);
                tracing::from_json(nlohmann::json{{"file", file}, {"function", function}}, record);
                if (record.file_name == nullptr || record.function_name == nullptr) {
                    ++failures;
                }
            }
        };
        std::thread first(restore, 0);
        std::thread second(restore, 1);
        first.join();
        second.join();
        NX_CHECK(failures.load() == 0);
    }

    // The fixed-size table reports overflow; a reused destination is cleared
    // instead of keeping a stale location pointer. The overflow is also counted
    // so the loss is observable.
    {
        // @scenario tracing/record-format#Location intern overflow is counted
        tracing::SpanRecord record{};
        const std::uint64_t drops_before = tracing::detail::location_drops();
        bool overflowed = false;
        for (int i = 0; i < 200 && !overflowed; ++i) {
            const std::string file = "cap-file-" + std::to_string(i);
            const std::string function = "cap-fn-" + std::to_string(i);
            tracing::from_json(nlohmann::json{{"file", file}, {"function", function}}, record);
            overflowed = record.file_name == nullptr || record.function_name == nullptr;
        }
        NX_CHECK(overflowed);
        NX_CHECK(tracing::detail::location_drops() > drops_before);

        record.file_name = "stale";
        record.function_name = "stale";
        tracing::from_json(nlohmann::json{{"file", "cap-extra"}, {"function", "cap-extra"}},
                           record);
        NX_CHECK(record.file_name == nullptr);
        NX_CHECK(record.function_name == nullptr);
    }
}

void test_record_format_spec_details() {
    {
        // @scenario tracing/record-format#Full 64-bit id renders padded
        const tracing::TraceId trace{0x1a2b3c};
        NX_CHECK(trace.to_string() == "00000000001a2b3c");
        const tracing::SpanId span{0x1a2b3c};
        NX_CHECK(span.to_string() == "00000000001a2b3c");
    }
    {
        // @scenario tracing/record-format#Mixed-case hex parses
        tracing::TraceId trace{};
        tracing::from_json(nlohmann::json("1A2b3C"), trace);
        NX_CHECK(trace.value() == 0x1a2b3cULL);
        tracing::SpanId span{};
        tracing::from_json(nlohmann::json("1A2b3C"), span);
        NX_CHECK(span.value() == 0x1a2b3cULL);
    }
    {
        // @scenario tracing/record-format#Missing sampled field is ignored
        tracing::SpanContext context{};
        context.trace_id = tracing::TraceId{0x11};
        context.span_id = tracing::SpanId{0x22};
        context.sampled = tracing::SamplingDecision::RecordAndSample;
        tracing::from_json(
            nlohmann::json{{"trace_id", "0000000000000033"}, {"span_id", "0000000000000044"}},
            context);
        NX_CHECK(context.trace_id == tracing::TraceId{0x33});
        NX_CHECK(context.span_id == tracing::SpanId{0x44});
        NX_CHECK(context.sampled == tracing::SamplingDecision::RecordAndSample);
    }
    {
        // @scenario tracing/record-format#String longer than inline capacity is rejected whole
        tracing::SpanAttribute attr{};
        NX_CHECK(attr.store("keep", std::int64_t{9}));
        const tracing::SpanAttribute before = attr;
        const std::uint64_t drops_before = tracing::detail::attribute_string_drops();
        const std::string long_text(
            static_cast<std::size_t>(tracing::attribute_inline_text_capacity) + 1U, 's');
        tracing::from_json(nlohmann::json{{"key", "k"}, {"type", "String"}, {"value", long_text}},
                           attr);
        NX_CHECK(attr.key_view() == before.key_view());
        NX_CHECK(attr.type == before.type);
        NX_CHECK(attr.value.i64 == before.value.i64);
        NX_CHECK(tracing::detail::attribute_string_drops() == drops_before + 1U);
    }
    {
        // @scenario tracing/record-format#Header helper parses timing fields
        tracing::SpanRecord record{};
        record.trace_id = tracing::TraceId{0xaa};
        record.span_id = tracing::SpanId{0xbb};
        record.kind = tracing::SpanKind::Client;
        record.status = tracing::SpanStatus::Error;
        record.flags = tracing::SpanRecord::flag_ended_explicit;
        record.thread_id = 77U;
        record.start = chrono::Timestamp{10};
        record.end = chrono::Timestamp{20};
        tracing::from_json(nlohmann::json{{"start_ns", 1234U}, {"end_ns", 5678U}}, record);
        NX_CHECK(record.start == chrono::Timestamp{1234});
        NX_CHECK(record.end == chrono::Timestamp{5678});
        NX_CHECK(record.trace_id == tracing::TraceId{0xaa});
        NX_CHECK(record.span_id == tracing::SpanId{0xbb});
        NX_CHECK(record.kind == tracing::SpanKind::Client);
        NX_CHECK(record.status == tracing::SpanStatus::Error);
        NX_CHECK(record.flags == tracing::SpanRecord::flag_ended_explicit);
        NX_CHECK(record.thread_id == 77U);
    }
    {
        // @scenario tracing/record-format#Location helper interns file and function strings
        tracing::SpanRecord first{};
        tracing::from_json(
            nlohmann::json{{"file", "intern-file-stable.cpp"}, {"function", "intern_fn_stable"}},
            first);
        NX_CHECK(first.file_name != nullptr && first.function_name != nullptr);
        NX_CHECK(std::string_view(first.file_name) == "intern-file-stable.cpp");
        NX_CHECK(std::string_view(first.function_name) == "intern_fn_stable");
        tracing::SpanRecord second{};
        tracing::from_json(
            nlohmann::json{{"file", "intern-file-stable.cpp"}, {"function", "intern_fn_stable"}},
            second);
        NX_CHECK(second.file_name == first.file_name);
        NX_CHECK(second.function_name == first.function_name);
        tracing::from_json(nlohmann::json{{"name", 7}}, second);
        NX_CHECK(std::string_view(first.file_name) == "intern-file-stable.cpp");
    }
    {
        // clang-format off
        // @scenario tracing/record-format#Attribute array helper clears stale slots when a reset is declared
        // clang-format on
        tracing::SpanRecord record{};
        tracing::from_json(
            nlohmann::json{{"attributes", nlohmann::json::array({nlohmann::json{
                                              {"key", "a"}, {"type", "Int64"}, {"value", 1}}})}},
            record);
        NX_CHECK(record.attribute_count == 1U);
        NX_CHECK(record.attributes[0].key_view() == "a");
        tracing::from_json(nlohmann::json{{"attributes", "not-an-array"}, {"attribute_count", 2U}},
                           record);
        NX_CHECK(record.attribute_count == 2U);
        NX_CHECK(record.attributes[0].key_view().empty());
        NX_CHECK(record.attributes[1].key_view().empty());
        tracing::from_json(
            nlohmann::json{{"attributes", nlohmann::json::array({nlohmann::json{
                                              {"key", "b"}, {"type", "Int64"}, {"value", 2}}})}},
            record);
        NX_CHECK(record.attributes[0].key_view() == "b");
        tracing::from_json(nlohmann::json{{"attribute_count", 3U}}, record);
        NX_CHECK(record.attribute_count == 3U);
        NX_CHECK(record.attributes[0].key_view().empty());
        NX_CHECK(record.attributes[2].key_view().empty());
    }
    {
        // @scenario tracing/record-format#Partial DroppedStats JSON is accepted
        tracing::DroppedStats stats{1, 2, 3};
        tracing::from_json(nlohmann::json{{"rate_limited", 10U}, {"buffer_full", 20U}}, stats);
        NX_CHECK(stats.rate_limited == 10U);
        NX_CHECK(stats.buffer_full == 20U);
        NX_CHECK(stats.slot_exhausted == 3U);
    }
    {
        // @scenario tracing/record-format#Background CPU array sets the pool
        const std::array<std::uint32_t, 2> ids{2U, 5U};
        const auto cpus = nexigen::runtime::CpuSet::from_cpus(ids);
        NX_CHECK(cpus.has_value());
        const nlohmann::json document{{"background_cpus", nlohmann::json::array({2U, 5U})}};
        const auto parsed = tracing::ValidatedTracerProviderConfig::from_json(document);
        NX_CHECK(parsed.has_value());
        if (parsed && cpus) {
            NX_CHECK(parsed->background_cpus() == *cpus);
            NX_CHECK(parsed->max_tracers() == 16U);
            NX_CHECK(parsed->max_spans_per_window() == 0U);
            NX_CHECK(parsed->window_ns() == 0U);
            NX_CHECK(parsed->worker_poll_interval_us() ==
                     nexigen::runtime::WorkerTuning::default_poll_interval_us);
        }
        tracing::TraceProviderDraft draft{};
        draft.max_tracers = 9U;
        draft.max_spans_per_window = 11U;
        draft.window_ns = 13U;
        draft.worker_poll_interval_us = 500U;
        tracing::from_json(document, draft);
        if (cpus) {
            NX_CHECK(draft.background_cpus == *cpus);
        }
        NX_CHECK(draft.max_tracers == 9U);
        NX_CHECK(draft.max_spans_per_window == 11U);
        NX_CHECK(draft.window_ns == 13U);
        NX_CHECK(draft.worker_poll_interval_us == 500U);
    }
    {
        // @scenario tracing/record-format#Int64 attribute round-trips
        tracing::SpanAttribute attribute{};
        tracing::from_json(nlohmann::json{{"key", "x"}, {"type", "Int64"}, {"value", -7}},
                           attribute);
        NX_CHECK(attribute.key_view() == "x");
        NX_CHECK(attribute.type == tracing::SpanAttributeType::Int64);
        NX_CHECK(attribute.value.i64 == -7);
        tracing::SpanAttribute stable{};
        NX_CHECK(stable.store("keep", std::int64_t{1}));
        tracing::from_json(nlohmann::json{{"key", "x"}, {"type", "int64"}, {"value", -7}}, stable);
        NX_CHECK(stable.key_view() == "keep");
        NX_CHECK(stable.type == tracing::SpanAttributeType::Int64);
        NX_CHECK(stable.value.i64 == 1);
    }
    {
        // @scenario tracing/record-format#Out-of-range poll interval is clamped
        const auto rejected = tracing::ValidatedTracerProviderConfig::from_json(
            nlohmann::json{{"worker_poll_interval_us", std::uint64_t{4'294'967'296ULL}}});
        NX_CHECK(!rejected.has_value());
        if (!rejected.has_value()) {
            NX_CHECK(rejected.error() == core::ErrorCode::InvalidArgument);
        }
        const auto valid = tracing::ValidatedTracerProviderConfig::from_json(
            nlohmann::json{{"worker_poll_interval_us", 500ULL}});
        NX_CHECK(valid.has_value());
        if (valid.has_value()) {
            NX_CHECK(valid->worker_poll_interval_us() == 500U);
        }
    }
}

void test_record_format_complexity() {
    const std::filesystem::path root = record_format_test_root();
    NX_CHECK(std::filesystem::exists(root / "src/tracing/record_format.cpp"));
    const bool lizard_available = std::system("command -v lizard >/dev/null 2>&1") == 0;
    if (lizard_available) {
        const std::string check =
            "python3 '" + (root / "cmake/check_complexity.py").string() + "' --threshold 15 '" +
            (root / "src/tracing/record_format.cpp").string() + "' >/dev/null 2>&1";
        // @scenario tracing/record-format#Post-refactor lizard report
        NX_CHECK(std::system(check.c_str()) == 0);
    }
}

} // namespace

void suite_writer_bounds_full() {
    run_suite("writer_bounds_full", test_trace_writer_bounds_full);
}

void suite_writer_escape_matrix() {
    run_suite("writer_escape_matrix", test_trace_writer_escape_matrix);
}

void suite_serialization_full() {
    run_suite("serialization_full", test_record_serialization_full);
    run_suite("record_format_spec_details", test_record_format_spec_details);
    run_suite("location_intern", test_location_intern);
    run_suite("record_format_complexity", test_record_format_complexity);
}
