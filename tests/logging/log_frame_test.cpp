// nexigen::logging — the cold-path JSON pair for the zero-copy LogFrame
// (src/logging/log_frame.cpp; change close-hygiene, task 2.1).
//
// The frame is published as raw shared memory, so JSON is only ever a
// diagnostic/hand-off format. The pair is exercised here for the three things
// the file promises: a full round-trip, bounded field widths, and hostile input
// leaving the target unchanged instead of throwing or aborting.

#include "logging_test_support.hpp"

#include <cstring>

#include <nexigen/logging/log_frame.hpp>

namespace {

using nexigen::core::LogLevel;
using nexigen::logging::LogFrame;

LogFrame make_frame() {
    LogFrame frame{};
    frame.timestamp_ns = 1'784'850'120'321'841'133ULL;
    std::memcpy(frame.app_id, "hil-telemetry", 13U);
    frame.context_id = 7U;
    frame.thread_id = 1'772'393U;
    frame.pid = 42'424U;
    frame.dropped_counter = 3U;
    std::memcpy(frame.payload, "axis saturated", 14U);
    frame.payload_size = 14U;
    frame.log_level = LogLevel::Warning;
    return frame;
}

// Field-by-field comparison: the frame is padded (256 bytes of storage), so
// memcmp on the whole object would read unspecified padding bytes.
bool same_frame(const LogFrame& lhs, const LogFrame& rhs) {
    const bool payload_equal = std::memcmp(lhs.payload, rhs.payload, sizeof(lhs.payload)) == 0;
    const bool app_equal = std::memcmp(lhs.app_id, rhs.app_id, sizeof(lhs.app_id)) == 0;
    return lhs.timestamp_ns == rhs.timestamp_ns && app_equal && lhs.context_id == rhs.context_id &&
           lhs.thread_id == rhs.thread_id && lhs.pid == rhs.pid &&
           lhs.dropped_counter == rhs.dropped_counter && lhs.payload_size == rhs.payload_size &&
           lhs.version == rhs.version && lhs.log_level == rhs.log_level && payload_equal;
}

void test_frame_json_round_trip() {
    const LogFrame source = make_frame();
    const nlohmann::json document = source;

    // The writer carries every documented field and the level name (mandate 10).
    NX_CHECK(document.is_object());
    NX_CHECK(document["timestamp_ns"] == 1'784'850'120'321'841'133ULL);
    NX_CHECK(document["app_id"] == "hil-telemetry");
    NX_CHECK(document["context_id"] == 7U);
    NX_CHECK(document["thread_id"] == 1'772'393U);
    NX_CHECK(document["pid"] == 42'424U);
    NX_CHECK(document["dropped_counter"] == 3U);
    NX_CHECK(document["payload_size"] == 14U);
    NX_CHECK(document["log_level"] == "warning");
    NX_CHECK(document["payload"] == "axis saturated");
    // `version` is pinned by the layout, not carried over the wire.
    NX_CHECK(!document.contains("version"));

    LogFrame restored{};
    from_json(document, restored);
    // @scenario quality/code-structure#Existing tests pass unchanged
    NX_CHECK(same_frame(source, restored));
    NX_CHECK(restored.payload_text() == "axis saturated");
    NX_CHECK(restored.app_id_text() == "hil-telemetry");

    // A second round-trip is stable (no field drifts, no level reset).
    nlohmann::json again = restored;
    LogFrame third{};
    from_json(again, third);
    NX_CHECK(same_frame(restored, third));

    std::printf("log_frame_json: round-trip carries every field and the level name\n");
}

void test_frame_field_edges() {
    // Widest representable timestamp: unsigned JSON must reach uint64 intact.
    const LogFrame widest = [] {
        LogFrame frame{};
        frame.timestamp_ns = std::numeric_limits<std::uint64_t>::max();
        return frame;
    }();
    LogFrame restored{};
    from_json(nlohmann::json(widest), restored);
    NX_CHECK(restored.timestamp_ns == std::numeric_limits<std::uint64_t>::max());

    // A full-width app_id has no NUL terminator; the view stays 16 bytes.
    LogFrame full{};
    std::memcpy(full.app_id, "0123456789abcdef", 16U);
    NX_CHECK(full.app_id_text().size() == 16U);
    NX_CHECK(full.app_id_text() == "0123456789abcdef");
    NX_CHECK(nlohmann::json(full)["app_id"] == "0123456789abcdef");

    // payload_text is bounded by payload_size and clamped to the buffer even if
    // a corrupt/hostile frame claims more bytes than the array holds.
    LogFrame bounded{};
    std::memcpy(bounded.payload, "abcdefgh", 8U);
    bounded.payload_size = 3U;
    NX_CHECK(bounded.payload_text() == "abc");
    bounded.payload_size = 0U;
    NX_CHECK(bounded.payload_text().empty());
    bounded.payload_size = static_cast<std::uint16_t>(sizeof(bounded.payload) + 100U);
    NX_CHECK(bounded.payload_text().size() == sizeof(bounded.payload));

    // Writer side honours the same bounds.
    NX_CHECK(nlohmann::json(bounded)["payload"].get<std::string>().size() ==
             sizeof(bounded.payload));

    std::printf("log_frame_edges: full-width app_id, bounded payload and uint64 timestamp\n");
}

void test_frame_rejects_hostile_input() {
    const LogFrame baseline = make_frame();

    // Non-objects are rejected wholesale: the target keeps its previous value.
    for (const nlohmann::json& hostile : {nlohmann::json(nullptr), nlohmann::json::array({1, 2, 3}),
                                          nlohmann::json("not-a-frame"), nlohmann::json(5)}) {
        LogFrame target = baseline;
        from_json(hostile, target);
        NX_CHECK(same_frame(baseline, target));
    }

    // Wrongly typed fields are skipped individually; sibling fields still land.
    const nlohmann::json mixed = {{"timestamp_ns", "123"},
                                  {"app_id", 42},
                                  {"context_id", -1},
                                  {"thread_id", true},
                                  {"pid", nlohmann::json::array()},
                                  {"dropped_counter", 1.5},
                                  {"payload_size", "big"},
                                  {"log_level", 9},
                                  {"payload", nlohmann::json::object()}};
    LogFrame target{};
    from_json(mixed, target);
    NX_CHECK(target.timestamp_ns == 0U);
    NX_CHECK(target.app_id_text().empty());
    NX_CHECK(target.context_id == 0U);
    NX_CHECK(target.thread_id == 0U);
    NX_CHECK(target.pid == 0U);
    NX_CHECK(target.dropped_counter == 0U);
    NX_CHECK(target.payload_size == 0U);
    NX_CHECK(target.log_level == LogLevel::Info);
    NX_CHECK(target.payload_text().empty());

    // One accepted field beside rejected ones still lands.
    LogFrame partial{};
    from_json(nlohmann::json{{"pid", 5U}, {"context_id", "nope"}}, partial);
    NX_CHECK(partial.pid == 5U);
    NX_CHECK(partial.context_id == 0U);

    // Out-of-range numbers are rejected without aborting under JSON_NOEXCEPTION.
    const nlohmann::json overflow = {{"context_id", std::uint64_t{1} << 40U},
                                     {"payload_size", std::uint64_t{1} << 40U}};
    LogFrame small{};
    from_json(overflow, small);
    NX_CHECK(small.context_id == 0U);
    NX_CHECK(small.payload_size == 0U);

    // An unknown level name keeps the default instead of inventing one.
    LogFrame unknown{};
    from_json(nlohmann::json{{"log_level", "shout"}}, unknown);
    NX_CHECK(unknown.log_level == LogLevel::Info);
    from_json(nlohmann::json{{"log_level", ""}}, unknown);
    NX_CHECK(unknown.log_level == LogLevel::Info);

    // A known name is accepted for every enumerated level.
    for (const LogLevel level :
         {LogLevel::Verbose, LogLevel::Debug, LogLevel::Info, LogLevel::Warning, LogLevel::Error,
          LogLevel::Fatal, LogLevel::Off}) {
        LogFrame parsed{};
        from_json(nlohmann::json{{"log_level", std::string(nexigen::core::to_string(level))}},
                  parsed);
        NX_CHECK(parsed.log_level == level);
    }

    std::printf("log_frame_hostile: non-objects, mistyped fields and bad levels are rejected\n");
}

void test_frame_truncation() {
    // Over-long strings are truncated to the fixed buffer and zero-filled after
    // the copied prefix (read_fixed_string/read_fixed_bytes contract).
    const nlohmann::json long_fields = {
        {"app_id", "abcdefghijklmnopqrstuvwxyz"},
        {"payload", std::string(300U, 'x')},
        {"payload_size", 300U},
    };
    LogFrame target{};
    from_json(long_fields, target);
    NX_CHECK(target.app_id_text() == "abcdefghijklmnop");
    NX_CHECK(target.app_id[15] == 'p');
    NX_CHECK(target.payload_size == 300U);
    NX_CHECK(target.payload_text().size() == sizeof(target.payload));
    NX_CHECK(target.payload[210] == 'x');
    NX_CHECK(target.payload_text().front() == 'x');

    // A payload shorter than the buffer zero-fills the tail so stale bytes from
    // a previous frame cannot leak into JSON.
    LogFrame stale = make_frame();
    from_json(nlohmann::json{{"payload", "ok"}}, stale);
    NX_CHECK(stale.payload_text().empty()); // payload_size was not in this document
    NX_CHECK(stale.payload[2] == 0U);
    NX_CHECK(stale.payload[210] == 0U);

    std::printf("log_frame_trunc: over-long and short strings stay inside the frame\n");
}

} // namespace

void suite_log_frame_json() {
    run_suite("log_frame_json", test_frame_json_round_trip);
    run_suite("log_frame_edges", test_frame_field_edges);
    run_suite("log_frame_hostile", test_frame_rejects_hostile_input);
    run_suite("log_frame_trunc", test_frame_truncation);
}
