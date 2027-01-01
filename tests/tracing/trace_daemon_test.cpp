// Tests nexigen::tracing TraceDaemon internals and end-to-end session
// (change add-trace-daemon; spec tracing/trace-daemon). COM-gated.
#include "tracing_test_support.hpp"
#include "../support/tracing_config_drafts.hpp"
#include "../support/test_time_base.hpp"

#include <nexigen/chrono/time_base_clock.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>
#include <sys/syscall.h>

#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/sm/application_state_reporter.hpp>
#include <nexigen/contracts/recovery_notification.hpp>
#include <nexigen/tracing/detail/span_ring.hpp>
#include "../../tools/nexigen-traced/trace_daemon_session.hpp"
#include <nexigen/tracing/detail/trace_dump.hpp>
#include <nexigen/tracing/com_trace_sink.hpp>
#include <nexigen/tracing/com_trace_sink_config.hpp>
#include <nexigen/tracing/span_frame.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>

namespace {

/// Counts CLOCK_REALTIME reads for the trigger-path assertion.
std::atomic<int> g_realtime_reads{0};

} // namespace

// Test interposer: forward to the kernel and count wall-clock reads.
extern "C" int clock_gettime(clockid_t clock_id, struct timespec* tp) {
    if (clock_id == CLOCK_REALTIME) {
        g_realtime_reads.fetch_add(1, std::memory_order_relaxed);
    }
    return static_cast<int>(::syscall(SYS_clock_gettime, clock_id, tp));
}

namespace com = nexigen::com;
namespace tracing = nexigen::tracing;
namespace tdetail = nexigen::tracing::detail;

namespace {

using tracing::SpanFrame;
using tracing::SpanRecord;
using tracing::TraceDaemonDraft;

[[nodiscard]] std::filesystem::path trace_daemon_test_root() {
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

constexpr const char* temp_root = "/tmp/opencode/nexigen-trace-daemon-tests";

std::string make_dir(const char* tag) {
    const std::string dir = std::string{temp_root} + "/" + tag + "-" +
                            std::to_string(static_cast<unsigned long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(dir, error);
    std::filesystem::create_directories(dir, error);
    return dir;
}

std::string unique_name(const char* base) {
    return std::string{base} + std::to_string(static_cast<unsigned long>(::getpid()));
}

SpanFrame make_frame(std::uint64_t sequence, std::uint64_t start_ns, const char* name) {
    SpanFrame frame{};
    frame.trace_id = tracing::TraceId{0x1000ULL + sequence};
    frame.span_id = tracing::SpanId{0x2000ULL + sequence};
    frame.parent_span_id = tracing::SpanId{0x3000ULL + sequence};
    frame.kind = tracing::SpanKind::Server;
    frame.status = tracing::SpanStatus::Ok;
    frame.thread_id = static_cast<std::uint32_t>(10U + sequence);
    frame.start_ns = start_ns;
    frame.end_ns = start_ns + 50U;
    frame.line = static_cast<std::uint32_t>(sequence);
    frame.sequence = sequence;
    frame.publish_ts_ns = start_ns + 60U;
    std::snprintf(frame.name, sizeof(frame.name), "%s", name);
    frame.app_id[0] = 'T';
    frame.app_id[1] = 'E';
    frame.app_id[2] = 'S';
    frame.app_id[3] = 'T';
    frame.pid = 4242U;
    return frame;
}

SpanRecord make_record(std::uint64_t index) {
    SpanRecord record{};
    record.trace_id = tracing::TraceId{0xAAAA0000ULL + index};
    record.span_id = tracing::SpanId{0xBBBB0000ULL + index};
    record.kind = tracing::SpanKind::Client;
    record.status = tracing::SpanStatus::Ok;
    record.thread_id = 77U;
    record.start = chrono::Timestamp{1'000'000U + index};
    record.end = chrono::Timestamp{1'000'050U + index};
    record.file_name = "/src/daemon_test.cpp";
    record.function_name = "run_pipeline";
    record.line = 10U;
    record.column = 2U;
    std::snprintf(record.name, sizeof(record.name), "record_%llu",
                  static_cast<unsigned long long>(index));
    return record;
}

bool read_dump(const std::string& path, tdetail::TraceDumpHeader& header,
               std::vector<SpanFrame>& frames) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    auto read_all = [fd](void* destination, std::size_t bytes) {
        auto* out = static_cast<char*>(destination);
        std::size_t offset = 0U;
        while (offset < bytes) {
            const ssize_t got = ::read(fd, out + offset, bytes - offset);
            if (got > 0) {
                offset += static_cast<std::size_t>(got);
            } else if (got < 0 && errno == EINTR) {
                continue;
            } else {
                return false;
            }
        }
        return true;
    };
    bool ok = read_all(&header, sizeof(header));
    if (ok) {
        ok = std::memcmp(header.magic, tdetail::trace_dump_magic.data(),
                         tdetail::trace_dump_magic.size()) == 0 &&
             header.version == tdetail::trace_dump_format_version &&
             header.header_size == tdetail::trace_dump_header_size;
    }
    if (ok) {
        frames.resize(static_cast<std::size_t>(header.frame_count));
        for (SpanFrame& frame : frames) {
            if (!read_all(&frame, sizeof(frame))) {
                ok = false;
                break;
            }
        }
    }
    static_cast<void>(::close(fd));
    return ok;
}

std::uint32_t count_dumps(const std::string& directory) {
    std::uint32_t count = 0U;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("incident_trace_", 0) == 0 && name.size() > 5 &&
            name.substr(name.size() - 5) == ".nxtr") {
            ++count;
        }
    }
    return count;
}

void test_config() {
    TraceDaemonDraft config{};
    // @scenario tracing/trace-daemon#Valid configuration passes validation
    NX_CHECK(config.validate().has_value());
    NX_CHECK(config.to_string().find("Nexigen/SM/Recovery") != std::string::npos);
    NX_CHECK(config.to_string().find(config.time_base_segment_name) != std::string::npos);
    // @scenario tracing/trace-daemon#Formatter matches the member diagnostic
    NX_CHECK(std::format("{}", config) == config.to_string());
    NX_CHECK(tracing::to_string(config) == config.to_string());
    NX_CHECK(config.to_string().find("interval_ms=" + std::to_string(config.drain_interval_ms)) !=
             std::string::npos);
    NX_CHECK(
        config.to_string().find("ring_records=" + std::to_string(config.ring_capacity_records)) !=
        std::string::npos);
    NX_CHECK(config.to_string().find(config.dump_directory) != std::string::npos);

    // @scenario tracing/trace-daemon#Invalid configuration is rejected before startup
    TraceDaemonDraft invalid = config;
    invalid.service_name.clear();
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.recovery_event_name.clear();
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.app_name.clear();
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    // @scenario tracing/trace-daemon#The drain timer is configurable within bounds
    invalid.drain_interval_ms = 4U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.drain_interval_ms = 1001U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.ring_capacity_records = 0U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.dump_directory = "relative/path";
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.max_dump_files = 0U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.service_name = std::string(256U, 's');
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.recovery_service_name = std::string(256U, 's');
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.recovery_event_name = std::string(256U, 's');
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.time_base_segment_name.clear();
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.time_base_segment_name = "relative-timebase";
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.time_base_segment_name = "/" + std::string(255U, 't'); // 256 bytes
    NX_CHECK(!invalid.validate().has_value());
    invalid = config;
    invalid.time_base_segment_name = "/" + std::string(254U, 't'); // 255 bytes
    NX_CHECK(invalid.validate().has_value());

    // @scenario tracing/trace-daemon#Configuration round-trips through JSON
    nlohmann::json json{};
    tracing::to_json(json, config);
    TraceDaemonDraft parsed{};
    tracing::from_json(json, parsed);
    NX_CHECK(parsed.service_name == config.service_name);
    NX_CHECK(parsed.recovery_service_name == config.recovery_service_name);
    NX_CHECK(parsed.recovery_event_name == config.recovery_event_name);
    NX_CHECK(parsed.subscriber_max_buffer_depth == config.subscriber_max_buffer_depth);
    NX_CHECK(parsed.drain_interval_ms == config.drain_interval_ms);
    NX_CHECK(parsed.ring_capacity_records == config.ring_capacity_records);
    NX_CHECK(parsed.dump_directory == config.dump_directory);
    NX_CHECK(parsed.max_dump_files == config.max_dump_files);
    NX_CHECK(parsed.trigger_on_recovery == config.trigger_on_recovery);
    NX_CHECK(parsed.app_name == config.app_name);
    NX_CHECK(parsed.time_base_segment_name == config.time_base_segment_name);

    TraceDaemonDraft untouched{};
    const std::string before = untouched.dump_directory;
    tracing::from_json(nlohmann::json{"nope"}, untouched);
    NX_CHECK(untouched.dump_directory == before);

    // A valid object that omits fields updates only the present ones; the
    // omitted fields keep the destination's prior values (not the defaults).
    // @scenario tracing/trace-daemon#Missing fields keep their prior value
    TraceDaemonDraft partial = config;
    partial.service_name = "Nexigen/Test/PartialDaemon";
    partial.drain_interval_ms = 7U;
    partial.max_dump_files = 99U;
    partial.trigger_on_recovery = false;
    tracing::from_json(nlohmann::json{{"service_name", "Nexigen/Test/PartialUpdated"}}, partial);
    NX_CHECK(partial.service_name == "Nexigen/Test/PartialUpdated");
    NX_CHECK(partial.recovery_service_name == config.recovery_service_name);
    NX_CHECK(partial.drain_interval_ms == 7U);
    NX_CHECK(partial.ring_capacity_records == config.ring_capacity_records);
    NX_CHECK(partial.max_dump_files == 99U);
    NX_CHECK(!partial.trigger_on_recovery);

    // @scenario tracing/config-api#Daemon validation is preserved
    // Daemon validation boundaries and equivalence with the factory.
    TraceDaemonDraft boundary = config;
    boundary.drain_interval_ms = 5U;
    NX_CHECK(boundary.validate().has_value());
    boundary.drain_interval_ms = 1000U;
    NX_CHECK(boundary.validate().has_value());
    const auto validated_default = tracing::make_validated_trace_daemon_config(config);
    NX_CHECK(validated_default.has_value());
    if (validated_default) {
        NX_CHECK(validated_default->service_name() == config.service_name);
        NX_CHECK(validated_default->recovery_service_name() == config.recovery_service_name);
        NX_CHECK(validated_default->recovery_event_name() == config.recovery_event_name);
        NX_CHECK(validated_default->subscriber_max_buffer_depth() ==
                 config.subscriber_max_buffer_depth);
        NX_CHECK(validated_default->drain_interval_ms() == config.drain_interval_ms);
        NX_CHECK(validated_default->ring_capacity_records() == config.ring_capacity_records);
        NX_CHECK(validated_default->dump_directory() == config.dump_directory);
        NX_CHECK(validated_default->max_dump_files() == config.max_dump_files);
        NX_CHECK(validated_default->trigger_on_recovery() == config.trigger_on_recovery);
        NX_CHECK(validated_default->app_name() == config.app_name);
        NX_CHECK(validated_default->time_base_segment_name() == config.time_base_segment_name);
        NX_CHECK(validated_default->bg_cpu_affinity() == config.bg_cpu_affinity);
        NX_CHECK(validated_default->to_string() == config.to_string());
    }

    std::string_view field{};
    auto rejected = [&field](TraceDaemonDraft bad) mutable {
        field = {};
        const auto result = tracing::make_validated_trace_daemon_config(bad, &field);
        NX_CHECK(!result.has_value());
        NX_CHECK(result.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(!bad.validate().has_value());
        return field;
    };
    auto bad_daemon = config;
    bad_daemon.service_name.clear();
    NX_CHECK(rejected(bad_daemon) == "service_name");
    bad_daemon = config;
    bad_daemon.recovery_service_name = std::string(256U, 'r');
    NX_CHECK(rejected(bad_daemon) == "recovery_service_name");
    bad_daemon = config;
    bad_daemon.recovery_event_name.clear();
    NX_CHECK(rejected(bad_daemon) == "recovery_event_name");
    bad_daemon = config;
    bad_daemon.app_name = std::string(64U, 'a');
    NX_CHECK(rejected(bad_daemon) == "app_name");
    bad_daemon = config;
    bad_daemon.time_base_segment_name = "relative";
    NX_CHECK(rejected(bad_daemon) == "time_base_segment_name");
    bad_daemon = config;
    bad_daemon.drain_interval_ms = 4U;
    NX_CHECK(rejected(bad_daemon) == "drain_interval_ms");
    bad_daemon = config;
    bad_daemon.ring_capacity_records = 0U;
    NX_CHECK(rejected(bad_daemon) == "ring_capacity_records");
    bad_daemon = config;
    bad_daemon.dump_directory = "relative";
    NX_CHECK(rejected(bad_daemon) == "dump_directory");
    bad_daemon = config;
    bad_daemon.max_dump_files = 0U;
    NX_CHECK(rejected(bad_daemon) == "max_dump_files");

    // Background affinity validation is intentionally left to best-effort
    // startup, preserving pre-change factory acceptance even for a malformed
    // ThreadSpec state.
    auto with_affinity = config;
    NX_CHECK(with_affinity.bg_cpu_affinity.set_name("traced").has_value());
    NX_CHECK(tracing::make_validated_trace_daemon_config(with_affinity).has_value());
    auto malformed_affinity = config;
    malformed_affinity.bg_cpu_affinity.set_apply_mode(
        static_cast<nexigen::runtime::ThreadApplyMode>(7));
    NX_CHECK(!malformed_affinity.bg_cpu_affinity.validate().has_value());
    NX_CHECK(malformed_affinity.validate().has_value());
    NX_CHECK(tracing::make_validated_trace_daemon_config(malformed_affinity).has_value());

    tracing::ValidatedTraceDaemonConfig copied{*validated_default};
    auto mutated = config;
    mutated.drain_interval_ms = 999U;
    NX_CHECK(copied.drain_interval_ms() == config.drain_interval_ms);
    static_assert(!std::is_default_constructible_v<tracing::ValidatedTraceDaemonConfig>);
}

void test_validated_daemon_loading() {
    // @scenario tracing/config-api#Trace daemon loads validated config
    const nlohmann::json document{{"service_name", "Nexigen/Test/TracedValidated"},
                                  {"drain_interval_ms", 15U},
                                  {"dump_directory", "/tmp/nexigen_validated_daemon"},
                                  {"max_dump_files", 4U}};
    TraceDaemonDraft raw{};
    tracing::from_json(document, raw);
    const auto validated = tracing::make_validated_trace_daemon_config(raw);
    NX_CHECK(validated.has_value());
    if (validated) {
        NX_CHECK(validated->service_name() == "Nexigen/Test/TracedValidated");
        NX_CHECK(validated->drain_interval_ms() == 15U);
        NX_CHECK(validated->dump_directory() == "/tmp/nexigen_validated_daemon");
    }
    const nlohmann::json invalid_document{{"service_name", ""},
                                          {"dump_directory", "/tmp/nexigen_invalid"}};
    const auto rejected = tracing::ValidatedTraceDaemonConfig::from_json(invalid_document);
    NX_CHECK(!rejected.has_value());
    if (!rejected.has_value()) {
        NX_CHECK(rejected.error() == core::ErrorCode::InvalidArgument);
    }
}

void test_ring() {
    tdetail::SpanRing ring{4U};
    NX_CHECK(ring.capacity() == 4U);
    NX_CHECK(ring.count() == 0U);
    NX_CHECK(ring.empty());

    for (std::uint64_t i = 0; i < 6U; ++i) {
        ring.push(make_frame(i, 1000U + i, "ring"));
    }
    // @scenario tracing/trace-daemon#Capacity is enforced with oldest eviction
    NX_CHECK(ring.count() == 4U);
    NX_CHECK(ring.overwritten() == 2U);
    NX_CHECK(ring.at(0U).sequence == 2U);
    NX_CHECK(ring.at(3U).sequence == 5U);

    ring.clear();
    NX_CHECK(ring.count() == 0U);
    NX_CHECK(ring.overwritten() == 2U); // cumulative counter survives clear

    ring.push(make_frame(9U, 9000U, "after_clear"));
    NX_CHECK(ring.count() == 1U);
    NX_CHECK(ring.at(0U).sequence == 9U);

    // Move leaves the source empty and safe to reuse; a moved-from ring must
    // never retain capacity with a null slot buffer.
    auto take_ring = [](tdetail::SpanRing& from) noexcept {
        return tdetail::SpanRing(std::move(from));
    };
    auto assign_ring = [](tdetail::SpanRing& destination, tdetail::SpanRing& origin) noexcept {
        destination = std::move(origin);
    };
    tdetail::SpanRing source{2U};
    source.push(make_frame(11U, 11'000U, "source"));
    tdetail::SpanRing moved = take_ring(source);
    NX_CHECK(source.capacity() == 0U);
    NX_CHECK(source.empty());
    source.push(make_frame(12U, 12'000U, "moved-from")); // no-op, not null deref
    NX_CHECK(source.empty());
    NX_CHECK(moved.count() == 1U);
    NX_CHECK(moved.at(0U).sequence == 11U);

    tdetail::SpanRing target{1U};
    assign_ring(target, moved);
    NX_CHECK(moved.capacity() == 0U);
    NX_CHECK(target.count() == 1U);
    NX_CHECK(target.at(0U).sequence == 11U);

    // Per-push allocation freedom: the ring's storage exists before this window.
    const std::size_t before = arena_used();
    for (std::uint64_t i = 0; i < 1000U; ++i) {
        ring.push(make_frame(i, i, "alloc"));
    }
    // @scenario tracing/trace-daemon#Pushing allocates nothing
    NX_CHECK(arena_used() == before);
}

void test_dump() {
    static_assert(sizeof(tdetail::TraceDumpHeader) == 96U);
    static_assert(alignof(tdetail::TraceDumpHeader) == 8U);
    static_assert(offsetof(tdetail::TraceDumpHeader, trigger_group) == 48U);
    static_assert(offsetof(tdetail::TraceDumpHeader, trigger_ts_ns) == 80U);

    const std::string dir = make_dir("dump");
    const std::string path = dir + "/incident_trace_20260101T000000Z.nxtr";

    tdetail::SpanRing ring{4U};
    for (std::uint64_t i = 0; i < 4U; ++i) {
        ring.push(make_frame(i, 1000U + i * 100U, "dump"));
    }
    NX_CHECK(tdetail::write_trace_dump(path, ring, "ADAS_FG", 777U, true).has_value());

    tdetail::TraceDumpHeader header{};
    std::vector<SpanFrame> frames;
    NX_CHECK(read_dump(path, header, frames));
    // @scenario tracing/trace-daemon#Header describes the retained window
    NX_CHECK(header.flags == 1U);
    NX_CHECK(header.frame_count == 4U);
    NX_CHECK(header.first_start_ns == 1000U);
    NX_CHECK(header.last_end_ns == 1350U);
    NX_CHECK(header.ring_overwrites == 0U);
    NX_CHECK(std::string_view{header.trigger_group} == "ADAS_FG");
    NX_CHECK(header.trigger_ts_ns == 777U);
    NX_CHECK(header.boot_token == nexigen::chrono::current_boot_token());
    NX_CHECK(frames.size() == 4U);
    // @scenario tracing/trace-daemon#Snapshot order is chronological
    for (std::size_t i = 0; i < frames.size(); ++i) {
        NX_CHECK(frames[i].sequence == i);
        NX_CHECK(frames[i].start_ns == 1000U + i * 100U);
        NX_CHECK(frames[i].name_view() == "dump");
        NX_CHECK(frames[i].app_id_text() == "TEST");
    }

    // @scenario tracing/trace-daemon#Frames round-trip through the file
    {
        tdetail::SpanRing roundtrip_ring{2U};
        std::array<SpanFrame, 2> originals{make_frame(10U, 2000U, "rt-a"),
                                           make_frame(11U, 2100U, "rt-b")};
        originals[0].kind = tracing::SpanKind::Client;
        originals[0].status = tracing::SpanStatus::Error;
        originals[0].attribute_count = 1U;
        static_cast<void>(originals[0].attributes[0].store("k", std::int64_t{7}));
        for (const SpanFrame& frame : originals) {
            roundtrip_ring.push(frame);
        }
        const std::string rt_path = dir + "/incident_trace_rt.nxtr";
        NX_CHECK(tdetail::write_trace_dump(rt_path, roundtrip_ring, "RT", 9U).has_value());
        tdetail::TraceDumpHeader rt_header{};
        std::vector<SpanFrame> rt_frames;
        NX_CHECK(read_dump(rt_path, rt_header, rt_frames));
        NX_CHECK(rt_frames.size() == originals.size());
        if (rt_frames.size() == originals.size()) {
            for (std::size_t i = 0; i < originals.size(); ++i) {
                NX_CHECK(std::memcmp(&rt_frames[i], &originals[i], sizeof(SpanFrame)) == 0);
            }
        }
    }

    // Unknown magic/version must be detectable, not silently interpreted.
    const std::string corrupt_magic = dir + "/corrupt_magic.nxtr";
    const std::string corrupt_version = dir + "/corrupt_version.nxtr";
    {
        std::ifstream in(path.c_str(), std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::string magic_bad = bytes;
        magic_bad[0] = 'X';
        std::ofstream(corrupt_magic.c_str(), std::ios::binary)
            .write(magic_bad.data(), static_cast<std::streamsize>(magic_bad.size()));
        std::string version_bad = bytes;
        version_bad[8] = 99;
        std::ofstream(corrupt_version.c_str(), std::ios::binary)
            .write(version_bad.data(), static_cast<std::streamsize>(version_bad.size()));
    }
    tdetail::TraceDumpHeader ignored_header{};
    std::vector<SpanFrame> ignored_frames;
    // @scenario tracing/trace-daemon#Unknown format is detectable
    NX_CHECK(!read_dump(corrupt_magic, ignored_header, ignored_frames));
    NX_CHECK(!read_dump(corrupt_version, ignored_header, ignored_frames));

    // A failed write leaves neither the final file nor its temp.
    const std::string missing = dir + "/missing/incident_trace_x.nxtr";
    NX_CHECK(!tdetail::write_trace_dump(missing, ring, "X", 1U).has_value());
    NX_CHECK(::access(missing.c_str(), F_OK) != 0);
    NX_CHECK(::access((missing + ".tmp").c_str(), F_OK) != 0);
}

void test_naming_and_pruning() {
    const std::string dir = make_dir("retention");
    const std::string nested = dir + "/a/b/c";
    NX_CHECK(tdetail::create_directories(nested).has_value());
    NX_CHECK(std::filesystem::is_directory(nested));

    const std::string early = tdetail::snapshot_file_name(1'000'000'000'000'000'000LL, 0U);
    const std::string later = tdetail::snapshot_file_name(2'000'000'000'000'000'000LL, 0U);
    NX_CHECK(early < later);
    NX_CHECK(tdetail::snapshot_file_name(1'000'000'000'000'000'000LL, 0U) !=
             tdetail::snapshot_file_name(1'000'000'000'000'000'000LL, 1U));
    NX_CHECK(early.rfind("incident_trace_", 0) == 0);
    NX_CHECK(early.substr(early.size() - 5) == ".nxtr");

    const std::array<const char*, 5> names{
        "incident_trace_20260101T000000Z.nxtr", "incident_trace_20260102T000000Z.nxtr",
        "incident_trace_20260103T000000Z.nxtr", "incident_trace_20260104T000000Z.nxtr",
        "incident_trace_20260105T000000Z.nxtr"};
    for (const char* name : names) {
        std::ofstream file((dir + "/" + name).c_str(), std::ios::binary);
        file.put('\0');
    }
    std::ofstream((dir + "/unrelated.txt").c_str(), std::ios::binary).put('\0');

    // @scenario tracing/trace-daemon#Old snapshots are pruned
    NX_CHECK(tdetail::prune_dumps(dir, 3U) == 2U);
    NX_CHECK(!std::filesystem::exists(dir + "/" + names[0]));
    NX_CHECK(!std::filesystem::exists(dir + "/" + names[1]));
    NX_CHECK(std::filesystem::exists(dir + "/" + names[2]));

    // Parent traversal is rejected before any directory is created.
    // @scenario tracing/trace-daemon#Parent traversal is rejected
    const std::string traversal =
        "/tmp/nexigen-traversal-" + std::to_string(static_cast<long>(::getpid())) + "/../x";
    NX_CHECK(!tdetail::create_directories(traversal).has_value());
    const core::Status traversal_status = tdetail::create_directories(traversal);
    NX_CHECK(!traversal_status.has_value());
    NX_CHECK(traversal_status.error() == core::ErrorCode::InvalidArgument);
    const std::string traversal_parent = traversal.substr(0U, traversal.find("/.."));
    NX_CHECK(!std::filesystem::exists(traversal_parent));

    // Collision suffixes sort numerically: -10 is newer than -2 and survives.
    // @scenario tracing/trace-daemon#Collision suffixes sort numerically
    const std::string collision_dir = make_dir("retention-collision");
    const std::string old_collision = collision_dir + "/incident_trace_20260101T000000Z-2.nxtr";
    const std::string new_collision = collision_dir + "/incident_trace_20260101T000000Z-10.nxtr";
    for (const std::string& path : {old_collision, new_collision}) {
        std::ofstream(path.c_str(), std::ios::binary).put('\0');
    }
    NX_CHECK(tdetail::prune_dumps(collision_dir, 1U) == 1U);
    NX_CHECK(!std::filesystem::exists(old_collision));
    NX_CHECK(std::filesystem::exists(new_collision));
    NX_CHECK(std::filesystem::exists(dir + "/" + names[3]));
    NX_CHECK(std::filesystem::exists(dir + "/" + names[4]));
    NX_CHECK(std::filesystem::exists(dir + "/unrelated.txt"));
    NX_CHECK(count_dumps(dir) == 3U);
}

struct E2eContext {
    TraceDaemonDraft config{};
    std::string dir{};
};

E2eContext make_e2e_context(const char* tag, bool trigger) {
    E2eContext context{};
    context.dir = make_dir(tag);
    context.config.service_name = unique_name("Nexigen/Test/TracedSpans");
    context.config.recovery_service_name = unique_name("Nexigen/Test/TracedRecovery");
    context.config.recovery_event_name = unique_name("Nexigen/Test/TracedEvent");
    context.config.subscriber_max_buffer_depth = 64U;
    context.config.drain_interval_ms = 10U;
    context.config.ring_capacity_records = 8U;
    context.config.dump_directory = context.dir;
    context.config.max_dump_files = 3U;
    context.config.trigger_on_recovery = trigger;
    context.config.app_name = unique_name("TRCD");
    return context;
}

bool wait_for(tdetail::TraceDaemonSession& session, const std::function<bool()>& predicate,
              int attempts = 200) {
    for (int i = 0; i < attempts; ++i) {
        if (predicate()) {
            return true;
        }
        if (!session.wait_and_process().has_value()) {
            return false;
        }
    }
    return predicate();
}

bool publish_recovery(com::Publisher<nexigen::contracts::RecoveryNotification>& publisher,
                      com::EventNotifier& notifier, const char* group) {
    nexigen::contracts::RecoveryNotification notification{};
    std::snprintf(notification.function_group, sizeof(notification.function_group), "%s", group);
    auto loaned = publisher.loan_uninit();
    if (!loaned.has_value()) {
        return false;
    }
    auto sample = loaned->write_payload(notification);
    if (!publisher.send(std::move(sample)).has_value()) {
        return false;
    }
    return notifier.notify().has_value();
}

void test_session_rejects_unknown_version() {
    E2eContext context = make_e2e_context("badver", false);

    auto test_node = com::Node::create();
    NX_CHECK(test_node.has_value());
    if (!test_node.has_value()) {
        return;
    }

    tdetail::TraceDaemonSession session{context.config};
    NX_CHECK(session.start().has_value());
    if (!session.started()) {
        return;
    }

    const auto service = com::ServiceName::create(context.config.service_name.c_str());
    NX_CHECK(service.has_value());
    if (!service.has_value()) {
        session.stop();
        return;
    }
    auto publisher = com::Publisher<SpanFrame, com::TransportHeader>::create(*test_node, *service);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        session.stop();
        return;
    }

    const auto event_name =
        com::ServiceName::create((context.config.service_name + "Event").c_str());
    NX_CHECK(event_name.has_value());
    auto notifier = event_name
                        ? com::EventNotifier::create(*test_node, *event_name)
                        : com::Result<com::EventNotifier>{std::unexpected(com::Error::Unknown)};

    SpanFrame frame = make_frame(1U, 1000U, "bad version");
    frame.version = 1U;
    com::TransportHeader header{};
    std::memcpy(header.app_id, "BADV", 4U);
    header.pid = static_cast<std::uint32_t>(::getpid());
    header.sequence = 1U;
    NX_CHECK(publisher->send_copy(frame, header).has_value());
    if (notifier.has_value()) {
        static_cast<void>(notifier->notify());
    }

    for (int i = 0; i < 20; ++i) {
        if (!session.wait_and_process().has_value()) {
            break;
        }
    }
    // @scenario tracing/com-trace-sink#Version two is required
    NX_CHECK(session.spans_received() == 0U);
    NX_CHECK(session.ring()->count() == 0U);

    session.stop();
}

bool receive_running_phase(
    com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>& subscriber) {
    for (int attempt = 0; attempt < 50; ++attempt) {
        auto received = subscriber.receive();
        if (received.has_value() && received->has_value() &&
            (*received)->payload().phase == nexigen::contracts::ApplicationPhase::Running) {
            return true;
        }
    }
    return false;
}

void test_session_e2e() {
    E2eContext context = make_e2e_context("e2e", true);
    const TraceDaemonDraft& config = context.config;

    auto test_node = com::Node::create();
    NX_CHECK(test_node.has_value());
    if (!test_node.has_value()) {
        return;
    }

    const auto readiness_name =
        com::ServiceName::create(("Nexigen/EM/State/" + config.app_name).c_str());
    NX_CHECK(readiness_name.has_value());
    auto readiness = com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>::create(
        *test_node, *readiness_name);
    NX_CHECK(readiness.has_value());

    tdetail::TraceDaemonSession session{config};
    NX_CHECK(session.start().has_value());
    NX_CHECK(session.started());
    NX_CHECK(session.ring() != nullptr);
    NX_CHECK(session.ring()->capacity() == config.ring_capacity_records);
    NX_CHECK(session.to_string().find(config.service_name) != std::string::npos);
    const auto second_start = session.start();
    NX_CHECK(!second_start.has_value() && second_start.error() == core::ErrorCode::Conflict);

    if (readiness.has_value()) {
        // @scenario tracing/trace-daemon#Readiness is reported after initialization
        NX_CHECK(receive_running_phase(*readiness));
    }

    tracing::TraceSinkDraft sink_config{};
    sink_config.service_name = config.service_name;
    sink_config.app_id = nexigen::core::AppId::from_literal("TEST");
    sink_config.subscriber_max_buffer_depth = config.subscriber_max_buffer_depth;
    tracing::ComTraceSink sink{sink_config, &*test_node};
    NX_CHECK(sink.start().has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    for (std::uint64_t i = 0; i < 3U; ++i) {
        NX_CHECK(sink.on_event(make_record(i)).has_value());
    }
    NX_CHECK(wait_for(session, [&]() { return session.ring()->count() == 3U; }));
    if (session.ring()->count() == 3U) {
        for (std::size_t i = 0; i < 3U; ++i) {
            NX_CHECK(session.ring()->at(i).sequence == i);
            NX_CHECK(session.ring()->at(i).name_view() ==
                     std::string_view{"record_" + std::to_string(i)});
        }
    }
    NX_CHECK(session.spans_received() == 3U);

    const auto recovery_name = com::ServiceName::create(config.recovery_service_name.c_str());
    const auto event_name = com::ServiceName::create(config.recovery_event_name.c_str());
    NX_CHECK(recovery_name.has_value() && event_name.has_value());
    auto recovery_publisher = com::Publisher<nexigen::contracts::RecoveryNotification>::create(
        *test_node, *recovery_name);
    auto event_notifier = com::EventNotifier::create(*test_node, *event_name);
    NX_CHECK(recovery_publisher.has_value() && event_notifier.has_value());
    if (!recovery_publisher.has_value() || !event_notifier.has_value()) {
        session.stop();
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // @scenario tracing/trace-daemon#Notification produces a snapshot
    NX_CHECK(publish_recovery(*recovery_publisher, *event_notifier, "ADAS_FG"));
    NX_CHECK(wait_for(session, [&]() { return session.dumps_written() == 1U; }));
    NX_CHECK(session.ring()->count() == 0U);
    NX_CHECK(session.last_dump_path().rfind(context.dir, 0) == 0);

    tdetail::TraceDumpHeader header{};
    std::vector<SpanFrame> frames;
    NX_CHECK(read_dump(session.last_dump_path(), header, frames));
    NX_CHECK(std::string_view{header.trigger_group} == "ADAS_FG");
    NX_CHECK(header.frame_count == 3U);
    NX_CHECK(frames.size() == 3U);

    // The snapshot name is the published-base UTC of the trigger instant.
    // @scenario tracing/trace-daemon#Attached base names the snapshot
    const auto dump_utc = nexigen::chrono::TimeBaseClock::utc_from_canonical(
        static_cast<std::int64_t>(header.trigger_ts_ns));
    NX_CHECK(dump_utc.has_value());
    if (dump_utc) {
        const std::string expected_name = tdetail::snapshot_file_name(*dump_utc, 0U);
        const std::string actual_name =
            std::filesystem::path(session.last_dump_path()).filename().string();
        NX_CHECK(actual_name == expected_name);
    }

    // Coalescing: two notifications before one wake-up produce one snapshot,
    // naming the last group; a header-only snapshot is valid (ring is empty).
    // @scenario tracing/trace-daemon#Notifications in one wake-up coalesce
    NX_CHECK(publish_recovery(*recovery_publisher, *event_notifier, "G1"));
    NX_CHECK(publish_recovery(*recovery_publisher, *event_notifier, "G2"));
    NX_CHECK(wait_for(session, [&]() { return session.dumps_written() == 2U; }));
    NX_CHECK(session.triggers() == 2U);
    tdetail::TraceDumpHeader coalesced{};
    std::vector<SpanFrame> coalesced_frames;
    NX_CHECK(read_dump(session.last_dump_path(), coalesced, coalesced_frames));
    NX_CHECK(std::string_view{coalesced.trigger_group} == "G2");
    NX_CHECK(coalesced.frame_count == 0U);

    const std::uint32_t files_before_stop = count_dumps(context.dir);
    // @scenario tracing/trace-daemon#Graceful stop does not write a snapshot
    session.stop();
    NX_CHECK(!session.started());
    NX_CHECK(count_dumps(context.dir) == files_before_stop);
    session.stop(); // idempotent
}

void test_trigger_disabled() {
    E2eContext context = make_e2e_context("disabled", false);
    const TraceDaemonDraft& config = context.config;

    auto test_node = com::Node::create();
    NX_CHECK(test_node.has_value());
    if (!test_node.has_value()) {
        return;
    }
    tdetail::TraceDaemonSession session{config};
    NX_CHECK(session.start().has_value());

    const auto recovery_name = com::ServiceName::create(config.recovery_service_name.c_str());
    const auto event_name = com::ServiceName::create(config.recovery_event_name.c_str());
    NX_CHECK(recovery_name.has_value() && event_name.has_value());
    auto publisher = com::Publisher<nexigen::contracts::RecoveryNotification>::create(
        *test_node, *recovery_name);
    auto notifier = com::EventNotifier::create(*test_node, *event_name);
    NX_CHECK(publisher.has_value() && notifier.has_value());
    if (!publisher.has_value() || !notifier.has_value()) {
        session.stop();
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    // @scenario tracing/trace-daemon#Disabled triggers write nothing
    NX_CHECK(publish_recovery(*publisher, *notifier, "IGNORED"));
    for (int i = 0; i < 10; ++i) {
        NX_CHECK(session.wait_and_process().has_value());
    }
    NX_CHECK(session.dumps_written() == 0U);
    NX_CHECK(count_dumps(context.dir) == 0U);
    tracing::TraceSinkDraft sink_config{};
    sink_config.service_name = config.service_name;
    sink_config.app_id = nexigen::core::AppId::from_literal("TEST");
    sink_config.subscriber_max_buffer_depth = config.subscriber_max_buffer_depth;
    tracing::ComTraceSink sink{sink_config, &*test_node};
    NX_CHECK(sink.start().has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(sink.on_event(make_record(0)).has_value());
    NX_CHECK(wait_for(session, [&]() { return session.ring()->count() == 1U; }));
    NX_CHECK(session.dumps_written() == 0U);
    NX_CHECK(count_dumps(context.dir) == 0U);
    session.stop();
}

void test_mlock_best_effort() {
    // Lower the memlock limit and probe whether the kernel denies mlockall in
    // this environment. Root/CAP_IPC_LOCK may bypass the limit; the guarantee
    // under test is that a denial does not abort startup.
    rlimit original{};
    NX_CHECK(::getrlimit(RLIMIT_MEMLOCK, &original) == 0);
    rlimit limit{};
    limit.rlim_cur = 0U;
    limit.rlim_max = 0U;
    const bool lowered = ::setrlimit(RLIMIT_MEMLOCK, &limit) == 0;
    const bool denied = ::mlockall(MCL_CURRENT) != 0;
    if (!lowered || !denied) {
        static_cast<void>(::setrlimit(RLIMIT_MEMLOCK, &original));
        return; // privileged environment: cannot exercise the denial path
    }

    E2eContext context = make_e2e_context("mlock", true);
    tdetail::TraceDaemonSession session{context.config};
    NX_CHECK(session.start().has_value());
    NX_CHECK(session.mlock_failed());
    session.stop();
    static_cast<void>(::setrlimit(RLIMIT_MEMLOCK, &original));
}

void test_mlock_failure_reports_stderr() {
    rlimit original{};
    NX_CHECK(::getrlimit(RLIMIT_MEMLOCK, &original) == 0);
    rlimit limit{};
    limit.rlim_cur = 0U;
    limit.rlim_max = 0U;
    const bool lowered = ::setrlimit(RLIMIT_MEMLOCK, &limit) == 0;
    const bool denied = ::mlockall(MCL_CURRENT) != 0;
    if (!lowered || !denied) {
        static_cast<void>(::setrlimit(RLIMIT_MEMLOCK, &original));
        return;
    }
    int pipe_fds[2] = {-1, -1};
    NX_CHECK(::pipe(pipe_fds) == 0);
    const int saved_stderr = ::dup(STDERR_FILENO);
    NX_CHECK(saved_stderr >= 0);
    NX_CHECK(::dup2(pipe_fds[1], STDERR_FILENO) >= 0);
    // @scenario tracing/trace-daemon#Memory locking failure is non-fatal
    E2eContext context = make_e2e_context("mlock-stderr", true);
    tdetail::TraceDaemonSession session{context.config};
    const core::Status started = session.start();
    std::fflush(stderr);
    NX_CHECK(::dup2(saved_stderr, STDERR_FILENO) >= 0);
    static_cast<void>(::close(saved_stderr));
    static_cast<void>(::close(pipe_fds[1]));
    std::string output;
    char buffer[512];
    for (;;) {
        const ssize_t got = ::read(pipe_fds[0], buffer, sizeof buffer);
        if (got <= 0) {
            break;
        }
        output.append(buffer, static_cast<std::size_t>(got));
    }
    static_cast<void>(::close(pipe_fds[0]));
    NX_CHECK(started.has_value());
    NX_CHECK(session.mlock_failed());
    NX_CHECK(output.find("mlockall failed") != std::string::npos);
    session.stop();
    static_cast<void>(::setrlimit(RLIMIT_MEMLOCK, &original));
}

long process_locked_kb() {
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmLck:", 0) == 0) {
            return std::strtol(line.c_str() + 6, nullptr, 10);
        }
    }
    return -1L;
}

void test_session_mlock_rollback() {
    // Only meaningful when the environment permits mlockall; otherwise the
    // failure path is already covered by test_mlock_best_effort.
    if (::mlockall(MCL_CURRENT | MCL_FUTURE) != 0) {
        return;
    }
    static_cast<void>(::munlockall());
    const long before = process_locked_kb();
    NX_CHECK(before >= 0L);

    nexigen::chrono::TimeBaseClock::detach();
    E2eContext context = make_e2e_context("mlock-rollback", true);
    context.config.time_base_segment_name = "/nexigen-missing-timebase-" +
                                            std::to_string(static_cast<long>(::getpid())) +
                                            "-mlock-rollback";
    tdetail::TraceDaemonSession session{context.config};
    const core::Status started = session.start();
    NX_CHECK(!started.has_value());
    NX_CHECK(!session.started());
    // @scenario tracing/trace-daemon#Startup failure releases a successful memory lock
    NX_CHECK(!session.mlock_failed()); // mlockall succeeded and rollback ran
    NX_CHECK(process_locked_kb() <= before);
    session.stop();
    nexigen::tests::install_test_time_base("trace-daemon");
}

void test_published_frames_reach_ring_within_interval() {
    // @scenario tracing/trace-daemon#Published frames reach the ring within one interval
    E2eContext context = make_e2e_context("drain-interval", false);
    context.config.drain_interval_ms = 20U;
    auto test_node = com::Node::create();
    NX_CHECK(test_node.has_value());
    if (!test_node.has_value()) {
        return;
    }
    tdetail::TraceDaemonSession session{context.config};
    NX_CHECK(session.start().has_value());
    if (!session.started()) {
        return;
    }
    tracing::TraceSinkDraft sink_config{};
    sink_config.service_name = context.config.service_name;
    sink_config.app_id = nexigen::core::AppId::from_literal("TEST");
    sink_config.subscriber_max_buffer_depth = context.config.subscriber_max_buffer_depth;
    tracing::ComTraceSink sink{sink_config, &*test_node};
    NX_CHECK(sink.start().has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(sink.on_event(make_record(0)).has_value());
    NX_CHECK(sink.on_event(make_record(1)).has_value());
    NX_CHECK(session.wait_and_process().has_value());
    if (session.ring()->count() < 2U) {
        NX_CHECK(session.wait_and_process().has_value());
    }
    NX_CHECK(session.ring()->count() == 2U);
    if (session.ring()->count() == 2U) {
        NX_CHECK(session.ring()->at(0U).name_view() == "record_0");
        NX_CHECK(session.ring()->at(1U).name_view() == "record_1");
        NX_CHECK(session.ring()->at(0U).sequence < session.ring()->at(1U).sequence);
    }
    NX_CHECK(session.dumps_written() == 0U);
    session.stop();
}

void test_idle_daemon_blocks() {
    // @scenario tracing/trace-daemon#Idle daemon blocks instead of polling
    E2eContext context = make_e2e_context("idle", false);
    context.config.drain_interval_ms = 200U;
    tdetail::TraceDaemonSession session{context.config};
    NX_CHECK(session.start().has_value());
    if (!session.started()) {
        return;
    }
    const std::uint32_t dumps_before = count_dumps(context.dir);
    struct timespec cpu_start{};
    struct timespec cpu_end{};
    NX_CHECK(::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu_start) == 0);
    const auto wall_start = std::chrono::steady_clock::now();
    NX_CHECK(session.wait_and_process().has_value());
    const auto wall_end = std::chrono::steady_clock::now();
    NX_CHECK(::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu_end) == 0);
    const std::int64_t wall_ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(wall_end - wall_start).count();
    const std::int64_t cpu_ns = (cpu_end.tv_sec - cpu_start.tv_sec) * 1'000'000'000LL +
                                (cpu_end.tv_nsec - cpu_start.tv_nsec);
    NX_CHECK(wall_ns >= 150'000'000LL);
    NX_CHECK(cpu_ns < wall_ns / 2);
    NX_CHECK(count_dumps(context.dir) == dumps_before);
    NX_CHECK(session.dumps_written() == 0U);
    session.stop();
}

void test_failed_write_contained() {
    // @scenario tracing/trace-daemon#A failed write is contained
    E2eContext context = make_e2e_context("failed-write", true);
    auto test_node = com::Node::create();
    NX_CHECK(test_node.has_value());
    if (!test_node.has_value()) {
        return;
    }
    tdetail::TraceDaemonSession session{context.config};
    NX_CHECK(session.start().has_value());
    if (!session.started()) {
        return;
    }
    tracing::TraceSinkDraft sink_config{};
    sink_config.service_name = context.config.service_name;
    sink_config.app_id = nexigen::core::AppId::from_literal("TEST");
    sink_config.subscriber_max_buffer_depth = context.config.subscriber_max_buffer_depth;
    tracing::ComTraceSink sink{sink_config, &*test_node};
    NX_CHECK(sink.start().has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(sink.on_event(make_record(0)).has_value());
    NX_CHECK(sink.on_event(make_record(1)).has_value());
    NX_CHECK(wait_for(session, [&]() { return session.ring()->count() == 2U; }));
    NX_CHECK(session.ring()->count() == 2U);

    const std::string backup = context.dir + ".bak";
    std::error_code error;
    std::filesystem::remove_all(backup, error);
    NX_CHECK(::rename(context.dir.c_str(), backup.c_str()) == 0);
    {
        std::ofstream blocker(context.dir.c_str(), std::ios::binary);
        blocker.put('x');
        NX_CHECK(blocker.good());
    }
    const auto recovery_name =
        com::ServiceName::create(context.config.recovery_service_name.c_str());
    const auto event_name = com::ServiceName::create(context.config.recovery_event_name.c_str());
    NX_CHECK(recovery_name.has_value() && event_name.has_value());
    if (!recovery_name.has_value() || !event_name.has_value()) {
        session.stop();
        return;
    }
    auto publisher = com::Publisher<nexigen::contracts::RecoveryNotification>::create(
        *test_node, *recovery_name);
    auto notifier = com::EventNotifier::create(*test_node, *event_name);
    NX_CHECK(publisher.has_value() && notifier.has_value());
    if (!publisher.has_value() || !notifier.has_value()) {
        session.stop();
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(publish_recovery(*publisher, *notifier, "WRITE_FAIL"));
    NX_CHECK(wait_for(session, [&]() { return session.dump_failures() >= 1U; }));
    NX_CHECK(session.dumps_written() == 0U);
    NX_CHECK(session.dump_failures() == 1U);
    NX_CHECK(count_dumps(backup) == 0U);
    NX_CHECK(session.ring()->count() == 2U);
    NX_CHECK(sink.on_event(make_record(2)).has_value());
    NX_CHECK(wait_for(session, [&]() { return session.ring()->count() == 3U; }));
    NX_CHECK(session.dump_failures() == 1U);
    NX_CHECK(std::filesystem::remove(context.dir, error));
    NX_CHECK(::rename(backup.c_str(), context.dir.c_str()) == 0);
    NX_CHECK(count_dumps(context.dir) == 0U);
    session.stop();
}

void test_trace_dump_complexity() {
    const std::filesystem::path root = trace_daemon_test_root();
    NX_CHECK(std::filesystem::exists(root / "include/nexigen/tracing/detail/trace_dump.hpp"));
    const bool lizard_available = std::system("command -v lizard >/dev/null 2>&1") == 0;
    if (lizard_available) {
        const std::string check =
            "python3 '" + (root / "cmake/check_complexity.py").string() + "' --threshold 12 '" +
            (root / "include/nexigen/tracing/detail/trace_dump.hpp").string() + "' >/dev/null 2>&1";
        // @scenario tracing/trace-daemon#Post-refactor lizard report
        NX_CHECK(std::system(check.c_str()) == 0);
    }
}

} // namespace

void test_session_uses_configured_time_base_name() {
    const std::string name = "/nexigen-timebase-configured-" +
                             std::to_string(static_cast<long>(::getpid())) + "-session";
    auto segment = nexigen::tests::create_test_time_base(name);
    NX_CHECK(segment.has_value());
    if (!segment.has_value()) {
        return;
    }
    nexigen::chrono::TimeBaseClock::detach();
    E2eContext context = make_e2e_context("configured-base", true);
    context.config.time_base_segment_name = name;
    tdetail::TraceDaemonSession session{context.config};
    g_realtime_reads.store(0, std::memory_order_relaxed);
    const core::Status started = session.start();
    NX_CHECK(started.has_value());
    NX_CHECK(session.started());
    // @scenario tracing/trace-daemon#No wall-clock sample is taken at startup
    NX_CHECK(g_realtime_reads.load() == 0);
    session.stop();
    nexigen::chrono::TimeBaseClock::detach();
    nexigen::tests::install_test_time_base("trace-daemon");
}

void test_session_start_failures() {
    // wait_and_process() before start is NotInitialized.
    {
        tdetail::TraceDaemonSession session{TraceDaemonDraft{}};
        const core::Status waited = session.wait_and_process();
        NX_CHECK(!waited.has_value());
        NX_CHECK(waited.error() == core::ErrorCode::NotInitialized);
    }

    // Unwritable dump directory: startup fails before any port exists.
    {
        E2eContext context = make_e2e_context("bad-dump-dir", false);
        context.config.dump_directory =
            "/proc/nexigen-traced-" + std::to_string(static_cast<long>(::getpid()));
        tdetail::TraceDaemonSession session{context.config};
        const core::Status started = session.start();
        NX_CHECK(!started.has_value());
        NX_CHECK(!session.started());
        NX_CHECK(session.ring() == nullptr);
        session.stop();
    }

    // Invalid span service name reaches ServiceName::create().
    {
        E2eContext context = make_e2e_context("bad-span-name", false);
        context.config.service_name = "iox2://reserved";
        tdetail::TraceDaemonSession session{context.config};
        const core::Status started = session.start();
        NX_CHECK(!started.has_value());
        NX_CHECK(!session.started());
        NX_CHECK(session.ring() == nullptr);
        session.stop();
    }

    // Invalid daemon config is rejected by validation before any resource or
    // session can be constructed.
    {
        E2eContext context = make_e2e_context("invalid-config", false);
        context.config.service_name.clear();
        const auto invalid = context.config.build();
        NX_CHECK(!invalid.has_value());
        if (!invalid.has_value()) {
            NX_CHECK(invalid.error() == core::ErrorCode::InvalidArgument);
        }
    }

    // Invalid recovery event name reaches the waitset/event-listener path.
    {
        E2eContext context = make_e2e_context("bad-event-name", false);
        context.config.recovery_event_name = "iox2://reserved";
        tdetail::TraceDaemonSession session{context.config};
        const core::Status started = session.start();
        NX_CHECK(!started.has_value());
        NX_CHECK(!session.started());
        NX_CHECK(session.ring() == nullptr);
        session.stop();
    }
}

void test_session_requires_time_base() {
    nexigen::chrono::TimeBaseClock::detach();
    E2eContext context = make_e2e_context("requires-base", true);
    context.config.time_base_segment_name = "/nexigen-missing-timebase-" +
                                            std::to_string(static_cast<long>(::getpid())) +
                                            "-requires-base";
    tdetail::TraceDaemonSession session{context.config};
    g_realtime_reads.store(0, std::memory_order_relaxed);
    // @scenario tracing/trace-daemon#Startup requires a published base
    const core::Status started = session.start();
    NX_CHECK(!started.has_value());
    NX_CHECK(started.error() == core::ErrorCode::NotFound);
    NX_CHECK(!session.started());
    NX_CHECK(session.ring() == nullptr);    // startup rollback released the ring
    NX_CHECK(g_realtime_reads.load() == 0); // no startup wall-clock sample
    NX_CHECK(count_dumps(context.dir) == 0U);
    session.stop();
    nexigen::tests::install_test_time_base("trace-daemon");
}

// W2/W3: an unresolvable trigger fails the snapshot, counts a dump failure and
// never reads the wall clock.
void test_trigger_requires_base() {
    E2eContext context = make_e2e_context("trigger-no-base", true);
    auto test_node = com::Node::create();
    NX_CHECK(test_node.has_value());
    if (!test_node.has_value()) {
        return;
    }
    tdetail::TraceDaemonSession session{context.config};
    NX_CHECK(session.start().has_value());

    const auto recovery_name =
        com::ServiceName::create(context.config.recovery_service_name.c_str());
    const auto event_name = com::ServiceName::create(context.config.recovery_event_name.c_str());
    NX_CHECK(recovery_name.has_value() && event_name.has_value());
    if (!recovery_name.has_value() || !event_name.has_value()) {
        session.stop();
        return;
    }
    auto publisher = com::Publisher<nexigen::contracts::RecoveryNotification>::create(
        *test_node, *recovery_name);
    auto notifier = com::EventNotifier::create(*test_node, *event_name);
    NX_CHECK(publisher.has_value() && notifier.has_value());
    if (!publisher.has_value() || !notifier.has_value()) {
        session.stop();
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    nexigen::chrono::TimeBaseClock::detach();
    // @scenario tracing/trace-daemon#Trigger path never reads the wall clock
    g_realtime_reads.store(0, std::memory_order_relaxed);
    NX_CHECK(publish_recovery(*publisher, *notifier, "NOBASE_FG"));
    // @scenario tracing/trace-daemon#Unresolved trigger fails the snapshot
    NX_CHECK(wait_for(session, [&]() { return session.dump_failures() >= 1U; }));
    NX_CHECK(session.dumps_written() == 0U);
    NX_CHECK(count_dumps(context.dir) == 0U);
    NX_CHECK(g_realtime_reads.load() == 0);
    NX_CHECK(session.wait_and_process().has_value());

    nexigen::tests::install_test_time_base("trace-daemon");
    session.stop();
}

// Snapshot UTC resolution is covered end-to-end: `test_session_e2e` asserts the
// snapshot name equals the published-base UTC of the trigger instant, and
// `test_trigger_requires_base` asserts an unresolvable instant fails the dump
// without reading the wall clock. `resolve_snapshot_utc` is private to the
// session, so it has no standalone unit test.

int main() {
    nexigen::tests::install_test_time_base("trace-daemon");
    run_suite("trace_config", test_config);
    run_suite("validated_config", test_validated_daemon_loading);
    run_suite("span_ring", test_ring);
    run_suite("trace_dump", test_dump);
    run_suite("naming_retention", test_naming_and_pruning);
    run_suite("session_bad_version", test_session_rejects_unknown_version);
    run_suite("session_e2e", test_session_e2e);
    run_suite("trigger_disabled", test_trigger_disabled);
    run_suite("mlock_best_effort", test_mlock_best_effort);
    run_suite("mlock_rollback", test_session_mlock_rollback);
    run_suite("configured_time_base", test_session_uses_configured_time_base_name);
    run_suite("start_failures", test_session_start_failures);
    run_suite("requires_time_base", test_session_requires_time_base);
    run_suite("trigger_requires_base", test_trigger_requires_base);
    run_suite("drain_interval", test_published_frames_reach_ring_within_interval);
    run_suite("idle_blocks", test_idle_daemon_blocks);
    run_suite("failed_write_contained", test_failed_write_contained);
    run_suite("mlock_failure_stderr", test_mlock_failure_reports_stderr);
    run_suite("trace_dump_complexity", test_trace_dump_complexity);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
