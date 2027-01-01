// Split from tracing_test.cpp: nexigen::tracing sinks.

#include "tracing_test_support.hpp"
#include <type_traits>
#include <bit>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <utility>
#include "../support/test_time_base.hpp"
#include <nexigen/tracing/detail/text_format.hpp>

namespace {

// @scenario tracing/tracer-concepts#Conforming sinks satisfy the concept
static_assert(tracing::concepts::TraceSink<tracing::ConsoleTraceSink>);
static_assert(tracing::concepts::TraceSink<tracing::JsonFileTraceSink>);
static_assert(tracing::concepts::TraceSink<tracing::ChromeTraceSink>);
static_assert(tracing::concepts::TraceSink<tracing::NullTraceSink>);
static_assert(tracing::concepts::TraceSink<tracing::CompositeTraceSink<>>);
static_assert(tracing::concepts::TraceSink<
              tracing::CompositeTraceSink<tracing::ConsoleTraceSink, tracing::NullTraceSink>>);

template <class T>
concept HasTracingSinkFromJson =
    requires(const nlohmann::json& json, T& value) { tracing::from_json(json, value); };
// @scenario tracing/trace-sinks#Live sinks render diagnostics and refuse deserialization
static_assert(!HasTracingSinkFromJson<tracing::ConsoleTraceSink>);
static_assert(!HasTracingSinkFromJson<tracing::JsonFileTraceSink>);
static_assert(!HasTracingSinkFromJson<tracing::ChromeTraceSink>);
static_assert(!HasTracingSinkFromJson<tracing::NullTraceSink>);
static_assert(!HasTracingSinkFromJson<tracing::CompositeTraceSink<>>);
static_assert(!HasTracingSinkFromJson<
              tracing::CompositeTraceSink<tracing::ConsoleTraceSink, tracing::NullTraceSink>>);

[[nodiscard]] std::filesystem::path sinks_test_root() {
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

/// Count this process's open descriptors; the directory iterator's own fd is
/// included in both samples, so before/after comparisons cancel it out.
std::size_t open_fd_count() {
    std::error_code error;
    std::size_t count = 0U;
    std::filesystem::directory_iterator it("/proc/self/fd", error);
    const std::filesystem::directory_iterator end;
    while (!error && it != end) {
        ++count;
        it.increment(error);
    }
    return count;
}

/// Capture one ConsoleTraceSink line through a pipe: start/flush are included,
/// the write end is closed before reading, and the helper returns exactly the
/// bytes the sink produced.
std::string capture_console(const tracing::SpanRecord& record) {
    int fds[2] = {-1, -1};
    NX_CHECK(::pipe(fds) == 0);
    tracing::ConsoleTraceSink sink{fds[1]};
    NX_CHECK(sink.start().has_value());
    NX_CHECK(sink.on_event(record).has_value());
    NX_CHECK(sink.flush().has_value());
    NX_CHECK(::close(fds[1]) == 0);

    std::string output;
    char buffer[4096];
    for (;;) {
        const ssize_t got = ::read(fds[0], buffer, sizeof buffer);
        if (got <= 0) {
            break;
        }
        output.append(buffer, static_cast<std::size_t>(got));
    }
    static_cast<void>(::close(fds[0]));
    return output;
}

// Compile-failure proof for task 7.4 (spec composite "Members are reachable
// by index and type" — out-of-range/absent access fails compilation) and
// task 7.1 (live sinks refuse deserialization). Verified by running the
// commands, capturing the error, then deleting the file:
//   cat > /tmp/opencode/neg/sinks_neg.cpp <<'EOF'
//   #include <nlohmann/json.hpp>
//   #include <nexigen/tracing/composite_trace_sink.hpp>
//   #include <nexigen/tracing/console_trace_sink.hpp>
//   #include <nexigen/tracing/null_trace_sink.hpp>
//   int main() {
//       nexigen::tracing::CompositeTraceSink<
//           nexigen::tracing::ConsoleTraceSink,
//           nexigen::tracing::NullTraceSink> c{
//           nexigen::tracing::ConsoleTraceSink{1}, nexigen::tracing::NullTraceSink{}};
//       static_cast<void>(c.get<2U>());          // index beyond pack
//       static_cast<void>(c.get<int>());         // absent type
//       nlohmann::json j;
//       nexigen::tracing::ConsoleTraceSink s{1};
//       nlohmann::from_json(j, s);               // live sink: no from_json
//   }
//   EOF
//   g++ -std=c++23 -fno-exceptions -fno-rtti -D_GNU_SOURCE -DJSON_NOEXCEPTION=1
//       -Iinclude -c /tmp/opencode/neg/sinks_neg.cpp -o /dev/null
//       # expect: static assertion failed (x2) + no matching from_json

// --- sinks suite (tasks 7.1..7.4 / spec tracing/trace-sinks): console
// content through a pipe fixture, JSONL round-trips read back line by line,
// ISO-8601 shape, typed attribute serialization with escaping, rotation
// filenames per policy, the rate-limit drop summary, the Chrome object
// parse with complete-event coverage, composite fan-out/no-starvation, and
// every error path — all against crafted records (full control of the UTC
// windows driving rotation).
namespace {

struct FailingOnSpanSink {
    core::Status start() noexcept { return {}; }
    core::Status on_event(const tracing::SpanRecord&) noexcept {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    core::Status flush() noexcept { return {}; }
    void stop() noexcept {}
    std::string to_string() const { return "FailingOnSpanSink"; }
};
static_assert(tracing::concepts::TraceSink<FailingOnSpanSink>);

/// A copyable counting sink (composite no-starvation proof: the member
/// inside the composite counts its own deliveries).
struct CountingSink {
    int deliveries{0};
    core::Status start() noexcept { return {}; }
    core::Status on_event(const tracing::SpanRecord&) noexcept {
        ++deliveries;
        return {};
    }
    core::Status flush() noexcept { return {}; }
    void stop() noexcept {}
    std::string to_string() const { return "CountingSink"; }
};
static_assert(tracing::concepts::TraceSink<CountingSink>);

} // namespace

/// ISO-8601 shape predicate: YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ (30 chars).
[[nodiscard]] bool iso_shape(std::string_view s) {
    return s.size() == 30U && s[4] == '-' && s[7] == '-' && s[10] == 'T' && s[13] == ':' &&
           s[16] == ':' && s[19] == '.' && s[29] == 'Z';
}

void test_sinks_text_format() {
    char label[4]{};
    std::size_t length = 0U;
    tracing::detail::append_padded_decimal(label, sizeof label, length, 12'345, 8U);
    NX_CHECK(length == sizeof label);
    NX_CHECK(std::string_view(label, length) == "0001");

    char normal[8]{};
    length = 0U;
    tracing::detail::append_padded_decimal(normal, sizeof normal, length, 7, 2U);
    NX_CHECK(length == 2U);
    NX_CHECK(std::string_view(normal, length) == "07");
}

void test_sinks_console() {
    // ---- ConsoleTraceSink (task 7.1) --------------------------------------
    {
        // Content through a pipe fixture: one line per span carrying ids,
        // parent, kind, status, name, duration, and every attribute.
        // @scenario tracing/trace-sinks#Console lines carry span identity and detail
        const std::string line = capture_console(crafted_record(1'000'000'000ULL, "query"));
        NX_CHECK(line.find("[trace 0123456789abcdef]") != std::string::npos);
        NX_CHECK(line.find("span=fedcba9876543210") != std::string::npos);
        NX_CHECK(line.find("parent=0000000000000001") != std::string::npos);
        NX_CHECK(line.find("kind=Server") != std::string::npos);
        NX_CHECK(line.find("status=Ok") != std::string::npos);
        NX_CHECK(line.find("name=\"query\"") != std::string::npos);
        NX_CHECK(line.find("dur=1500ns") != std::string::npos);
        NX_CHECK(line.find("tid=4242") != std::string::npos);
        NX_CHECK(line.find("retries=3") != std::string::npos);
        NX_CHECK(line.find("ratio=0.15625") != std::string::npos);
        NX_CHECK(line.find("ok=true") != std::string::npos);
        NX_CHECK(line.find("tag=\"hil\"") != std::string::npos);
        NX_CHECK(!line.empty() && line.back() == '\n');

        // Control bytes are escaped, so a span name cannot inject a second
        // line (or a terminal escape) into the console stream.
        {
            const std::string escaped_text =
                capture_console(crafted_record(1'500'000'000ULL, "line\nbreak"));
            NX_CHECK(escaped_text.find("name=\"line\\nbreak\"") != std::string::npos);
            NX_CHECK(escaped_text.find('\n') == escaped_text.size() - 1U);
        }

        // Every escaped class in a string attribute: quote, backslash, tab, CR,
        // C0 control, and DEL.
        {
            const std::string tricky =
                std::string("q\"b\\t") + '\t' + "c\rx" + '\x01' + "y" + '\x7f';
            tracing::SpanRecord escape_record = crafted_record(1'700'000'000ULL, "escapes");
            NX_CHECK(escape_record.attributes[3].store("esc", std::string_view(tricky)));
            const std::string output = capture_console(escape_record);
            NX_CHECK(output.find("\\\"") != std::string::npos);  // quote
            NX_CHECK(output.find("\\\\") != std::string::npos);  // backslash
            NX_CHECK(output.find("\\t") != std::string::npos);   // tab
            NX_CHECK(output.find("\\r") != std::string::npos);   // carriage return
            NX_CHECK(output.find("\\x01") != std::string::npos); // C0
            NX_CHECK(output.find("\\x7f") != std::string::npos); // DEL
            NX_CHECK(output.find('\n') == output.size() - 1U);
        }

        // Large attribute text exactly fills the 1024-byte console line and
        // still ends with the newline. A much larger zero-copy value is
        // truncated to the buffer without a trailing newline.
        {
            tracing::SpanRecord empty_record = crafted_record(1'800'000'000ULL, "long-name");
            NX_CHECK(empty_record.attributes[0].store("long", std::string_view{}));
            empty_record.attribute_count = 1U;
            const std::size_t base = capture_console(empty_record).size();
            NX_CHECK(base < 1024U);
            const std::size_t fill = 1024U - base;

            const std::string long_text(fill, 'x');
            NX_CHECK(empty_record.attributes[0].store("long", std::string_view(long_text)));
            const std::string bounded = capture_console(empty_record);
            NX_CHECK(bounded.size() == 1024U);
            NX_CHECK(bounded.back() == '\n');

            tracing::SpanRecord huge_record = crafted_record(1'900'000'000ULL, "huge-name");
            const std::string huge_text(20'000U, 'x');
            NX_CHECK(huge_record.attributes[0].store("long", std::string_view(huge_text)));
            huge_record.attribute_count = 1U;
            const std::string truncated = capture_console(huge_record);
            NX_CHECK(truncated.size() == 1024U);
            NX_CHECK(truncated.back() != '\n');
        }

        // Zero allocation per delivered record. /dev/null: a real write
        // destination that can never block (a pipe would fill after ~460
        // lines with no reader).
        {
            // @scenario tracing/trace-sinks#Console rendering allocates nothing per record
            const std::size_t arena_before = arena_used();
            const std::size_t heap_before = heap_in_use();
            const int devnull = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
            NX_CHECK(devnull >= 0);
            tracing::ConsoleTraceSink loop_sink{devnull};
            const tracing::SpanRecord record = crafted_record(2'000'000'000ULL, "alloc-free");
            for (int i = 0; i < 500; ++i) {
                static_cast<void>(loop_sink.on_event(record));
            }
            NX_CHECK(arena_used() == arena_before);
            NX_CHECK(heap_in_use() == heap_before);
            static_cast<void>(::close(devnull));
        }

        // Closed descriptor: SystemError without abort; the sink stays
        // usable for error reporting (a follow-up call returns again).
        {
            // @scenario tracing/trace-sinks#Write failures surface without abort
            const int stale = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
            NX_CHECK(stale >= 0);
            static_cast<void>(::close(stale));
            tracing::ConsoleTraceSink dead_sink{stale};
            const core::Status failed =
                dead_sink.on_event(crafted_record(3'000'000'000ULL, "doomed"));
            NX_CHECK(!failed.has_value());
            NX_CHECK(failed.error() == core::ErrorCode::SystemError);
            NX_CHECK(!dead_sink.on_event(crafted_record(3'000'000'000ULL, "again"))
                          .has_value()); // still usable, still SystemError
            dead_sink.stop();
        }

        // Move-assignment must not close the borrowed descriptor: wrap two
        // pipe write ends, move-assign, then confirm the previous descriptor
        // is still open and writable.
        {
            int first[2] = {-1, -1};
            int second[2] = {-1, -1};
            NX_CHECK(::pipe(first) == 0);
            NX_CHECK(::pipe(second) == 0);
            tracing::ConsoleTraceSink target{first[1]};
            tracing::ConsoleTraceSink source{second[1]};
            auto move_assign = [](tracing::ConsoleTraceSink& dst,
                                  tracing::ConsoleTraceSink& src) noexcept {
                dst = std::move(src);
            };
            move_assign(target, source);
            NX_CHECK(target.descriptor() == second[1]);
            NX_CHECK(source.descriptor() == -1);
            NX_CHECK(::fcntl(first[1], F_GETFD) >= 0); // borrowed fd still open
            const char byte = 'x';
            NX_CHECK(::write(first[1], &byte, 1) == 1);
            static_cast<void>(::close(first[0]));
            static_cast<void>(::close(first[1]));
            static_cast<void>(::close(second[0]));
            static_cast<void>(::close(second[1]));
        }

        // Diagnostics: to_string/formatter/to_json (no from_json — pinned
        // by the documented scratch-TU compile check above).
        {
            tracing::ConsoleTraceSink diag{2};
            NX_CHECK(diag.to_string() == "ConsoleTraceSink(fd=2)");
            NX_CHECK(tracing::to_string(diag) == diag.to_string());
            NX_CHECK(std::format("{}", diag) == diag.to_string());
            const nlohmann::json j = diag;
            NX_CHECK(j.at("type").get<std::string>() == "ConsoleTraceSink");
            NX_CHECK(j.at("fd").get<int>() == 2);
        }
    }
}

// Forward declarations: these helpers are defined after test_sinks() so the
// file order of the suite's NX_CHECK statements matches the original layout.
template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_basic(const chrono::CivilTime& now_civil, const HourMidUtc& hour_mid_utc,
                            const MonoForUtc& mono_for_utc);
void test_sinks_jsonl_time_base_source();

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_overflow(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc);
template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_escape(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc);
template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_rotation(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc);
template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_rate_limit(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc);
template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_open_failure(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc);
void test_sinks_config_diagnostics();
void test_sinks_chrome();
void test_sinks_chrome_overflow();
void test_sinks_fd_raii();
template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_nonfinite_double(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc);
template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_composite(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc);
void test_sinks_jsonl_monotonic_source_of_truth();
void test_sinks_jsonl_typed_attributes();
void test_sinks_jsonl_app_field();
void test_sinks_jsonl_legacy_reader();
void test_sinks_chrome_cross_thread();
void test_sinks_complexity();

void test_sinks() {
    std::error_code cleanup_error;
    std::filesystem::remove_all(sink_tmp_dir, cleanup_error);
    static_cast<void>(::mkdir(sink_tmp_dir.c_str(), 0755));

    test_sinks_console();

    test_sinks_text_format();

    // Shared UTC facts for the crafted-window tests below.
    std::int64_t utc_offset = 0;
    NX_CHECK(chrono::sample_utc_offset(utc_offset).has_value());
    const std::int64_t now_utc =
        chrono::utc_from_mono_ns(chrono::Timestamp::now()->nanoseconds(), utc_offset);
    const chrono::CivilTime now_civil = chrono::civil_from_utc_ns(now_utc);
    // A safe mid-window instant: 30 minutes past the current hour.
    const auto hour_mid_utc = [&](std::int64_t day_offset_hours) -> std::int64_t {
        // Base: the top of the current hour, then +30 min, plus day_offset.
        const std::int64_t ns_per_hour = 3'600'000'000'000LL;
        const std::int64_t hour_top =
            now_utc - (now_utc % ns_per_hour) - (now_utc < 0 ? ns_per_hour : 0);
        return hour_top + 1'800'000'000'000LL + day_offset_hours * ns_per_hour;
    };
    // Convert a target UTC instant into a monotonic-domain record start.
    const auto mono_for_utc = [&](std::int64_t utc_ns) -> std::uint64_t {
        return static_cast<std::uint64_t>(utc_ns - utc_offset);
    };

    test_sinks_jsonl_basic(now_civil, hour_mid_utc, mono_for_utc);
    test_sinks_jsonl_time_base_source();

    test_sinks_jsonl_overflow(hour_mid_utc, mono_for_utc);

    test_sinks_jsonl_escape(hour_mid_utc, mono_for_utc);

    test_sinks_jsonl_rotation(hour_mid_utc, mono_for_utc);

    test_sinks_jsonl_rate_limit(hour_mid_utc, mono_for_utc);

    test_sinks_jsonl_open_failure(hour_mid_utc, mono_for_utc);

    test_sinks_config_diagnostics();

    test_sinks_chrome();

    test_sinks_chrome_overflow();

    test_sinks_fd_raii();

    test_sinks_nonfinite_double(hour_mid_utc, mono_for_utc);

    test_sinks_composite(hour_mid_utc, mono_for_utc);

    test_sinks_jsonl_monotonic_source_of_truth();

    test_sinks_jsonl_typed_attributes();

    test_sinks_jsonl_app_field();

    test_sinks_jsonl_legacy_reader();

    test_sinks_chrome_cross_thread();

    test_sinks_complexity();
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_basic(const chrono::CivilTime& now_civil, const HourMidUtc& hour_mid_utc,
                            const MonoForUtc& mono_for_utc) {
    // ---- JsonFileTraceSink: one parseable object per line (task 7.2) ----
    {
        const std::string path = std::string(sink_tmp_dir) + "/jsonl-basic.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        const tracing::SpanRecord record =
            crafted_record(mono_for_utc(hour_mid_utc(0)), "basic-span");
        NX_CHECK(sink.on_event(record).has_value());
        NX_CHECK(sink.flush().has_value()); // fsync surfaced
        sink.stop();

        const std::string content = read_file(path.c_str());
        NX_CHECK(!content.empty());
        // One parseable JSON object per line; each field round-trips.
        // @scenario tracing/trace-sinks#One parseable JSON object per span per line
        std::size_t line_start = 0;
        std::size_t lines = 0;
        nlohmann::json parsed{};
        while (line_start < content.size()) {
            const std::size_t line_end = content.find('\n', line_start);
            const std::size_t line_len = (line_end == std::string::npos)
                                             ? content.size() - line_start
                                             : line_end - line_start;
            NX_CHECK(line_len > 0U);
            parsed = parse_json_noexcept(content.substr(line_start, line_len));
            ++lines;
            line_start = (line_end == std::string::npos) ? content.size() : line_end + 1U;
        }
        NX_CHECK(lines == 1);
        NX_CHECK(!parsed.is_discarded());
        if (parsed.is_discarded() || !parsed.is_object()) {
            return;
        }
        NX_CHECK(parsed.at("trace_id").get<std::string>() == "0123456789abcdef");
        NX_CHECK(parsed.at("span_id").get<std::string>() == "fedcba9876543210");
        NX_CHECK(parsed.at("parent_span_id").get<std::string>() == "0000000000000001");
        NX_CHECK(parsed.at("kind").get<std::string>() == "Server");
        NX_CHECK(parsed.at("status").get<std::string>() == "Ok");
        NX_CHECK(parsed.at("thread_id").get<std::uint32_t>() == 4242);
        NX_CHECK(parsed.at("duration_ns").get<std::uint64_t>() == 1'500);
        // Canonical monotonic instants and the boot token are authoritative.
        const std::uint64_t crafted_start = mono_for_utc(hour_mid_utc(0));
        NX_CHECK(parsed.at("start_mono_ns").get<std::uint64_t>() == crafted_start);
        NX_CHECK(parsed.at("end_mono_ns").get<std::uint64_t>() == crafted_start + 1'500U);
        NX_CHECK(parsed.at("boot").get<std::string>().size() == 16U);
        NX_CHECK(parsed.at("name").get<std::string>() == "basic-span");
        NX_CHECK(parsed.at("file").get<std::string>() == "engine.cpp");
        NX_CHECK(parsed.at("line").get<std::uint32_t>() == 77);
        // ISO-8601 shape: YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ (30 chars).
        // @scenario tracing/trace-sinks#Timestamps render in UTC ISO-8601 shape
        const std::string start_iso = parsed.at("start").get<std::string>();
        const std::string end_iso = parsed.at("end").get<std::string>();
        NX_CHECK(iso_shape(start_iso));
        NX_CHECK(iso_shape(end_iso));
        // The ISO text embeds the crafted civil hour.
        const std::string hour_text =
            std::to_string(now_civil.year) + "-";     // build YYYY-MM-DDTHH prefix
        NX_CHECK(start_iso.rfind(hour_text, 0) == 0); // begins with the year
        // Typed attributes round-trip.
        const nlohmann::json& attrs = parsed.at("attributes");
        NX_CHECK(attrs.is_array() && attrs.size() == 4);
        NX_CHECK(attrs[0].at("key").get<std::string>() == "retries" &&
                 attrs[0].at("type").get<std::string>() == "Int64" &&
                 attrs[0].at("value").get<std::int64_t>() == 3);
        NX_CHECK(attrs[1].at("type").get<std::string>() == "Double" &&
                 attrs[1].at("value").get<double>() == 0.15625);
        NX_CHECK(attrs[2].at("type").get<std::string>() == "Bool" &&
                 attrs[2].at("value").get<bool>());
        NX_CHECK(attrs[3].at("type").get<std::string>() == "String" &&
                 attrs[3].at("value").get<std::string>() == "hil");
    }
}

void test_sinks_jsonl_time_base_source() {
    chrono::TimeBaseClock::detach();
    const std::string name = nexigen::tests::publish_test_time_base(
        "tracing-offset", 3'600'000'000'000LL, /*calibrated=*/true);
    NX_CHECK(!name.empty());

    const std::string path = std::string(sink_tmp_dir) + "/jsonl-time-base-source.jsonl";
    static_cast<void>(::unlink(path.c_str()));
    tracing::JsonFileTraceSinkConfig config{};
    config.path = path;
    tracing::JsonFileTraceSink sink{config};
    NX_CHECK(sink.start().has_value());
    const tracing::SpanRecord record = crafted_record(2'000'000'000ULL, "tb-source");
    NX_CHECK(sink.on_event(record).has_value());
    NX_CHECK(sink.flush().has_value());
    sink.stop();

    const std::string content = read_file(path.c_str());
    NX_CHECK(!content.empty());
    const nlohmann::json parsed = parse_json_noexcept(content);
    NX_CHECK(!parsed.is_discarded());
    if (parsed.is_object()) {
        char start_expected[31];
        char end_expected[31];
        chrono::format_utc_iso8601_ns(3'602'000'000'000LL, start_expected); // 2e9 + 1h
        chrono::format_utc_iso8601_ns(3'602'000'001'500LL, end_expected);
        NX_CHECK(parsed.at("start").get<std::string>() == std::string_view(start_expected, 30U));
        NX_CHECK(parsed.at("end").get<std::string>() == std::string_view(end_expected, 30U));
        NX_CHECK(parsed.at("start_mono_ns").get<std::uint64_t>() == 2'000'000'000ULL);
        NX_CHECK(parsed.at("end_mono_ns").get<std::uint64_t>() == 2'000'001'500ULL);
    }
    ::unlink(path.c_str());

    chrono::TimeBaseClock::detach();
    nexigen::tests::install_test_time_base();
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_overflow(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc) {
    // ---- Scratch overflow: discards the line and COUNTS it (P2-18) ----
    {
        const std::string path = std::string(sink_tmp_dir) + "/jsonl-overflow.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());

        tracing::SpanRecord big = crafted_record(mono_for_utc(hour_mid_utc(0)), "overflow-span");
        // A 9 KiB string-view attribute cannot fit the 8 KiB scratch no
        // matter the escaping (zero-copy string views are representable):
        // the writer's ok() turns false.
        static char huge_payload[9216];
        for (char& byte : huge_payload) {
            byte = 'x'; // un-escaped bulk: pure length, no escaping inflation
        }
        static_cast<void>(big.attributes[0].store(
            "payload", std::string_view(huge_payload, sizeof huge_payload)));
        big.attribute_count = 1;
        // @scenario tracing/trace-sinks#Scratch overflow discards the line and counts it
        const core::Status overflow = sink.on_event(big);
        NX_CHECK(!overflow.has_value() && overflow.error() == core::ErrorCode::BufferFull);
        NX_CHECK(sink.to_string().find("discarded_lines=1") != std::string::npos);
        NX_CHECK(sink.flush().has_value()); // no I/O failure hides the discard

        // Nothing partial was written: the file stays empty (or absent).
        const std::string content = read_file(path.c_str());
        NX_CHECK(content.empty());
    }
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_escape(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc) {
    // ---- JsonFileTraceSink: escaping of quotes/backslashes/control chars.
    {
        const std::string path = std::string(sink_tmp_dir) + "/jsonl-escape.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        tracing::SpanRecord record = crafted_record(mono_for_utc(hour_mid_utc(0)), "esc\"ap\\e\nx");
        static_cast<void>(record.attributes[3].store("ctl", std::string_view("tab\tend\"q\\")));
        NX_CHECK(sink.on_event(record).has_value());
        sink.stop();
        const std::string content = read_file(path.c_str());
        const nlohmann::json parsed = parse_json_noexcept(content);
        NX_CHECK(!parsed.is_discarded() && parsed.is_object());
        if (!parsed.is_discarded() && parsed.is_object()) {
            // The escaped name and attribute text round-trip exactly.
            NX_CHECK(parsed.at("name").get<std::string>() == "esc\"ap\\e\nx");
            NX_CHECK(parsed.at("attributes")[3].at("value").get<std::string>() == "tab\tend\"q\\");
        }
    }
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_rotation(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc) {
    // ---- JsonFileTraceSink: rotation filenames per policy (task 7.2) ----
    {
        // Hourly: two crafted spans in different UTC hours → two files, the
        // name embedding each span's hour; contents land in their window's
        // file.
        // @scenario tracing/trace-sinks#Rotation files are named by their UTC window
        const std::string prefix = std::string(sink_tmp_dir) + "/jsonl-rot";
        for (const auto policy :
             {tracing::RotationPolicy::Hourly, tracing::RotationPolicy::Daily}) {
            tracing::JsonFileTraceSinkConfig config{};
            config.path = prefix;
            config.rotation = policy;
            tracing::JsonFileTraceSink sink{config};
            NX_CHECK(sink.start().has_value());
            // Span A: 30 min into the current hour/day.
            NX_CHECK(sink.on_event(crafted_record(mono_for_utc(hour_mid_utc(0)), "window-a"))
                         .has_value());
            // Span B: one period later (next hour / next day).
            const std::int64_t period_ns = policy == tracing::RotationPolicy::Hourly
                                               ? 3'600'000'000'000LL
                                               : 86'400'000'000'000LL;
            NX_CHECK(
                sink.on_event(crafted_record(mono_for_utc(hour_mid_utc(0) + period_ns), "window-b"))
                    .has_value());
            sink.stop();

            // Expected labels from the CIVIL time of each crafted window
            // (compact form: YYYYMMDDTHH hourly, YYYYMMDD daily).
            const auto label_of = [&](std::int64_t utc) {
                const chrono::CivilTime civil = chrono::civil_from_utc_ns(utc);
                auto pad = [](std::int64_t v, int width) {
                    std::string s = std::to_string(v < 0 ? -v : v);
                    while (static_cast<int>(s.size()) < width) {
                        s.insert(0, "0");
                    }
                    return s;
                };
                std::string label = pad(civil.year, 4) + pad(civil.month, 2) + pad(civil.day, 2);
                if (policy == tracing::RotationPolicy::Hourly) {
                    label += "T" + pad(civil.hour, 2);
                }
                return label;
            };
            const std::string file_a = prefix + "." + label_of(hour_mid_utc(0));
            const std::string file_b = prefix + "." + label_of(hour_mid_utc(0) + period_ns);
            NX_CHECK(file_a != file_b);
            const std::string content_a = read_file(file_a.c_str());
            const std::string content_b = read_file(file_b.c_str());
            NX_CHECK(content_a.find("window-a") != std::string::npos);
            NX_CHECK(content_a.find("window-b") == std::string::npos);
            NX_CHECK(content_b.find("window-b") != std::string::npos);
            static_cast<void>(::unlink(file_a.c_str()));
            static_cast<void>(::unlink(file_b.c_str()));
        }

        // None: all spans land in the single configured file for the
        // sink's lifetime.
        // @scenario tracing/trace-sinks#Rotation can be disabled
        const std::string single = std::string(sink_tmp_dir) + "/jsonl-single.jsonl";
        static_cast<void>(::unlink(single.c_str()));
        tracing::JsonFileTraceSinkConfig none_config{};
        none_config.path = single;
        none_config.rotation = tracing::RotationPolicy::None;
        tracing::JsonFileTraceSink none_sink{none_config};
        NX_CHECK(none_sink.start().has_value());
        NX_CHECK(
            none_sink.on_event(crafted_record(mono_for_utc(hour_mid_utc(0)), "s-one")).has_value());
        NX_CHECK(none_sink.on_event(crafted_record(mono_for_utc(hour_mid_utc(48)), "s-two"))
                     .has_value());
        none_sink.stop();
        const std::string single_content = read_file(single.c_str());
        NX_CHECK(single_content.find("s-one") != std::string::npos);
        NX_CHECK(single_content.find("s-two") != std::string::npos);
    }
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_rate_limit(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc) {
    // ---- JsonFileTraceSink: the rate-limit drop summary (task 7.2) -----
    {
        const std::string path = std::string(sink_tmp_dir) + "/jsonl-rate.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        config.rotation = tracing::RotationPolicy::None;
        config.max_spans_per_window = 2;
        config.window_ns = 60'000'000'000ULL; // 1 minute
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        const std::uint64_t w0 = mono_for_utc(hour_mid_utc(0));
        // @scenario tracing/trace-sinks#Rate limiting drops with an exact summary
        // Two in-budget spans.
        NX_CHECK(sink.on_event(crafted_record(w0, "budget-1")).has_value());
        NX_CHECK(sink.on_event(crafted_record(w0 + 1'000, "budget-2")).has_value());
        // Two beyond the budget: NOT written, exactly counted.
        NX_CHECK(sink.on_event(crafted_record(w0 + 2'000, "over-1")).has_value());
        NX_CHECK(sink.on_event(crafted_record(w0 + 3'000, "over-2")).has_value());
        // A record past the window boundary: the summary line lands BEFORE
        // this record's line.
        NX_CHECK(sink.on_event(crafted_record(w0 + 61'000'000'000ULL, "next-window")).has_value());
        sink.stop();

        const std::string content = read_file(path.c_str());
        // Parse line by line: 2 records + 1 summary + 1 record, in order.
        std::vector<std::string> lines;
        std::size_t cursor = 0;
        while (cursor < content.size()) {
            const std::size_t end = content.find('\n', cursor);
            lines.push_back(content.substr(cursor, end - cursor));
            cursor = end + 1U;
        }
        NX_CHECK(lines.size() == 4U);
        if (lines.size() == 4U) {
            const nlohmann::json l0 = parse_json_noexcept(lines[0]);
            const nlohmann::json l1 = parse_json_noexcept(lines[1]);
            const nlohmann::json l2 = parse_json_noexcept(lines[2]);
            const nlohmann::json l3 = parse_json_noexcept(lines[3]);
            if (!l0.is_discarded() && !l1.is_discarded() && !l2.is_discarded() &&
                !l3.is_discarded()) {
                NX_CHECK(l0.at("name").get<std::string>() == "budget-1");
                NX_CHECK(l1.at("name").get<std::string>() == "budget-2");
                NX_CHECK(l2.at("drop_summary").at("dropped").get<std::uint64_t>() == 2);
                NX_CHECK(l3.at("name").get<std::string>() == "next-window");
            }
        }
        // The over-budget spans were never written.
        NX_CHECK(content.find("over-1") == std::string::npos);
        NX_CHECK(content.find("over-2") == std::string::npos);

        // A scratch overflow must not consume the rate budget: the next small
        // record is written, and only the following one is dropped.
        // @scenario tracing/trace-sinks#A failed write does not consume rate budget
        const std::string retry_path = std::string(sink_tmp_dir) + "/jsonl-rate-retry.jsonl";
        static_cast<void>(::unlink(retry_path.c_str()));
        tracing::JsonFileTraceSinkConfig retry_config{};
        retry_config.path = retry_path;
        retry_config.rotation = tracing::RotationPolicy::None;
        retry_config.max_spans_per_window = 1;
        retry_config.window_ns = 60'000'000'000ULL;
        tracing::JsonFileTraceSink retry_sink{retry_config};
        NX_CHECK(retry_sink.start().has_value());
        tracing::SpanRecord oversized = crafted_record(w0, "too-big");
        const std::string huge_text(20'000U, 'x');
        NX_CHECK(oversized.attributes[0].store("long", std::string_view(huge_text)));
        oversized.attribute_count = 1U;
        const core::Status overflow = retry_sink.on_event(oversized);
        NX_CHECK(!overflow.has_value() && overflow.error() == core::ErrorCode::BufferFull);
        NX_CHECK(retry_sink.on_event(crafted_record(w0 + 1'000, "after-retry")).has_value());
        NX_CHECK(retry_sink.on_event(crafted_record(w0 + 2'000, "over-budget")).has_value());
        retry_sink.stop();
        const std::string retry_content = read_file(retry_path.c_str());
        NX_CHECK(retry_content.find("after-retry") != std::string::npos);
        NX_CHECK(retry_content.find("over-budget") == std::string::npos);

        // Unthrottled sinks write everything and no summaries appear.
        // @scenario tracing/trace-sinks#Unthrottled sinks write everything
        const std::string all_path = std::string(sink_tmp_dir) + "/jsonl-all.jsonl";
        static_cast<void>(::unlink(all_path.c_str()));
        tracing::JsonFileTraceSinkConfig all_config{};
        all_config.path = all_path;
        tracing::JsonFileTraceSink all_sink{all_config};
        NX_CHECK(all_sink.start().has_value());
        for (int i = 0; i < 10; ++i) {
            NX_CHECK(
                all_sink.on_event(crafted_record(w0 + static_cast<std::uint64_t>(i), "unthrottled"))
                    .has_value());
        }
        all_sink.stop();
        const std::string all_content = read_file(all_path.c_str());
        NX_CHECK(all_content.find("drop_summary") == std::string::npos);
        NX_CHECK(std::count(all_content.begin(), all_content.end(), '\n') == 10);
    }
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_jsonl_open_failure(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc) {
    // ---- JsonFileTraceSink: open failure surfaces (task 7.2) -----------
    {
        // @scenario tracing/trace-sinks#Open and write failures are visible
        tracing::JsonFileTraceSinkConfig config{};
        config.path = std::string(sink_tmp_dir) + "/missing-dir/x.jsonl";
        tracing::JsonFileTraceSink sink{config};
        const core::Status started = sink.start();
        NX_CHECK(!started.has_value());
        NX_CHECK(started.error() == core::ErrorCode::SystemError);
        const core::Status delivered =
            sink.on_event(crafted_record(mono_for_utc(hour_mid_utc(0)), "void"));
        NX_CHECK(!delivered.has_value());
        NX_CHECK(delivered.error() == core::ErrorCode::SystemError);
        NX_CHECK(!sink.flush().has_value());
        sink.stop();
    }
}

void test_sinks_config_diagnostics() {
    // ---- JsonFileTraceSinkConfig + RotationPolicy trios (task 7.2) ----
    {
        // RotationPolicy: names round-trip, out-of-range renders Unknown,
        // hostile JSON leaves values, format honors width/alignment.
        // @scenario tracing/trace-sinks#RotationPolicy follows the enum contract
        NX_CHECK(tracing::to_string(tracing::RotationPolicy::None) == "None");
        NX_CHECK(tracing::to_string(tracing::RotationPolicy::Hourly) == "Hourly");
        NX_CHECK(tracing::to_string(tracing::RotationPolicy::Daily) == "Daily");
        NX_CHECK(tracing::to_string(std::bit_cast<tracing::RotationPolicy>(
                     static_cast<std::underlying_type_t<tracing::RotationPolicy>>(9))) ==
                 "Unknown");
        tracing::RotationPolicy parsed = tracing::RotationPolicy::None;
        NX_CHECK(tracing::from_string("Daily", parsed) && parsed == tracing::RotationPolicy::Daily);
        NX_CHECK(!tracing::from_string("daily", parsed));
        NX_CHECK(parsed == tracing::RotationPolicy::Daily); // unchanged
        const nlohmann::json j_policy = tracing::RotationPolicy::Hourly;
        NX_CHECK(j_policy.get<std::string>() == "Hourly");
        tracing::RotationPolicy back = tracing::RotationPolicy::None;
        nlohmann::from_json(j_policy, back);
        NX_CHECK(back == tracing::RotationPolicy::Hourly);
        for (const nlohmann::json& bad : {nlohmann::json(1), nlohmann::json{1, 2},
                                          nlohmann::json(nullptr), nlohmann::json("nope")}) {
            tracing::RotationPolicy hostile = tracing::RotationPolicy::Daily;
            nlohmann::from_json(bad, hostile);
            NX_CHECK(hostile == tracing::RotationPolicy::Daily);
        }
        NX_CHECK(std::format("{}", tracing::RotationPolicy::Daily) == "Daily");
        NX_CHECK(std::format("{:>8}", tracing::RotationPolicy::None) == "    None");
        NX_CHECK(std::format("{:*<8}", tracing::RotationPolicy::Hourly) == "Hourly**");

        // The config round-trips every field under JSON_NOEXCEPTION=1.
        // @scenario tracing/trace-sinks#Sink configs round-trip through JSON
        const tracing::JsonFileTraceSinkConfig config{
            "/tmp/x.jsonl", "controller", tracing::RotationPolicy::Hourly, 100, 500'000'000};
        NX_CHECK(config.to_string() == tracing::to_string(config));
        NX_CHECK(std::format("{}", config) == config.to_string());
        const nlohmann::json j = config;
        tracing::JsonFileTraceSinkConfig parsed_config{};
        nlohmann::from_json(j, parsed_config);
        NX_CHECK(parsed_config.path == config.path);
        NX_CHECK(parsed_config.app_name == config.app_name);
        NX_CHECK(parsed_config.rotation == config.rotation);
        NX_CHECK(parsed_config.max_spans_per_window == 100);
        NX_CHECK(parsed_config.window_ns == 500'000'000);
        // Hostile JSON leaves the values untouched.
        const tracing::JsonFileTraceSinkConfig before = parsed_config;
        for (const nlohmann::json& bad :
             {nlohmann::json(9), nlohmann::json{1}, nlohmann::json(nullptr),
              nlohmann::json{{"path", 1}, {"rotation", false}}}) {
            nlohmann::from_json(bad, parsed_config);
            NX_CHECK(parsed_config.path == before.path);
            NX_CHECK(parsed_config.rotation == before.rotation);
            NX_CHECK(parsed_config.max_spans_per_window == before.max_spans_per_window);
            NX_CHECK(parsed_config.window_ns == before.window_ns);
        }

        // The live sink's diagnostics surface.
        tracing::JsonFileTraceSink live{config};
        const std::string text = live.to_string();
        NX_CHECK(text == tracing::to_string(live));
        NX_CHECK(std::format("{}", live) == text);
        NX_CHECK(text.find("JsonFileTraceSink(") == 0U);
        const nlohmann::json j_live = live;
        NX_CHECK(j_live.at("type").get<std::string>() == "JsonFileTraceSink");
    }
}

void test_sinks_chrome() {
    // ---- ChromeTraceSink (task 7.3) ---------------------------------------
    {
        const std::string path = std::string(sink_tmp_dir) + "/chrome-trace.json";
        static_cast<void>(::unlink(path.c_str()));
        tracing::ChromeTraceSinkConfig config{};
        config.path = path;
        tracing::ChromeTraceSink sink{config};
        NX_CHECK(sink.start().has_value());

        // A parent and a child (same trace, child parents to the parent) —
        // the same-thread causal chain; plus one later span for relative ts.
        tracing::SpanRecord parent = crafted_record(10'000'000'000ULL, "parent-span");
        parent.parent_span_id = tracing::SpanId{}; // root
        tracing::SpanRecord child = crafted_record(10'000'500'000ULL, "child-span");
        child.trace_id = parent.trace_id;
        child.parent_span_id = parent.span_id;
        tracing::SpanRecord later = crafted_record(10'006'000'000ULL, "later-span");
        NX_CHECK(sink.on_event(parent).has_value());
        NX_CHECK(sink.on_event(child).has_value());
        NX_CHECK(sink.on_event(later).has_value());
        NX_CHECK(sink.flush().has_value());
        sink.stop();

        // The whole file parses as ONE JSON object (header/footer exact).
        // @scenario tracing/trace-sinks#The file parses as one Chrome trace object
        const std::string content = read_file(path.c_str());
        NX_CHECK(content.find("{\"traceEvents\":[") == 0U);   // starts with header
        NX_CHECK(content.rfind("]}") == content.size() - 3U); // ends with ]}
        const nlohmann::json trace = parse_json_noexcept(content);
        NX_CHECK(!trace.is_discarded() && trace.is_object());
        if (trace.is_discarded() || !trace.is_object() || !trace.contains("traceEvents")) {
            return;
        }
        const nlohmann::json& events = trace.at("traceEvents");
        NX_CHECK(events.is_array() && events.size() == 3); // one event per span

        // Complete-event fields: ph/name/cat/ts/dur/pid/tid/args.
        // @scenario tracing/trace-sinks#Events carry complete-event fields
        const nlohmann::json& first = events[0];
        NX_CHECK(first.at("ph").get<std::string>() == "X");
        NX_CHECK(first.at("name").get<std::string>() == "parent-span");
        NX_CHECK(first.at("cat").get<std::string>() == "Server");
        NX_CHECK(first.at("ts").get<std::uint64_t>() == 0U);  // first event ts == 0
        NX_CHECK(first.at("dur").get<std::uint64_t>() == 1U); // 1500 ns → 1 µs trunc
        NX_CHECK(first.at("pid").get<std::uint64_t>() == static_cast<std::uint64_t>(::getpid()));
        NX_CHECK(first.at("tid").get<std::uint64_t>() == 4242);
        const nlohmann::json& args = first.at("args");
        NX_CHECK(args.at("trace_id").get<std::string>() == "0123456789abcdef");
        NX_CHECK(args.at("span_id").get<std::string>() == "fedcba9876543210");
        NX_CHECK(args.at("parent_span_id").get<std::string>() == "0000000000000000");
        NX_CHECK(args.at("retries").get<std::int64_t>() == 3);
        NX_CHECK(args.at("ratio").get<double>() == 0.15625);
        NX_CHECK(args.at("ok").get<bool>());
        NX_CHECK(args.at("tag").get<std::string>() == "hil");

        // Later events: non-negative relative ts, dur == end-minus-start at
        // µs truncation, cross-event id coherence (the child carries the
        // parent's trace and span ids in args).
        // @scenario tracing/trace-sinks#Timestamps are relative to the first event
        const nlohmann::json& second = events[1];
        const std::uint64_t child_ts = second.at("ts").get<std::uint64_t>();
        const std::uint64_t later_ts = events[2].at("ts").get<std::uint64_t>();
        NX_CHECK(child_ts == 500U); // (10'000'500'000 - 10'000'000'000)/1000
        NX_CHECK(later_ts == 6'000U);
        NX_CHECK(later_ts >= child_ts);
        NX_CHECK(second.at("args").at("trace_id").get<std::string>() ==
                 first.at("args").at("trace_id").get<std::string>());
        NX_CHECK(second.at("args").at("parent_span_id").get<std::string>() ==
                 first.at("args").at("span_id").get<std::string>());
        NX_CHECK(events[2].at("dur").get<std::uint64_t>() == 1U);

        // Config trio + live diagnostics + unopenable path.
        const tracing::ChromeTraceSinkConfig chrome_config{"/tmp/t.json"};
        NX_CHECK(chrome_config.to_string() == tracing::to_string(chrome_config));
        NX_CHECK(std::format("{}", chrome_config) == chrome_config.to_string());
        const nlohmann::json j_cfg = chrome_config;
        tracing::ChromeTraceSinkConfig cfg_back{};
        nlohmann::from_json(j_cfg, cfg_back);
        NX_CHECK(cfg_back.path == "/tmp/t.json");
        tracing::ChromeTraceSinkConfig hostile_back{"/keep.json"};
        for (const nlohmann::json& bad : {nlohmann::json(1), nlohmann::json{1},
                                          nlohmann::json(nullptr), nlohmann::json{{"path", 3}}}) {
            nlohmann::from_json(bad, hostile_back);
            NX_CHECK(hostile_back.path == "/keep.json");
        }
        const std::string live_text = sink.to_string(); // closed after stop()
        NX_CHECK(live_text == tracing::to_string(sink));
        NX_CHECK(std::format("{}", sink) == live_text);
        const nlohmann::json j_live = sink;
        NX_CHECK(j_live.at("type").get<std::string>() == "ChromeTraceSink");

        tracing::ChromeTraceSinkConfig bad_config{};
        bad_config.path = std::string(sink_tmp_dir) + "/missing-dir/t.json";
        tracing::ChromeTraceSink bad_sink{bad_config};
        const core::Status bad_start = bad_sink.start();
        NX_CHECK(!bad_start.has_value());
        NX_CHECK(bad_start.error() == core::ErrorCode::SystemError);

        // Header write failure: /dev/full accepts open() but rejects writes.
        // The sink must report SystemError and must not leak the descriptor.
        if (::access("/dev/full", W_OK) == 0) {
            tracing::ChromeTraceSinkConfig full_config{};
            full_config.path = "/dev/full";
            const std::size_t fds_before = open_fd_count();
            tracing::ChromeTraceSink full_sink{full_config};
            const core::Status full_start = full_sink.start();
            NX_CHECK(!full_start.has_value());
            NX_CHECK(full_start.error() == core::ErrorCode::SystemError);
            NX_CHECK(!full_sink.is_open());
            NX_CHECK(open_fd_count() == fds_before);
        }
    }
}

void test_sinks_chrome_overflow() {
    // Regression: an event whose scratch overflows before the first successful
    // write must not leave a leading comma in the next event (invalid JSON).
    const std::string path = std::string(sink_tmp_dir) + "/chrome-overflow.json";
    static_cast<void>(::unlink(path.c_str()));
    tracing::ChromeTraceSinkConfig config{};
    config.path = path;
    tracing::ChromeTraceSink sink{config};
    NX_CHECK(sink.start().has_value());

    static char huge[9000];
    for (char& byte : huge) {
        byte = 'x';
    }
    tracing::SpanRecord big{};
    std::snprintf(big.name, sizeof(big.name), "big");
    big.attribute_count = 1;
    NX_CHECK(big.attributes[0].store("payload", std::string_view(huge, sizeof huge)));
    const core::Status overflow = sink.on_event(big);
    NX_CHECK(!overflow.has_value() && overflow.error() == core::ErrorCode::BufferFull);

    tracing::SpanRecord small{};
    std::snprintf(small.name, sizeof(small.name), "small");
    NX_CHECK(sink.on_event(small).has_value());
    sink.stop();

    const std::string content = read_file(path.c_str());
    const nlohmann::json trace = parse_json_noexcept(content);
    NX_CHECK(!trace.is_discarded() && trace.is_object());
    if (!trace.is_discarded() && trace.is_object() && trace.contains("traceEvents")) {
        NX_CHECK(trace.at("traceEvents").is_array());
        NX_CHECK(trace.at("traceEvents").size() == 1U);
        if (trace.at("traceEvents").size() == 1U) {
            NX_CHECK(trace.at("traceEvents")[0].at("name").get<std::string>() == "small");
        }
    }
}

void test_sinks_fd_raii() {
    // File sinks own their descriptors: destruction and a repeated start must
    // close/swap them instead of leaking.
    const std::string chrome_path = std::string(sink_tmp_dir) + "/chrome-raii.json";
    const std::string jsonl_path = std::string(sink_tmp_dir) + "/jsonl-raii.jsonl";
    static_cast<void>(::unlink(chrome_path.c_str()));
    static_cast<void>(::unlink(jsonl_path.c_str()));

    const std::size_t before = open_fd_count();
    {
        tracing::ChromeTraceSinkConfig config{};
        config.path = chrome_path;
        for (int i = 0; i < 8; ++i) {
            tracing::ChromeTraceSink sink{config};
            NX_CHECK(sink.start().has_value());
        } // destructor closes each descriptor
        tracing::ChromeTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.start().has_value()); // restart swaps, never leaks
        sink.stop();
    }
    {
        tracing::JsonFileTraceSinkConfig config{};
        config.path = jsonl_path;
        for (int i = 0; i < 8; ++i) {
            tracing::JsonFileTraceSink sink{config};
            NX_CHECK(sink.start().has_value());
        } // destructor closes each descriptor
    }
    NX_CHECK(open_fd_count() == before);
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_nonfinite_double(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc) {
    // Non-finite doubles serialize as JSON null (never as nan/inf literals) in
    // both line-oriented formats.
    const std::uint64_t start = mono_for_utc(hour_mid_utc(0));
    const auto make_nonfinite = [&](const char* name) {
        tracing::SpanRecord record = crafted_record(start, name);
        record.attribute_count = 1;
        static_cast<void>(
            record.attributes[0].store("value", std::numeric_limits<double>::quiet_NaN()));
        return record;
    };

    {
        const std::string path = std::string(sink_tmp_dir) + "/jsonl-nonfinite.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.on_event(make_nonfinite("jsonl-nonfinite")).has_value());
        sink.stop();
        const nlohmann::json parsed = parse_json_noexcept(read_file(path.c_str()));
        NX_CHECK(!parsed.is_discarded() && parsed.is_object());
        if (!parsed.is_discarded() && parsed.is_object()) {
            NX_CHECK(parsed.at("attributes").at(0).at("value").is_null());
        }
    }

    {
        const std::string path = std::string(sink_tmp_dir) + "/chrome-nonfinite.json";
        static_cast<void>(::unlink(path.c_str()));
        tracing::ChromeTraceSinkConfig config{};
        config.path = path;
        tracing::ChromeTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.on_event(make_nonfinite("chrome-nonfinite")).has_value());
        sink.stop();
        const nlohmann::json parsed = parse_json_noexcept(read_file(path.c_str()));
        NX_CHECK(!parsed.is_discarded() && parsed.is_object());
        if (!parsed.is_discarded() && parsed.is_object()) {
            NX_CHECK(parsed.at("traceEvents").at(0).at("args").at("value").is_null());
        }
    }
}

template <typename HourMidUtc, typename MonoForUtc>
void test_sinks_composite(const HourMidUtc& hour_mid_utc, const MonoForUtc& mono_for_utc) {
    // ---- CompositeTraceSink (task 7.4) ------------------------------------
    {
        // Every member receives the same record through mixed sink types:
        // console line in the pipe + JSON object in the file + null.
        int fds[2] = {-1, -1};
        NX_CHECK(::pipe(fds) == 0);
        const std::string path = std::string(sink_tmp_dir) + "/composite.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        tracing::JsonFileTraceSinkConfig file_config{};
        file_config.path = path;
        // @scenario tracing/trace-sinks#Every member receives the same record
        tracing::CompositeTraceSink<tracing::ConsoleTraceSink, tracing::JsonFileTraceSink,
                                    tracing::NullTraceSink>
            composite{tracing::ConsoleTraceSink{fds[1]}, tracing::JsonFileTraceSink{file_config},
                      tracing::NullTraceSink{}};
        NX_CHECK(composite.start().has_value());
        NX_CHECK(composite.on_event(crafted_record(mono_for_utc(hour_mid_utc(0)), "fan-out"))
                     .has_value());
        NX_CHECK(composite.flush().has_value());
        composite.stop();
        // The console fixture shows the span's line...
        char pipe_buffer[2048];
        std::size_t total = 0;
        while (total == 0U) {
            const ssize_t got = ::read(fds[0], pipe_buffer + total, sizeof(pipe_buffer) - total);
            if (got <= 0) {
                break;
            }
            total += static_cast<std::size_t>(got);
        }
        NX_CHECK(std::string_view(pipe_buffer, total).find("fan-out") != std::string_view::npos);
        // ...and the file contains the span's JSON object.
        const std::string file_content = read_file(path.c_str());
        NX_CHECK(file_content.find("fan-out") != std::string::npos);
        static_cast<void>(::close(fds[0]));
        static_cast<void>(::close(fds[1]));

        // A failing FIRST member does not starve the rest; the composite
        // surfaces the first error after all members were attempted.
        // @scenario tracing/trace-sinks#A failing member does not starve the rest
        tracing::CompositeTraceSink<FailingOnSpanSink, CountingSink> mixed{FailingOnSpanSink{},
                                                                           CountingSink{}};
        NX_CHECK(mixed.start().has_value());
        const core::Status failed =
            mixed.on_event(crafted_record(mono_for_utc(hour_mid_utc(0)), "no-starve"));
        NX_CHECK(!failed.has_value());
        NX_CHECK(failed.error() == core::ErrorCode::SystemError);
        NX_CHECK(mixed.get<1>().deliveries == 1); // the second member received it
        NX_CHECK(mixed.flush().has_value());      // aggregated flush
        mixed.stop();

        // Typed/indexed access identity + the diagnostics surface.
        // A duplicated member type is legal for INDEX access (distinct
        // members); the TYPE access on it is a compile error (pinned by the
        // documented scratch-TU check at the top of this suite).
        // @scenario tracing/trace-sinks#Members are reachable by index and type
        tracing::CompositeTraceSink<tracing::NullTraceSink, tracing::NullTraceSink> dupes{};
        NX_CHECK(&dupes.get<0>() != &dupes.get<1>()); // two distinct members
        static_assert(tracing::CompositeTraceSink<tracing::NullTraceSink>::size == 1);
        tracing::CompositeTraceSink<tracing::NullTraceSink> single{tracing::NullTraceSink{}};
        NX_CHECK(&single.get<0>() == &single.get<tracing::NullTraceSink>());
        const std::string text = single.to_string();
        NX_CHECK(text == tracing::to_string(single));
        NX_CHECK(std::format("{}", single) == text);
        NX_CHECK(text.find("CompositeTraceSink(members=1") == 0U);
        const nlohmann::json j = single;
        // @scenario core/sink-plumbing#Composite diagnostics preserved after migration
        NX_CHECK(j.at("type").get<std::string>() == "CompositeTraceSink");
        NX_CHECK(j.at("members").get<int>() == 1);
        // Out-of-range index / absent type fail at compile time: pinned by
        // the documented scratch-TU check at the top of this suite.
    }
}

void test_sinks_jsonl_monotonic_source_of_truth() {
    // @scenario tracing/trace-sinks#Monotonic instants are the source of truth
    chrono::TimeBaseClock::detach();
    const std::string path_a = std::string(sink_tmp_dir) + "/jsonl-mono-a.jsonl";
    const std::string path_b = std::string(sink_tmp_dir) + "/jsonl-mono-b.jsonl";
    static_cast<void>(::unlink(path_a.c_str()));
    static_cast<void>(::unlink(path_b.c_str()));
    constexpr std::uint64_t mono_start = 2'000'000'000ULL;
    constexpr std::int64_t one_hour_ns = 3'600'000'000'000LL;

    auto write_and_parse = [&](std::string_view suffix, std::int64_t offset,
                               const std::string& path) {
        chrono::TimeBaseClock::detach();
        const std::string name = nexigen::tests::publish_test_time_base(suffix, offset, true);
        NX_CHECK(!name.empty());
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        const tracing::SpanRecord record = crafted_record(mono_start, "mono-truth");
        NX_CHECK(sink.on_event(record).has_value());
        NX_CHECK(sink.flush().has_value());
        sink.stop();
        return parse_json_noexcept(read_file(path.c_str()));
    };

    const nlohmann::json first = write_and_parse("mono-cal-a", one_hour_ns, path_a);
    const nlohmann::json second = write_and_parse("mono-cal-b", one_hour_ns * 2, path_b);
    NX_CHECK(!first.is_discarded() && first.is_object());
    NX_CHECK(!second.is_discarded() && second.is_object());
    if (first.is_object() && second.is_object()) {
        char start_a[31]{};
        char end_a[31]{};
        char start_b[31]{};
        char end_b[31]{};
        const std::int64_t offset_a = one_hour_ns;
        const std::int64_t offset_b = one_hour_ns * 2;
        chrono::format_utc_iso8601_ns(static_cast<std::int64_t>(mono_start) + offset_a, start_a);
        chrono::format_utc_iso8601_ns(static_cast<std::int64_t>(mono_start + 1'500U) + offset_a,
                                      end_a);
        chrono::format_utc_iso8601_ns(static_cast<std::int64_t>(mono_start) + offset_b, start_b);
        chrono::format_utc_iso8601_ns(static_cast<std::int64_t>(mono_start + 1'500U) + offset_b,
                                      end_b);
        NX_CHECK(first.at("start").get<std::string>() == std::string_view(start_a, 30U));
        NX_CHECK(first.at("end").get<std::string>() == std::string_view(end_a, 30U));
        NX_CHECK(second.at("start").get<std::string>() == std::string_view(start_b, 30U));
        NX_CHECK(second.at("end").get<std::string>() == std::string_view(end_b, 30U));
        NX_CHECK(first.at("start").get<std::string>() != second.at("start").get<std::string>());
        NX_CHECK(first.at("start_mono_ns").get<std::uint64_t>() == mono_start);
        NX_CHECK(first.at("end_mono_ns").get<std::uint64_t>() == mono_start + 1'500U);
        NX_CHECK(second.at("start_mono_ns").get<std::uint64_t>() == mono_start);
        NX_CHECK(second.at("end_mono_ns").get<std::uint64_t>() == mono_start + 1'500U);
    }
    ::unlink(path_a.c_str());
    ::unlink(path_b.c_str());
    chrono::TimeBaseClock::detach();
    nexigen::tests::install_test_time_base();
}

void verify_typed_numeric_line(const std::string& line) {
    const nlohmann::json document = parse_json_noexcept(line);
    NX_CHECK(!document.is_discarded());
    NX_CHECK(document.is_object());
    if (!document.is_object()) {
        return;
    }
    const nlohmann::json& attrs = document.at("attributes");
    NX_CHECK(attrs.is_array());
    NX_CHECK(attrs.size() == 4U);
    if (!attrs.is_array() || attrs.size() != 4U) {
        return;
    }
    NX_CHECK(attrs[0].at("type").get<std::string>() == "Int64");
    NX_CHECK(attrs[0].at("value").is_number_integer());
    NX_CHECK(attrs[0].at("value").get<std::int64_t>() == -7);
    NX_CHECK(attrs[1].at("type").get<std::string>() == "Uint64");
    NX_CHECK(attrs[1].at("value").is_number_unsigned());
    NX_CHECK(attrs[1].at("value").get<std::uint64_t>() == 42U);
    NX_CHECK(attrs[2].at("type").get<std::string>() == "Double");
    NX_CHECK(attrs[2].at("value").get<double>() == 2.5);
    NX_CHECK(attrs[3].at("type").get<std::string>() == "Bool");
    NX_CHECK(attrs[3].at("value").is_boolean());
    NX_CHECK(!attrs[3].at("value").get<bool>());
}

void verify_typed_string_line(const std::string& line, const std::string& escaped) {
    const nlohmann::json document = parse_json_noexcept(line);
    NX_CHECK(!document.is_discarded());
    NX_CHECK(document.is_object());
    if (!document.is_object()) {
        return;
    }
    const nlohmann::json& attrs = document.at("attributes");
    NX_CHECK(attrs.is_array());
    NX_CHECK(attrs.size() == 1U);
    if (!attrs.is_array() || attrs.size() != 1U) {
        return;
    }
    NX_CHECK(attrs[0].at("type").get<std::string>() == "String");
    NX_CHECK(attrs[0].at("value").is_string());
    NX_CHECK(attrs[0].at("value").get<std::string>() == escaped);
}

void test_sinks_jsonl_typed_attributes() {
    // @scenario tracing/trace-sinks#Attribute values serialize by their packed type
    const std::string path = std::string(sink_tmp_dir) + "/jsonl-typed-attrs.jsonl";
    static_cast<void>(::unlink(path.c_str()));
    tracing::JsonFileTraceSinkConfig config{};
    config.path = path;
    tracing::JsonFileTraceSink sink{config};
    NX_CHECK(sink.start().has_value());
    tracing::SpanRecord typed = crafted_record(2'000'000'000ULL, "typed-attrs");
    NX_CHECK(typed.attributes[0].store("i", std::int64_t{-7}));
    NX_CHECK(typed.attributes[1].store("u", std::uint64_t{42}));
    NX_CHECK(typed.attributes[2].store("d", 2.5));
    NX_CHECK(typed.attributes[3].store("b", false));
    typed.attribute_count = 4U;
    NX_CHECK(sink.on_event(typed).has_value());
    tracing::SpanRecord text = crafted_record(2'000'001'000ULL, "typed-string");
    const std::string escaped = "q\"b\\\x01\n";
    NX_CHECK(text.attributes[0].store("s", std::string_view(escaped)));
    text.attribute_count = 1U;
    NX_CHECK(sink.on_event(text).has_value());
    sink.stop();
    const std::string content = read_file(path.c_str());
    const std::size_t newline = content.find('\n');
    NX_CHECK(newline != std::string::npos);
    if (newline == std::string::npos) {
        return;
    }
    verify_typed_numeric_line(content.substr(0U, newline));
    const std::size_t second_end = content.find('\n', newline + 1U);
    NX_CHECK(second_end != std::string::npos);
    if (second_end == std::string::npos) {
        return;
    }
    verify_typed_string_line(content.substr(newline + 1U, second_end - newline - 1U), escaped);
    NX_CHECK(content.find('\n', second_end + 1U) == std::string::npos);
}

void test_sinks_jsonl_app_field() {
    {
        // @scenario tracing/trace-sinks#Span line carries the app field
        const std::string path = std::string(sink_tmp_dir) + "/jsonl-app.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        const std::string app_name = "ctrl\"\\app";
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        config.app_name = app_name;
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.on_event(crafted_record(2'000'000'000ULL, "app-span")).has_value());
        sink.stop();
        const nlohmann::json parsed = parse_json_noexcept(read_file(path.c_str()));
        NX_CHECK(!parsed.is_discarded() && parsed.is_object());
        if (parsed.is_object()) {
            NX_CHECK(parsed.at("app").get<std::string>() == app_name);
        }
    }
    {
        // @scenario tracing/trace-sinks#Empty app name is omitted or empty
        const std::string path = std::string(sink_tmp_dir) + "/jsonl-app-empty.jsonl";
        static_cast<void>(::unlink(path.c_str()));
        tracing::JsonFileTraceSinkConfig config{};
        config.path = path;
        config.app_name.clear();
        tracing::JsonFileTraceSink sink{config};
        NX_CHECK(sink.start().has_value());
        NX_CHECK(sink.on_event(crafted_record(2'000'000'000ULL, "empty-app")).has_value());
        sink.stop();
        const nlohmann::json parsed = parse_json_noexcept(read_file(path.c_str()));
        NX_CHECK(!parsed.is_discarded() && parsed.is_object());
        if (parsed.is_object()) {
            NX_CHECK(!parsed.contains("app") ||
                     (parsed.at("app").is_string() && parsed.at("app").get<std::string>().empty()));
        }
    }
}

void test_sinks_jsonl_legacy_reader() {
    // A legacy trace line omits start_mono_ns, end_mono_ns and boot; the
    // shared production parser classifies it as legacy and exposes its ISO
    // timestamps alone (numeric timing fields stay unset).
    constexpr std::string_view legacy =
        R"({"trace_id":"0123456789abcdef","span_id":"fedcba9876543210","parent_span_id":"0000000000000001","kind":"Internal","status":"Ok","thread_id":1,"start":"2026-01-01T00:00:00.000000000Z","end":"2026-01-01T00:00:01.000000000Z","duration_ns":1000000000,"name":"legacy","attributes":[]})";
    tracing::SpanRecord legacy_record{};
    std::string legacy_start;
    std::string legacy_end;
    bool legacy_format = false;
    // @scenario tracing/trace-sinks#Legacy lines remain readable
    NX_CHECK(tracing::parse_trace_line(legacy, legacy_record, &legacy_start, &legacy_end,
                                       &legacy_format));
    NX_CHECK(legacy_format);
    NX_CHECK(legacy_record.start.nanoseconds() == 0U);
    NX_CHECK(legacy_record.end.nanoseconds() == 0U);
    NX_CHECK(legacy_record.thread_id == 1U);
    NX_CHECK(legacy_start == "2026-01-01T00:00:00.000000000Z");
    NX_CHECK(legacy_end == "2026-01-01T00:00:01.000000000Z");

    // A canonical line carries all three schema markers; the shared parser
    // populates the monotonic timestamps and does not mark it legacy.
    constexpr std::string_view current =
        R"({"trace_id":"0123456789abcdef","span_id":"fedcba9876543210","parent_span_id":"0000000000000001","kind":"Internal","status":"Ok","thread_id":2,"start":"2026-01-01T00:00:00.000000000Z","end":"2026-01-01T00:00:01.000000000Z","start_mono_ns":123456789,"end_mono_ns":223456789,"boot":"0123456789abcdef","duration_ns":100000000,"name":"current","attributes":[]})";
    tracing::SpanRecord current_record{};
    std::string current_start;
    std::string current_end;
    bool current_legacy = true;
    NX_CHECK(tracing::parse_trace_line(current, current_record, &current_start, &current_end,
                                       &current_legacy));
    NX_CHECK(!current_legacy);
    NX_CHECK(current_record.start.nanoseconds() == 123456789U);
    NX_CHECK(current_record.end.nanoseconds() == 223456789U);
    NX_CHECK(current_start == "2026-01-01T00:00:00.000000000Z");
    NX_CHECK(current_end == "2026-01-01T00:00:01.000000000Z");
    nlohmann::json current_json = nlohmann::json::parse(current, nullptr, false);
    tracing::SpanRecord consumer{};
    tracing::from_json(current_json, consumer);
    NX_CHECK(consumer.start.nanoseconds() == 123456789U);
    NX_CHECK(consumer.end.nanoseconds() == 223456789U);

    // Missing any one marker (boot here) degrades the whole line to legacy:
    // even present monotonic fields are ignored in favor of the ISO stamps.
    constexpr std::string_view missing_boot =
        R"({"trace_id":"0123456789abcdef","span_id":"fedcba9876543210","parent_span_id":"0000000000000001","kind":"Internal","status":"Ok","thread_id":3,"start":"2026-01-01T00:00:02.000000000Z","end":"2026-01-01T00:00:03.000000000Z","start_mono_ns":5,"end_mono_ns":6,"name":"partial","attributes":[]})";
    tracing::SpanRecord partial_record{};
    std::string partial_start;
    std::string partial_end;
    bool partial_legacy = false;
    NX_CHECK(tracing::parse_trace_line(missing_boot, partial_record, &partial_start, &partial_end,
                                       &partial_legacy));
    NX_CHECK(partial_legacy);
    NX_CHECK(partial_record.start.nanoseconds() == 0U);
    NX_CHECK(partial_record.end.nanoseconds() == 0U);
    NX_CHECK(partial_start == "2026-01-01T00:00:02.000000000Z");
    NX_CHECK(partial_end == "2026-01-01T00:00:03.000000000Z");

    // Malformed lines are rejected and leave the destination untouched.
    tracing::SpanRecord hostile{};
    hostile.thread_id = 99U;
    NX_CHECK(!tracing::parse_trace_line("not-json", hostile, nullptr, nullptr, nullptr));
    NX_CHECK(hostile.thread_id == 99U);
}

void test_sinks_chrome_cross_thread() {
    // @scenario tracing/trace-sinks#Nested and cross-thread timelines are coherent
    const std::string path = std::string(sink_tmp_dir) + "/chrome-cross-thread.json";
    static_cast<void>(::unlink(path.c_str()));
    tracing::ChromeTraceSinkConfig config{};
    config.path = path;
    tracing::ChromeTraceSink sink{config};
    NX_CHECK(sink.start().has_value());
    tracing::SpanRecord parent = crafted_record(10'000'000'000ULL, "parent-thread");
    parent.parent_span_id = tracing::SpanId{};
    tracing::SpanRecord child = crafted_record(10'000'500'000ULL, "child-thread");
    child.trace_id = parent.trace_id;
    child.parent_span_id = parent.span_id;
    child.thread_id = 9999U;
    NX_CHECK(sink.on_event(parent).has_value());
    NX_CHECK(sink.on_event(child).has_value());
    sink.stop();
    const nlohmann::json trace = parse_json_noexcept(read_file(path.c_str()));
    NX_CHECK(!trace.is_discarded() && trace.is_object() && trace.contains("traceEvents"));
    if (!trace.is_discarded() && trace.is_object() && trace.contains("traceEvents")) {
        const nlohmann::json& events = trace.at("traceEvents");
        NX_CHECK(events.is_array() && events.size() == 2U);
        if (events.is_array() && events.size() == 2U) {
            NX_CHECK(events[0].at("ph").get<std::string>() == "X");
            NX_CHECK(events[1].at("ph").get<std::string>() == "X");
            NX_CHECK(events[0].at("tid").get<std::uint64_t>() == 4242U);
            NX_CHECK(events[1].at("tid").get<std::uint64_t>() == 9999U);
            NX_CHECK(events[1].at("ts").get<std::uint64_t>() >=
                     events[0].at("ts").get<std::uint64_t>());
            NX_CHECK(events[1].at("args").at("trace_id").get<std::string>() ==
                     events[0].at("args").at("trace_id").get<std::string>());
            NX_CHECK(events[1].at("args").at("parent_span_id").get<std::string>() ==
                     events[0].at("args").at("span_id").get<std::string>());
        }
    }
}

void test_sinks_complexity() {
    const std::filesystem::path root = sinks_test_root();
    NX_CHECK(std::filesystem::exists(root / "src/tracing/sink_format.cpp"));
    const bool lizard_available = std::system("command -v lizard >/dev/null 2>&1") == 0;
    if (lizard_available) {
        const std::string check =
            "python3 '" + (root / "cmake/check_complexity.py").string() + "' --threshold 12 '" +
            (root / "src/tracing/sink_format.cpp").string() + "' >/dev/null 2>&1";
        // @scenario tracing/trace-sinks#Post-refactor lizard report
        NX_CHECK(std::system(check.c_str()) == 0);
    }
}

// --- compile-time pins (task 6.2 / spec tracing/tracer-provider
// "Factory-only construction is pinned at compile time" and
// tracing/tracer-concepts): guards, tracers and the passkey are NOT
// constructible outside the factory hierarchy; the concrete Tracer
// satisfies the concept.

} // namespace

void suite_sinks() {
    run_suite("sinks", test_sinks);
}
