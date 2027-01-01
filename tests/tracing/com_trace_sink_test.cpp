// Tests nexigen::tracing::ComTraceSink (change add-iceoryx2-trace-sink;
// spec tracing/com-trace-sink). Build only when NEXIGEN_ENABLE_COM=ON.
//
// The suite shares the tracing allocation-arena harness: operator new is
// re-backed by a fixed arena, so `arena_used()` is an exact C++-heap counter
// (iceoryx2's Rust allocations go through the system allocator and are outside
// that counter; the structural no-allocation guarantee of `on_event` is what is
// asserted).
#include "tracing_test_support.hpp"
#include "../support/tracing_config_drafts.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>

#if defined(__x86_64__)
#include <x86intrin.h>
#endif

#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/tracing/span_record.hpp>
#include <nexigen/tracing/com_trace_sink.hpp>
#include <nexigen/tracing/com_trace_sink_config.hpp>
#include <nexigen/tracing/span_frame.hpp>
#include <nexigen/tracing/span_record.hpp>

namespace com = nexigen::com;
namespace tracing = nexigen::tracing;

namespace {

static_assert(tracing::concepts::TraceSink<tracing::ComTraceSink>);
static_assert(com::concepts::Message<tracing::SpanFrame>);

template <typename T>
concept HasFromJson = requires(const nlohmann::json& json, T& value) { from_json(json, value); };
static_assert(!HasFromJson<tracing::ComTraceSink>, "live sink: deliberately no from_json");

// No public notifier surface: wake-ups stay internal to the sink.
template <typename T>
concept HasNotifier = requires(T& sink) { sink.notifier(); };
template <typename T>
concept HasNotify = requires(T& sink) { sink.notify(); };
static_assert(!HasNotifier<tracing::ComTraceSink>);
static_assert(!HasNotify<tracing::ComTraceSink>);

tracing::SpanRecord make_record(std::uint64_t index, const char* file = "/src/camera/isp.cpp",
                                const char* function = "CaptureFrame") {
    tracing::SpanRecord record{};
    record.trace_id = tracing::TraceId{0xAAAA0000ULL + index};
    record.span_id = tracing::SpanId{0xBBBB0000ULL + index};
    record.parent_span_id = tracing::SpanId{0xCCCC0000ULL + index};
    record.kind = tracing::SpanKind::Server;
    record.status = tracing::SpanStatus::Ok;
    record.flags = tracing::SpanRecord::flag_ended_explicit;
    record.thread_id = static_cast<std::uint32_t>(100U + index);
    record.start = chrono::Timestamp{1'000'000U + index};
    record.end = chrono::Timestamp{1'000'500U + index};
    record.file_name = file;
    record.function_name = function;
    record.line = static_cast<std::uint32_t>(10U + index);
    record.column = static_cast<std::uint32_t>(2U + index);
    std::snprintf(record.name, sizeof(record.name), "span_%llu",
                  static_cast<unsigned long long>(index));
    if (record.attributes[0].store("frame", static_cast<int>(index))) {
        record.attribute_count = 1U;
    }
    return record;
}

std::string read_com_trace_sink_source(const char* relative) {
    std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    if (!std::filesystem::exists(root / "include/nexigen/tracing/com_trace_sink.hpp")) {
        root = std::filesystem::current_path();
        while (root.has_parent_path() &&
               !std::filesystem::exists(root / "include/nexigen/tracing/com_trace_sink.hpp")) {
            root = root.parent_path();
        }
    }
    std::ifstream input(root / relative, std::ios::binary);
    return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

std::uint32_t receive_frames(com::Subscriber<tracing::SpanFrame, com::TransportHeader>& subscriber,
                             tracing::SpanFrame* out, std::uint32_t capacity) {
    std::uint32_t received = 0U;
    for (int attempt = 0; attempt < 1000 && received < capacity; ++attempt) {
        bool drained = false;
        for (;;) {
            auto got = subscriber.receive();
            NX_CHECK(got.has_value());
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            if (received < capacity) {
                out[received] = (*got)->payload();
            }
            ++received;
            drained = true;
        }
        if (!drained) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    return received;
}

/// Receive one sample and capture both the frame payload and the transport
/// header, so tests can assert sequence/accounting invariants across both.
bool receive_frame_with_header(
    com::Subscriber<tracing::SpanFrame, com::TransportHeader>& subscriber,
    tracing::SpanFrame& frame, com::TransportHeader& header) {
    for (int attempt = 0; attempt < 1000; ++attempt) {
        auto got = subscriber.receive();
        NX_CHECK(got.has_value());
        if (!got.has_value()) {
            return false;
        }
        if (got->has_value()) {
            frame = (*got)->payload();
            header = (*got)->user_header();
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

void test_concept_and_diagnostics() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("TEST");
    config.service_name = "Nexigen/Test/TraceSinkDiag";
    tracing::ComTraceSink sink{config, &*node};

    NX_CHECK(tracing::to_string(sink) == sink.to_string());
    NX_CHECK(std::format("{}", sink) == sink.to_string());
    // @scenario tracing/com-trace-sink#Sink diagnostics round-trip and format
    NX_CHECK(sink.to_string().find(config.service_name) != std::string::npos);
    NX_CHECK(sink.to_string().find("TEST") != std::string::npos);
    NX_CHECK(sink.to_string().find("published=0") != std::string::npos);
    NX_CHECK(sink.to_string().find("dropped=0") != std::string::npos);
    NX_CHECK(sink.to_string().find("hash_hits=0") != std::string::npos);
    NX_CHECK(sink.to_string().find("hash_misses=0") != std::string::npos);
    NX_CHECK(!sink.started());

    const nlohmann::json json = sink;
    NX_CHECK(json["service_name"] == config.service_name);
    NX_CHECK(json["app_id"] == "TEST");
    NX_CHECK(json["started"] == false);
    NX_CHECK(json.contains("published"));
    NX_CHECK(json.contains("dropped"));
    NX_CHECK(json.contains("hash_hits"));
    NX_CHECK(json.contains("hash_misses"));
    NX_CHECK(json["published"] == 0U);
    NX_CHECK(json["dropped"] == 0U);
    NX_CHECK(json["hash_hits"] == 0U);
    NX_CHECK(json["hash_misses"] == 0U);

    // Not started: on_event reports NotInitialized and never touches transport.
    const auto record = make_record(0U);
    NX_CHECK(!sink.on_event(record).has_value());
    NX_CHECK(sink.flush().has_value());

    // Invalid configuration fails validation before construction; runtime
    // startup failures remain visible for an absent or reserved service name.
    {
        tracing::TraceSinkDraft bad = config;
        bad.service_name.clear();
        const auto bad_config = bad.build();
        NX_CHECK(!bad_config.has_value() && bad_config.error() == core::ErrorCode::InvalidArgument);

        bad.service_name.assign(507U, 'a'); // far beyond the 250-byte allowance
        const auto too_long_config = bad.build();
        NX_CHECK(!too_long_config.has_value() &&
                 too_long_config.error() == core::ErrorCode::InvalidArgument);

        tracing::ComTraceSink null_node_sink{config, nullptr};
        const auto null_start = null_node_sink.start();
        NX_CHECK(!null_start.has_value() && null_start.error() == core::ErrorCode::SystemError);

        tracing::TraceSinkDraft internal_prefix = config;
        internal_prefix.service_name = "iox2://reserved";
        tracing::ComTraceSink prefix_sink{internal_prefix, &*node};
        const auto prefix_start = prefix_sink.start();
        NX_CHECK(!prefix_start.has_value() && prefix_start.error() == core::ErrorCode::SystemError);
        NX_CHECK(!prefix_sink.started());

        // 251-byte service name exceeds the config's 250-byte allowance so the
        // companion "<service>Event" still fits the transport's 255-byte cap.
        tracing::TraceSinkDraft companion = config;
        companion.service_name.assign(251U, 'a');
        const auto companion_config = companion.build();
        NX_CHECK(!companion_config.has_value());
        if (!companion_config.has_value()) {
            NX_CHECK(companion_config.error() == core::ErrorCode::InvalidArgument);
        }
    }
}

void test_config_partial_json() {
    tracing::TraceSinkDraft config;
    config.service_name = "Nexigen/Test/PartialConfig";
    config.app_id = nexigen::core::AppId::from_literal("KEEP");
    config.subscriber_max_buffer_depth = 123U;

    // A valid object that omits subscriber_max_buffer_depth updates only the
    // present field; the omitted one keeps its prior value (not the default).
    nlohmann::json partial = nlohmann::json::object();
    partial["service_name"] = "Nexigen/Test/PartialUpdated";
    tracing::from_json(partial, config);
    // @scenario tracing/com-trace-sink#Missing fields keep their prior value
    NX_CHECK(config.service_name == "Nexigen/Test/PartialUpdated");
    NX_CHECK(config.subscriber_max_buffer_depth == 123U);
    NX_CHECK(config.app_id == nexigen::core::AppId::from_literal("KEEP"));

    // A malformed app_id keeps the prior value instead of resetting to empty.
    nlohmann::json malformed = nlohmann::json::object();
    malformed["app_id"] = "bad id!";
    tracing::from_json(malformed, config);
    NX_CHECK(config.app_id == nexigen::core::AppId::from_literal("KEEP"));
    NX_CHECK(config.service_name == "Nexigen/Test/PartialUpdated");
    NX_CHECK(config.subscriber_max_buffer_depth == 123U);
}

void test_validated_config() {
    // @scenario tracing/config-api#Sink validation is preserved
    tracing::TraceSinkDraft raw{};
    raw.service_name = "Nexigen/Test/TraceSinkValidated";
    raw.app_id = nexigen::core::AppId::from_literal("TRCE");
    raw.subscriber_max_buffer_depth = 77U;
    const auto validated = tracing::make_validated_com_trace_sink_config(raw);
    NX_CHECK(validated.has_value());
    if (validated) {
        NX_CHECK(validated->service_name() == raw.service_name);
        NX_CHECK(validated->app_id() == raw.app_id);
        NX_CHECK(validated->subscriber_max_buffer_depth() == 77U);
        NX_CHECK(validated->to_string() == raw.to_string());
        NX_CHECK(tracing::to_string(*validated) == raw.to_string());
        NX_CHECK(std::format("{}", *validated) == raw.to_string());
    }
    static_assert(!std::is_default_constructible_v<tracing::ValidatedComTraceSinkConfig>);

    std::string_view field{};
    auto reject = [&field](tracing::TraceSinkDraft bad) mutable {
        field = {};
        const auto result = tracing::make_validated_com_trace_sink_config(bad, &field);
        NX_CHECK(!result.has_value());
        NX_CHECK(result.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(!bad.validate().has_value());
        return field;
    };
    auto bad = raw;
    bad.service_name.clear();
    NX_CHECK(reject(bad) == "service_name");
    bad = raw;
    bad.service_name.assign(251U, 'a');
    NX_CHECK(reject(bad) == "service_name");
    bad = raw;
    bad.app_id = nexigen::core::AppId{};
    NX_CHECK(reject(bad) == "app_id");
    bad = raw;
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-1", 1) == 0);
    bad.service_name = "Nexigen/custom/Tracing";
    NX_CHECK(reject(bad) == "service_name");
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);

    tracing::TraceSinkDraft source = raw;
    const auto kept = tracing::make_validated_com_trace_sink_config(source);
    NX_CHECK(kept.has_value());
    source.service_name = "Nexigen/Test/Mutated";
    source.subscriber_max_buffer_depth = 1U;
    if (kept) {
        tracing::ValidatedComTraceSinkConfig copied{*kept};
        NX_CHECK(copied.service_name() == raw.service_name);
        NX_CHECK(copied.subscriber_max_buffer_depth() == 77U);
    }

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value() || !validated.has_value()) {
        return;
    }
    // @scenario tracing/config-api#COM trace sink accepts validated config
    tracing::ComTraceSink sink{*validated, &*node};
    NX_CHECK(sink.config().service_name() == raw.service_name);
    NX_CHECK(sink.config().app_id() == raw.app_id);
    NX_CHECK(sink.config().subscriber_max_buffer_depth() == 77U);
    NX_CHECK(sink.start().has_value());
    NX_CHECK(sink.started());
    sink.stop();
}

void test_publish_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("LIDR");
    config.service_name = "Nexigen/Test/TraceSinkRoundTrip";
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(*node, *name, 8U, 8U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    tracing::SpanRecord record = make_record(3U);
    const std::string_view long_text = "0123456789abcdefghijklmnopqrstuvwxyz";
    NX_CHECK(record.attributes[1].store("blob", long_text));
    NX_CHECK(!record.attributes[1].text_inline); // zero-copy view arm
    record.attribute_count = 2U;
    NX_CHECK(sink.on_event(record).has_value());

    tracing::SpanFrame frame{};
    com::TransportHeader header{};
    NX_CHECK(receive_frame_with_header(*subscriber, frame, header));

    // @scenario tracing/com-trace-sink#Header and frame sequences agree
    NX_CHECK(header.sequence == frame.sequence);
    NX_CHECK(header.app_id_text() == "LIDR");
    // @scenario tracing/com-trace-sink#Span round-trips end to end
    NX_CHECK(frame.trace_id == record.trace_id);
    NX_CHECK(frame.span_id == record.span_id);
    NX_CHECK(frame.parent_span_id == record.parent_span_id);
    NX_CHECK(frame.kind == record.kind);
    NX_CHECK(frame.status == record.status);
    NX_CHECK(frame.flags == record.flags);
    NX_CHECK(frame.thread_id == record.thread_id);
    NX_CHECK(frame.start_ns == record.start.nanoseconds());
    NX_CHECK(frame.end_ns == record.end.nanoseconds());
    // @scenario tracing/com-trace-sink#Payload has no address-dependent fields
    NX_CHECK(frame.file_hash == tracing::detail::fnv1a_64(record.file_name));
    NX_CHECK(frame.function_hash == tracing::detail::fnv1a_64(record.function_name));
    NX_CHECK(frame.line == record.line);
    NX_CHECK(frame.column == record.column);
    NX_CHECK(frame.name_view() == record.name_view());
    NX_CHECK(frame.attribute_count == 2U);
    NX_CHECK(frame.attributes[0].type == tracing::SpanAttributeType::Int64);
    NX_CHECK(frame.attributes[0].value.i64 == 3);
    // The zero-copy string pointer cannot cross the process boundary: the
    // wire attribute is the inline (clipped) arm with no address.
    // @scenario tracing/com-trace-sink#Zero-copy string attributes are clipped on the wire
    NX_CHECK(frame.attributes[1].type == tracing::SpanAttributeType::String);
    NX_CHECK(frame.attributes[1].text_inline);
    NX_CHECK(frame.attributes[1].text_view() ==
             long_text.substr(0U, tracing::attribute_inline_text_capacity));
    NX_CHECK(frame.app_id_text() == "LIDR");
    NX_CHECK(frame.pid == sink.pid());
    NX_CHECK(frame.sequence == 0U);
    NX_CHECK(frame.publish_ts_ns != 0U);
    NX_CHECK(frame.version == tracing::SpanFrame::format_version);
    NX_CHECK(std::all_of(frame.reserved, frame.reserved + sizeof frame.reserved,
                         [](std::uint8_t byte) { return byte == 0U; }));

    NX_CHECK(sink.flush().has_value());
    NX_CHECK(sink.published() == 1U);
    NX_CHECK(sink.dropped() == 0U);
    sink.stop();
    NX_CHECK(!sink.started());
    const auto after_stop = sink.on_event(record);
    NX_CHECK(!after_stop.has_value());
    if (!after_stop.has_value()) {
        NX_CHECK(after_stop.error() == nexigen::core::ErrorCode::NotInitialized);
    }
}

void test_memo_cache() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("MEMO");
    config.service_name = "Nexigen/Test/TraceSinkMemo";
    config.subscriber_max_buffer_depth = 256U;
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    // No subscriber needed for the counter semantics: sends succeed into an
    // empty service and the frames are discarded.
    const tracing::SpanRecord record = make_record(1U);
    NX_CHECK(sink.on_event(record).has_value());
    NX_CHECK(sink.hash_misses() == 2U); // file + function
    NX_CHECK(sink.hash_hits() == 0U);
    NX_CHECK(sink.on_event(record).has_value());
    // @scenario tracing/com-trace-sink#Repeated locations are hashed once
    NX_CHECK(sink.hash_hits() == 2U);
    NX_CHECK(sink.hash_misses() == 2U);

    // More distinct locations than the cache holds: every frame still carries
    // the hash of its own text. A live subscriber lets us inspect each frame.
    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(*node, *name, 256U, 256U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    constexpr std::size_t distinct = tracing::ComTraceSink::hash_cache_capacity + 6U;
    static char paths[distinct][32]{};
    for (std::size_t i = 0; i < distinct; ++i) {
        std::snprintf(paths[i], sizeof(paths[i]), "/src/file_%02zu.cpp", i);
        NX_CHECK(sink.on_event(make_record(i, paths[i], "run")).has_value());
    }
    tracing::SpanFrame frames[distinct]{};
    NX_CHECK(receive_frames(*subscriber, frames, static_cast<std::uint32_t>(distinct)) == distinct);
    // @scenario tracing/com-trace-sink#Cache capacity does not affect correctness
    for (std::size_t i = 0; i < distinct; ++i) {
        NX_CHECK(frames[i].file_hash == tracing::detail::fnv1a_64(paths[i]));
        NX_CHECK(frames[i].function_hash == tracing::detail::fnv1a_64("run"));
    }

    // Null locations hash to zero without entering the cache.
    const std::uint64_t misses_before = sink.hash_misses();
    tracing::SpanRecord null_location = make_record(99U, nullptr, nullptr);
    NX_CHECK(sink.on_event(null_location).has_value());
    NX_CHECK(sink.hash_misses() == misses_before);
    tracing::SpanFrame null_frame{};
    NX_CHECK(receive_frames(*subscriber, &null_frame, 1U) == 1U);
    // @scenario tracing/com-trace-sink#Missing source location is well-defined
    NX_CHECK(null_frame.file_hash == 0U);
    NX_CHECK(null_frame.function_hash == 0U);
    sink.stop();
}

void test_overflow_and_gap() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("OVFL");
    config.service_name = "Nexigen/Test/TraceSinkOverflow";
    config.subscriber_max_buffer_depth = 1U;
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(*node, *name, 1U, 1U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    NX_CHECK(sink.on_event(make_record(0U)).has_value()); // seq 0, queued
    // @scenario tracing/com-trace-sink#Saturated transport drops without blocking
    NX_CHECK(sink.on_event(make_record(1U)).has_value()); // seq 1, queue full -> dropped
    NX_CHECK(sink.dropped() >= 1U);

    tracing::SpanFrame first{};
    NX_CHECK(receive_frames(*subscriber, &first, 1U) == 1U);
    NX_CHECK(first.sequence == 0U);

    NX_CHECK(sink.on_event(make_record(2U)).has_value()); // seq 2, delivered
    tracing::SpanFrame third{};
    NX_CHECK(receive_frames(*subscriber, &third, 1U) == 1U);
    // @scenario tracing/com-trace-sink#A dropped frame leaves a gap
    NX_CHECK(third.sequence == 2U); // the dropped 1 is an observable gap
    // @scenario tracing/com-trace-sink#Publish and drop counters are disjoint
    NX_CHECK(sink.published() + sink.dropped() == 3U); // counters are disjoint
    const std::string diagnostic = sink.to_string();
    // @scenario tracing/com-trace-sink#Dropped frames are visible in diagnostics
    NX_CHECK(diagnostic.find(config.service_name) != std::string::npos);
    NX_CHECK(diagnostic.find("app=OVFL") != std::string::npos);
    NX_CHECK(diagnostic.find("published=") != std::string::npos);
    NX_CHECK(diagnostic.find("dropped=0") == std::string::npos);
    NX_CHECK(sink.flush().has_value());
    sink.stop();
}

void test_burst_and_sequences() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("BRST");
    config.service_name = "Nexigen/Test/TraceSinkBurst";
    config.subscriber_max_buffer_depth = 16U;
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(*node, *name, 16U, 16U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    constexpr std::uint32_t count = 8U;
    for (std::uint32_t i = 0; i < count; ++i) {
        NX_CHECK(sink.on_event(make_record(i)).has_value());
    }
    tracing::SpanFrame frames[count]{};
    NX_CHECK(receive_frames(*subscriber, frames, count) == count);
    // @scenario tracing/com-trace-sink#Consecutive publications increment the sequence
    for (std::uint32_t i = 0; i < count; ++i) {
        NX_CHECK(frames[i].sequence == i);
    }
    NX_CHECK(sink.dropped() == 0U);
    sink.stop();
}

void test_allocation_free() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("ALOC");
    config.service_name = "Nexigen/Test/TraceSinkAlloc";
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const tracing::SpanRecord record = make_record(7U);
    for (int i = 0; i < 64; ++i) { // warm up lazy transport paths first
        NX_CHECK(sink.on_event(record).has_value());
    }
    const std::size_t before = arena_used();
    for (int i = 0; i < 1000; ++i) {
        NX_CHECK(sink.on_event(record).has_value());
    }
    // @scenario tracing/com-trace-sink#Publication is allocation-free after start
    NX_CHECK(arena_used() == before);
    sink.stop();
}

#if defined(__x86_64__)
struct LatencyStats {
    double median_ns{0.0};
    double p99_ns{0.0};
    double p999_ns{0.0};
    double max_ns{0.0};
};

LatencyStats stats_of(const std::uint64_t* sorted, std::size_t count, double ns_per_tick,
                      double overhead_ns) {
    LatencyStats stats{};
    const auto at = [&](std::size_t index) {
        return static_cast<double>(sorted[index]) * ns_per_tick - overhead_ns;
    };
    stats.median_ns = at(count / 2U);
    stats.p99_ns = at((count * 99U) / 100U);
    stats.p999_ns = at((count * 999U) / 1000U);
    stats.max_ns = at(count - 1U);
    return stats;
}

void test_latency() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("LAT");
    config.service_name = "Nexigen/Test/TraceSinkLatency";
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    // Pin the worker (this thread is the sink caller) to the first allowed
    // core; restore afterwards.
    cpu_set_t original{};
    bool pinned = false;
    if (::pthread_getaffinity_np(::pthread_self(), sizeof(original), &original) == 0) {
        for (std::size_t core = 0; core < static_cast<std::size_t>(CPU_SETSIZE); ++core) {
            if (CPU_ISSET(core, &original)) {
                cpu_set_t mine{};
                CPU_SET(core, &mine);
                pinned = ::pthread_setaffinity_np(::pthread_self(), sizeof(mine), &mine) == 0;
                break;
            }
        }
    }

    const tracing::SpanRecord record = make_record(1U);
    for (int i = 0; i < 2000; ++i) {
        NX_CHECK(sink.on_event(record).has_value());
    }

    const std::uint64_t t0 = __rdtsc();
    const auto m0 = chrono::Timestamp::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const auto m1 = chrono::Timestamp::now();
    const std::uint64_t t1 = __rdtsc();
    NX_CHECK(m0.has_value() && m1.has_value());
    const double ns_per_tick =
        static_cast<double>(m1->nanoseconds() - m0->nanoseconds()) / static_cast<double>(t1 - t0);

    constexpr std::size_t n = 10'000U;
    constexpr std::size_t kMid = n / 2U;
    static std::uint64_t raw[n]{};
    static std::uint64_t overhead[n]{};
    // In the strict (Release, no-sanitizer) config run up to 3 windows and
    // gate the best median: a window degraded by external load (frequency
    // transitions, noisy neighbors — design risk R2) must not mask the
    // machine's demonstrated capability. Same rule as the logging/com/tracing
    // latency suites. Non-strict configs run one pass and only report numbers.
#if defined(NEXIGEN_TRACING_STRICT_LATENCY) && !defined(NX_SANITIZER_BUILD)
    constexpr int passes = 3;
#else
    constexpr int passes = 1;
#endif
    LatencyStats best{};
    double overhead_ns = 0.0;
    for (int pass = 0; pass < passes; ++pass) {
        for (std::size_t i = 0; i < n; ++i) {
            const std::uint64_t r0 = __rdtsc();
            NX_CHECK(sink.on_event(record).has_value());
            const std::uint64_t r1 = __rdtsc();
            raw[i] = r1 - r0;
        }
        for (std::size_t i = 0; i < n; ++i) {
            const std::uint64_t r0 = __rdtsc();
            const std::uint64_t r1 = __rdtsc();
            overhead[i] = r1 - r0;
        }
        std::sort(raw, raw + n);
        std::sort(overhead, overhead + n);
        overhead_ns = static_cast<double>(overhead[kMid]) * ns_per_tick;
        const LatencyStats stats = stats_of(raw, n, ns_per_tick, overhead_ns);
        if (pass == 0 || stats.median_ns < best.median_ns) {
            best = stats;
        }
    }
    std::printf("latency: best-of-%d on_event median %.1f ns  p99 %.1f ns  p99.9 %.1f ns  "
                "max %.1f ns (gate 400, overhead %.2f ns, ns/tick %.4f)\n",
                passes, best.median_ns, best.p99_ns, best.p999_ns, best.max_ns, overhead_ns,
                ns_per_tick);

#if defined(NEXIGEN_TRACING_STRICT_LATENCY) && !defined(NX_SANITIZER_BUILD)
    // @scenario tracing/com-trace-sink#Strict configuration enforces the gate
    NX_CHECK(best.median_ns <= 400.0);
#else
    // @scenario tracing/com-trace-sink#Non-strict configuration measures without failing
    NX_CHECK(std::isfinite(best.median_ns));
#endif

    if (pinned) {
        static_cast<void>(::pthread_setaffinity_np(::pthread_self(), sizeof(original), &original));
    }
    sink.stop();
}
#else
void test_latency() {
    auto node = com::Node::create();
    if (!node.has_value()) {
        NX_CHECK(false);
        return;
    }
    tracing::TraceSinkDraft config;
    config.service_name = "Nexigen/Test/TraceSinkLatency";
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());
    for (int i = 0; i < 1000; ++i) {
        NX_CHECK(sink.on_event(make_record(1U)).has_value());
    }
    std::printf("latency: accounting-only run (non-x86)\n");
    sink.stop();
}
#endif

void test_notification() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    tracing::TraceSinkDraft config;
    config.service_name = "Nexigen/Test/TraceNotify";
    config.app_id = nexigen::core::AppId::from_literal("TEST");
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto event_name = com::ServiceName::create("Nexigen/Test/TraceNotifyEvent");
    NX_CHECK(event_name.has_value());
    if (!event_name.has_value()) {
        return;
    }
    auto listener = com::EventListener::create(*node, *event_name);
    NX_CHECK(listener.has_value());
    if (!listener.has_value()) {
        return;
    }

    NX_CHECK(sink.on_event(make_record(1U)).has_value());
    std::uint64_t activations = 0;
    for (int attempt = 0; attempt < 100 && activations == 0; ++attempt) {
        const auto drained = listener->try_wait([&activations](com::EventId) { ++activations; });
        NX_CHECK(drained.has_value());
        if (activations == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    // @scenario tracing/com-trace-sink#Collector wakes on a span
    NX_CHECK(activations > 0U);
    sink.stop();
}

void test_idle_no_notifications() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    tracing::TraceSinkDraft config;
    config.service_name =
        "Nexigen/Test/TraceIdle" + std::to_string(static_cast<unsigned long>(::getpid()));
    config.app_id = nexigen::core::AppId::from_literal("TEST");
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto event_name = com::ServiceName::create((config.service_name + "Event").c_str());
    NX_CHECK(event_name.has_value());
    if (!event_name.has_value()) {
        sink.stop();
        return;
    }
    auto listener = com::EventListener::create(*node, *event_name);
    NX_CHECK(listener.has_value());
    if (!listener.has_value()) {
        sink.stop();
        return;
    }

    std::uint64_t activations = 0;
    for (int attempt = 0; attempt < 20; ++attempt) {
        const auto drained = listener->try_wait([&activations](com::EventId) { ++activations; });
        NX_CHECK(drained.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    // @scenario tracing/com-trace-sink#Idle sink produces no notifications
    NX_CHECK(activations == 0U);
    sink.stop();
}

void test_trace_sink_spec_closure() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    tracing::TraceSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("CN_LOOP_1");
    config.service_name = "Nexigen/Test/TraceSinkClosure";
    config.subscriber_max_buffer_depth = 16U;
    tracing::ComTraceSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());
    if (!sink.started()) {
        return;
    }

    {
        const auto name = com::ServiceName::create(config.service_name.c_str());
        NX_CHECK(name.has_value());
        auto subscriber = com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(
            *node, *name, 16U, 16U);
        NX_CHECK(subscriber.has_value());
        if (!subscriber.has_value()) {
            sink.stop();
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        const tracing::SpanRecord first = make_record(0U);
        const tracing::SpanRecord second =
            make_record(1U, "/src/camera/other.cpp", "OtherFunction");
        NX_CHECK(sink.on_event(first).has_value());
        NX_CHECK(sink.on_event(second).has_value());
        NX_CHECK(sink.flush().has_value());
        tracing::SpanFrame frames[2]{};
        NX_CHECK(receive_frames(*subscriber, frames, 2U) == 2U);
        // @scenario tracing/com-trace-sink#Flush does not discard accepted spans
        NX_CHECK(frames[0].sequence == 0U && frames[1].sequence == 1U);
        // @scenario tracing/com-trace-sink#Publisher identity travels with the span
        NX_CHECK(frames[0].app_id_text() == "CN_LOOP_1");
        NX_CHECK(frames[0].pid == sink.pid());
        NX_CHECK(frames[0].pid == static_cast<std::uint32_t>(::getpid()));
        NX_CHECK(frames[0].publish_ts_ns != 0U);
        // @scenario tracing/com-trace-sink#Reserved tail is cleared on mapping
        NX_CHECK(std::all_of(frames[0].reserved, frames[0].reserved + sizeof frames[0].reserved,
                             [](std::uint8_t byte) { return byte == 0U; }));
        NX_CHECK(std::all_of(frames[1].reserved, frames[1].reserved + sizeof frames[1].reserved,
                             [](std::uint8_t byte) { return byte == 0U; }));
        // @scenario tracing/com-trace-sink#Different text produces different hashes
        NX_CHECK(frames[0].function_hash != frames[1].function_hash);
        NX_CHECK(frames[0].function_hash == tracing::detail::fnv1a_64(first.function_name));
        NX_CHECK(frames[0].function_hash != reinterpret_cast<std::uintptr_t>(first.function_name));
        NX_CHECK(frames[1].function_hash != reinterpret_cast<std::uintptr_t>(second.function_name));

        using Provider = tracing::TracerProvider<64, 4>;
        tracing::TraceProviderDraft provider_draft{};
        const auto validated_provider = provider_draft.build();
        NX_CHECK(validated_provider.has_value());
        if (validated_provider.has_value()) {
            alignas(Provider) static std::byte storage[sizeof(Provider)];
            auto* provider = new (static_cast<void*>(storage)) Provider(*validated_provider, sink);
            NX_CHECK(provider->initialize().has_value());
            const auto tracer = provider->get_tracer("long-name");
            NX_CHECK(tracer.has_value());
            const std::string long_name(80U, 'L');
            if (tracer.has_value()) {
                {
                    auto span = (*tracer)->start_span(long_name, tracing::SpanKind::Internal);
                    NX_CHECK(span.active());
                }
                NX_CHECK(provider->flush().has_value());
            }
            tracing::SpanFrame long_frame{};
            com::TransportHeader long_header{};
            NX_CHECK(receive_frame_with_header(*subscriber, long_frame, long_header));
            // @scenario tracing/com-trace-sink#Long span names are truncated, not overflowed
            NX_CHECK(long_frame.name_view().size() == tracing::SpanFrame::name_capacity);
            NX_CHECK(long_frame.name_view() ==
                     std::string_view(long_name).substr(0U, tracing::SpanFrame::name_capacity));
            NX_CHECK(long_frame.name[tracing::SpanFrame::name_capacity] == '\0');
            std::destroy_at(provider);
        }
    }

    sink.stop();
    NX_CHECK(!sink.started());
    const auto post_stop = sink.on_event(make_record(2U));
    // @scenario tracing/com-trace-sink#Stop releases the companion service
    NX_CHECK(!post_stop.has_value());
    if (!post_stop.has_value()) {
        NX_CHECK(post_stop.error() == nexigen::core::ErrorCode::NotInitialized);
    }
    bool service_present = true;
    for (int attempt = 0; attempt < 100 && service_present; ++attempt) {
        std::uint64_t max_subscribers = 0U;
        std::uint64_t max_publishers = 0U;
        std::uint64_t max_nodes = 0U;
        std::uint64_t buffer_depth = 0U;
        std::uint64_t history = 0U;
        bool safe_overflow = false;
        service_present = com::query_pub_sub_service_shape(
            *node, config.service_name.c_str(), &max_subscribers, &max_publishers, &max_nodes,
            &buffer_depth, &history, &safe_overflow);
        if (service_present) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    NX_CHECK(!service_present);
    const std::string header =
        read_com_trace_sink_source("include/nexigen/tracing/com_trace_sink.hpp");
    NX_CHECK(header.find("notifier_.reset();") != std::string::npos);
    NX_CHECK(header.find("publisher_.reset();") != std::string::npos);
}

void test_trace_sink_notification_failure_contract() {
    const std::string header =
        read_com_trace_sink_source("include/nexigen/tracing/com_trace_sink.hpp");
    const auto on_event = header.find("core::Status on_event(const SpanRecord& record)");
    const auto flush =
        header.find("core::Status flush()", on_event == std::string::npos ? 0U : on_event);
    NX_CHECK(on_event != std::string::npos);
    NX_CHECK(flush != std::string::npos && flush > on_event);
    if (on_event == std::string::npos || flush == std::string::npos || flush <= on_event) {
        return;
    }
    const std::string body = header.substr(on_event, flush - on_event);
    // @scenario tracing/com-trace-sink#Notification failure is non-fatal
    NX_CHECK(body.find("static_cast<void>(notifier_->notify());") != std::string::npos);
    NX_CHECK(body.find("if (notifier_->notify()") == std::string::npos);
    NX_CHECK(body.find("if (!notifier_->notify()") == std::string::npos);
    NX_CHECK(body.find("auto notify_status") == std::string::npos);
    NX_CHECK(body.find("++published_;") != std::string::npos);
}

void test_sink() {
    test_concept_and_diagnostics();
    test_config_partial_json();
    test_validated_config();
    test_notification();
    test_idle_no_notifications();
    test_publish_roundtrip();
    test_memo_cache();
    test_overflow_and_gap();
    test_burst_and_sequences();
    test_allocation_free();
    test_latency();
    test_trace_sink_spec_closure();
    test_trace_sink_notification_failure_contract();
}

} // namespace

int main() {
    run_suite("trace_sink", test_sink);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
