// nexigen-export CLI regression suite (change add-recorder-raw-format).
//
// Writes a real raw session with the recorder library, then drives the actual
// `nexigen-export` binary as a child process and checks every subcommand's exit
// code and output: help/usage errors, list/inspect/info, JSONL (schema-driven
// and opaque), event-time ranges, multi-channel selection, Perfetto, elementary
// video + timestamp sidecar, format rejections (MP4/MKV/unknown), verify
// diagnostics (truncated tail and corrupted frame CRC), relocated-session
// decoding, and MCAP (enabled or explicitly rejected).
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/recorder/recorder_types.hpp>
#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/wire_types.hpp>
#include <nexigen/tracing/span_frame.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

std::string g_exporter;
std::string g_root;
std::string g_session;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

#define NX_CHECK_RUN(label, result, ...)                                                           \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d [%s] exit=%d\n  stdout=%s\n  stderr=%s\n", __FILE__,  \
                         __LINE__, label, (result).code, (result).out.c_str(),                     \
                         (result).err.c_str());                                                    \
        }                                                                                          \
    } while (false)

[[nodiscard]] std::string read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return {};
    }
    input.seekg(0, std::ios::end);
    const auto end = input.tellg();
    if (end <= 0) {
        return {};
    }
    std::string text(static_cast<std::size_t>(end), '\0');
    input.seekg(0, std::ios::beg);
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    return text;
}

[[nodiscard]] std::uint64_t file_size(const std::string& path) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    return error ? 0U : static_cast<std::uint64_t>(size);
}

[[nodiscard]] std::string temp_file(const char* tag) {
    std::string pattern = g_root + "/" + tag + "-XXXXXX";
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back('\0');
    const int fd = ::mkstemp(buffer.data());
    if (fd < 0) {
        return {};
    }
    static_cast<void>(::close(fd));
    return std::string(buffer.data());
}

struct Run {
    int code{-1};
    std::string out{};
    std::string err{};
};

/// @brief Run the converter with `args`, capturing merged output streams.
[[nodiscard]] Run run_exporter(const std::vector<std::string>& args) {
    const std::string out_path = temp_file("out");
    const std::string err_path = temp_file("err");
    Run result{};
    if (out_path.empty() || err_path.empty()) {
        return result;
    }
    std::vector<std::string> full{};
    full.reserve(args.size() + 1U);
    full.push_back(g_exporter);
    full.insert(full.end(), args.begin(), args.end());
    std::vector<char*> argv{};
    argv.reserve(full.size() + 1U);
    for (const auto& arg : full) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    const pid_t child = ::fork();
    if (child == 0) {
        const int out_fd = ::open(out_path.c_str(), O_WRONLY | O_TRUNC);
        const int err_fd = ::open(err_path.c_str(), O_WRONLY | O_TRUNC);
        if (out_fd >= 0) {
            static_cast<void>(::dup2(out_fd, STDOUT_FILENO));
        }
        if (err_fd >= 0) {
            static_cast<void>(::dup2(err_fd, STDERR_FILENO));
        }
        ::execv(g_exporter.c_str(), argv.data());
        ::_exit(127);
    }
    if (child < 0) {
        return result;
    }
    int status = 0;
    if (::waitpid(child, &status, 0) == child && WIFEXITED(status)) {
        result.code = WEXITSTATUS(status);
    }
    result.out = read_file(out_path);
    result.err = read_file(err_path);
    std::filesystem::remove(out_path);
    std::filesystem::remove(err_path);
    return result;
}

[[nodiscard]] nlohmann::json parse_json(const std::string& text) {
    return nlohmann::json::parse(text, nullptr, false);
}

[[nodiscard]] std::vector<nlohmann::json> parse_lines(const std::string& text) {
    std::vector<nlohmann::json> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const auto newline = text.find('\n', start);
        const auto length = newline == std::string::npos ? text.size() - start : newline - start;
        const std::string line = text.substr(start, length);
        if (!line.empty()) {
            auto parsed = parse_json(line);
            if (!parsed.is_discarded()) {
                lines.push_back(std::move(parsed));
            }
        }
        if (newline == std::string::npos) {
            break;
        }
        start = newline + 1U;
    }
    return lines;
}

[[nodiscard]] const nlohmann::json* find_entry(const nlohmann::json& array,
                                               std::uint32_t channel_id) {
    if (!array.is_array()) {
        return nullptr;
    }
    for (const auto& entry : array) {
        if (entry.is_object() && entry.value("channel_id", 0U) == channel_id) {
            return &entry;
        }
    }
    return nullptr;
}

[[nodiscard]] bool copy_tree(const std::string& from, const std::string& to) {
    std::error_code error;
    std::filesystem::remove_all(to, error);
    std::filesystem::copy(from, to,
                          std::filesystem::copy_options::recursive |
                              std::filesystem::copy_options::overwrite_existing,
                          error);
    return !error;
}

[[nodiscard]] bool write_json(const std::string& path, const nlohmann::json& value) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        return false;
    }
    out << value.dump(2) << '\n';
    return static_cast<bool>(out);
}

#if defined(NEXIGEN_HAS_MCAP)
[[nodiscard]] bool mcap_contains_u64(const std::string& bytes, std::uint64_t value) {
    std::string needle(sizeof(value), '\0');
    std::memcpy(needle.data(), &value, sizeof(value));
    return bytes.find(needle) != std::string::npos;
}
#endif

// Fixture --------------------------------------------------------------------

[[nodiscard]] std::vector<std::uint8_t> json_bytes(const std::string& text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

void put_u64(std::vector<std::byte>& bytes, std::size_t offset, std::uint64_t value) {
    for (std::size_t i = 0; i < 8U; ++i) {
        const auto shift = static_cast<unsigned>(i * 8U);
        const auto part = static_cast<std::uint8_t>((value >> shift) & 0xFFU);
        bytes[offset + i] = static_cast<std::byte>(part);
    }
}

[[nodiscard]] std::vector<std::byte> make_frame(std::size_t size, std::uint8_t seed) {
    std::vector<std::byte> frame(size);
    for (std::size_t i = 0; i < size; ++i) {
        const auto value = static_cast<std::uint8_t>(seed + static_cast<std::uint8_t>(i));
        frame[i] = static_cast<std::byte>(value);
    }
    return frame;
}

struct FixtureChannels {
    std::uint32_t telemetry{0};
    std::uint32_t video{0};
    std::uint32_t opaque{0};
    std::uint32_t trace{0};
};

[[nodiscard]] bool declare_schemas(nexigen::recorder::SessionWriter& writer) {
    nexigen::recorder::SchemaDeclare log{};
    log.id = 1;
    log.name = "nexigen.log.LogFrame";
    log.encoding = "jsonschema";
    log.data = json_bytes(
        R"({"type":"object","fields":[{"name":"value","type":"u64","offset":0,"element_size":8,"count":1,"stride":8}]})");
    if (!writer.declare_schema(log).has_value()) {
        return false;
    }
    nexigen::recorder::SchemaDeclare video{};
    video.id = 2;
    video.name = "nexigen.video.FrameRef";
    video.encoding = "jsonschema";
    video.data = json_bytes(R"({"type":"object","fields":[]})");
    if (!writer.declare_schema(video).has_value()) {
        return false;
    }
    nexigen::recorder::SchemaDeclare opaque{};
    opaque.id = 3;
    opaque.name = "test.Opaque";
    opaque.encoding = "protobuf";
    const std::array<std::uint8_t, 14> descriptor{0x0AU, 0x0CU, 0x0AU, 0x0AU, 't', 'e', 's',
                                                  't',   '.',   'p',   'r',   'o', 't', 'o'};
    opaque.data.assign(descriptor.begin(), descriptor.end());
    if (!writer.declare_schema(opaque).has_value()) {
        return false;
    }
    nexigen::recorder::SchemaDeclare trace{};
    trace.id = 4;
    trace.name = "nexigen.trace.SpanFrame";
    trace.encoding = "jsonschema";
    trace.data = json_bytes(R"({"type":"object","fields":[]})");
    return writer.declare_schema(trace).has_value();
}

[[nodiscard]] bool declare_channels(nexigen::recorder::SessionWriter& writer,
                                    FixtureChannels& ids) {
    const auto telemetry = writer.declare_channel(
        "test/log", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    if (!telemetry.has_value()) {
        return false;
    }
    ids.telemetry = *telemetry;
    const auto video = writer.declare_channel("test/camera", 2,
                                              nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    if (!video.has_value()) {
        return false;
    }
    ids.video = *video;
    const auto opaque = writer.declare_channel("test/opaque", 3,
                                               nexigen::recorder::DatasetKind::Opaque, "protobuf");
    if (!opaque.has_value()) {
        return false;
    }
    ids.opaque = *opaque;
    const auto trace = writer.declare_channel(
        "test/trace", 4, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    if (!trace.has_value()) {
        return false;
    }
    ids.trace = *trace;
    return true;
}

[[nodiscard]] bool append_video_frames(nexigen::recorder::SessionWriter& writer,
                                       std::uint32_t channel_id) {
    nexigen::recorder::VideoStreamConfig config{};
    config.set_stream_name("camera");
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 1920;
    config.height = 1080;
    config.config_epoch = 1;
    config.extradata_size = 3;
    config.extradata[0] = static_cast<std::uint8_t>('x');
    config.extradata[1] = static_cast<std::uint8_t>('y');
    config.extradata[2] = static_cast<std::uint8_t>('z');
    struct FrameSpec {
        std::uint64_t capture_ns;
        std::uint64_t sequence;
        std::size_t size;
        std::uint8_t seed;
    };
    const std::array<FrameSpec, 2> specs{
        {{1'000'000ULL, 0ULL, 256U, 0x10}, {21'000'000ULL, 1ULL, 400U, 0x90}}};
    for (const auto& spec : specs) {
        const auto frame = make_frame(spec.size, spec.seed);
        nexigen::recorder::VideoFrameRef reference{};
        reference.set_stream_name("camera");
        reference.capture_mono_ns = spec.capture_ns;
        reference.source_sequence = spec.sequence;
        reference.config_epoch = 1;
        if (!writer.append_video(channel_id, config, reference, frame).has_value()) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool append_records(nexigen::recorder::SessionWriter& writer,
                                  const FixtureChannels& ids) {
    if (!writer.append_time_sync(1'700'000'000'000'000'000LL).has_value()) {
        return false;
    }
    for (const std::uint64_t value : {10ULL, 20ULL, 30ULL}) {
        std::vector<std::byte> payload(16, std::byte{0});
        put_u64(payload, 0, value);
        const std::uint64_t sequence = value / 10U - 1U;
        if (!writer
                 .append(nexigen::recorder::RecordType::ComPayload, ids.telemetry, payload, value,
                         sequence, 1)
                 .has_value()) {
            return false;
        }
    }
    if (!append_video_frames(writer, ids.video)) {
        return false;
    }
    const std::vector<std::byte> opaque_payload{std::byte{0x08}, std::byte{0x2A}, std::byte{0x00}};
    for (std::uint64_t sequence = 0; sequence < 2U; ++sequence) {
        if (!writer
                 .append(nexigen::recorder::RecordType::ComPayload, ids.opaque, opaque_payload,
                         sequence, sequence, 1)
                 .has_value()) {
            return false;
        }
    }
    nexigen::tracing::SpanFrame span{};
    span.start_ns = 5'000'000;
    span.end_ns = 8'000'000;
    span.pid = 42;
    span.thread_id = 7;
    std::snprintf(span.name, sizeof(span.name), "%s", "export.span");
    const auto span_bytes =
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&span), sizeof(span));
    if (!writer
             .append(nexigen::recorder::RecordType::SpanFrame, ids.trace, span_bytes, span.start_ns,
                     0, 0)
             .has_value()) {
        return false;
    }
    return writer.close().has_value();
}

[[nodiscard]] bool write_fixture() {
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = g_root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.max_segment_records = 0;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 1024;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    settings.video_crc = nexigen::recorder::VideoCrcMode::PerFrame;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    if (!declare_schemas(*writer)) {
        return false;
    }
    FixtureChannels ids{};
    if (!declare_channels(*writer, ids)) {
        return false;
    }
    if (ids.telemetry != 1U || ids.video != 2U || ids.opaque != 3U || ids.trace != 4U) {
        return false;
    }
    return append_records(*writer, ids);
}

/// @brief UTC epoch base used by the time-base fixture rows.
constexpr std::uint64_t kFixtureRealtimeBase = 1'700'000'000'000'000'000ULL;

/// @brief Write a hardware-domain session with time-base history and snapshots.
///
/// @param root Session root; the session id is `sess`.
/// @param append_legacy Also append a retired-layout payload, as an old runtime
///        would have written.
/// @return `true` when the session closed cleanly.
[[nodiscard]] bool write_time_base_schema_fixture(nexigen::recorder::SessionWriter& writer,
                                                  std::string_view native_domain,
                                                  std::string_view field_name) {
    nexigen::recorder::SchemaDeclare ticks{};
    ticks.id = 10;
    ticks.name = "test.FpgaTicks";
    ticks.encoding = "jsonschema";
    const std::string ticks_schema =
        std::string(R"({"type":"object","fields":[{"name":")") + std::string(field_name) +
        R"(","type":"u64","offset":0,"element_size":8,"count":1,"stride":8}]})";
    ticks.data = json_bytes(ticks_schema);
    if (!writer.declare_schema(ticks).has_value()) {
        return false;
    }
    nexigen::recorder::ChannelDeclare channel{};
    channel.id = 1;
    channel.schema_id = 10;
    channel.topic = "fpga/events";
    channel.kind = nexigen::recorder::DatasetKind::Telemetry;
    channel.message_encoding = "nexigen.pod";
    channel.native_domain = native_domain.empty() ? "device" : std::string(native_domain);
    channel.domain_id = native_domain.empty() ? 7U : 0U;
    channel.domain_epoch = 5;
    if (!writer.declare_channel(channel).has_value()) {
        return false;
    }
    nexigen::recorder::ChannelDeclare meta = channel;
    meta.id = 2;
    meta.topic = "fpga/meta";
    return writer.declare_channel(meta).has_value();
}

[[nodiscard]] bool write_time_base_fixture(const std::string& root, bool append_legacy,
                                           bool unresolved = false,
                                           std::string_view native_domain = {},
                                           std::string_view field_name = "native_ticks",
                                           bool delayed_utc_window = false) {
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 8192;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.max_record_bytes = 8192;
    settings.min_free_bytes = 0;
    settings.boot_token = "0123456789abcdef";
    settings.boot_uuid = "01234567-89ab-cdef-0123-456789abcdef";
    settings.time_base_epoch = 42;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    if (!write_time_base_schema_fixture(*writer, native_domain, field_name)) {
        return false;
    }

    nexigen::recorder::TimeBasePayload entry{};
    entry.generation = 7U;
    entry.time_base_epoch = 42U;
    entry.boot_token = 0x0123456789abcdefULL;
    entry.status = nexigen::chrono::TimeBaseStatus::Ready;
    entry.sync_mode = nexigen::chrono::SyncMode::PtpSynced;
    entry.service_flags =
        nexigen::chrono::ServiceFlag::PhcPresent | nexigen::chrono::ServiceFlag::TaiSynchronized;
    entry.tai_offset_ns = 37'000'000'000LL;
    entry.utc_unc_ns = 250U;
    entry.domain_count = 3U;
    std::memcpy(entry.boot_uuid.data(), "01234567-89ab-cdef-0123-456789abcdef", 36);
    entry.rows[0].domain_id = 7U;
    entry.rows[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    entry.rows[0].lock = nexigen::chrono::LockState::Locked;
    entry.rows[0].epoch = 5U;
    entry.rows[0].native_anchor = 1'000U;
    entry.rows[0].canonical_anchor_ns = 2'000;
    entry.rows[0].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[0].scale_rev_q32 = 1ULL << 32U;
    entry.rows[0].valid_from_native = 0U;
    entry.rows[0].valid_to_native = (unresolved && !delayed_utc_window) ? 5'000U : 10'000U;
    entry.rows[0].valid_from_canonical = 1'000U;
    entry.rows[0].valid_to_canonical = (unresolved && !delayed_utc_window) ? 6'000U : 11'000U;
    entry.rows[0].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    entry.rows[1].domain_id = nexigen::chrono::k_realtime_domain_id;
    entry.rows[1].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    entry.rows[1].lock = nexigen::chrono::LockState::Locked;
    entry.rows[1].epoch = 1U;
    entry.rows[1].native_anchor = kFixtureRealtimeBase;
    entry.rows[1].canonical_anchor_ns = 2'000;
    entry.rows[1].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[1].scale_rev_q32 = 1ULL << 32U;
    entry.rows[1].valid_from_canonical = 1'000U;
    entry.rows[1].valid_to_canonical = 11'000U;
    entry.rows[1].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    entry.rows[2].domain_id = nexigen::chrono::k_tai_domain_id;
    entry.rows[2].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    entry.rows[2].lock = nexigen::chrono::LockState::Locked;
    entry.rows[2].epoch = 1U;
    entry.rows[2].native_anchor = kFixtureRealtimeBase + 37'000'000'000ULL;
    entry.rows[2].canonical_anchor_ns = 2'000;
    entry.rows[2].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[2].scale_rev_q32 = 1ULL << 32U;
    entry.rows[2].valid_from_canonical = 1'000U;
    entry.rows[2].valid_to_canonical = 11'000U;
    entry.rows[2].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    if (!writer->append_time_base(entry).has_value()) {
        return false;
    }

    nexigen::chrono::TimeSnapshot snapshot{};
    snapshot.generation = 7U;
    snapshot.boot_token = entry.boot_token;
    snapshot.status = nexigen::chrono::TimeBaseStatus::Ready;
    snapshot.sync_mode = nexigen::chrono::SyncMode::PtpSynced;
    snapshot.monotonic_raw_ns = (unresolved || delayed_utc_window) ? 50'000U : 5'000U;
    snapshot.realtime_ns = kFixtureRealtimeBase + 3'000U;
    snapshot.tai_ns = kFixtureRealtimeBase + 37'000'000'000ULL + 3'000U;
    snapshot.domain_count = 1U;
    snapshot.domains[0].domain_id = 7U;
    snapshot.domains[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    snapshot.domains[0].lock = nexigen::chrono::LockState::Locked;
    snapshot.domains[0].epoch = 5U;
    snapshot.domains[0].value = 4'000U;
    if (!writer->append_time_snapshot(snapshot).has_value()) {
        return false;
    }

    if (append_legacy) {
        nexigen::recorder::TimeBasePayload legacy = entry;
        legacy.layout = 0U;
        const auto bytes =
            std::span<const std::byte>(reinterpret_cast<const std::byte*>(&legacy), sizeof(legacy));
        if (!writer->append(nexigen::recorder::RecordType::TimeBase, 2, bytes, 5'000U, 0, 0)
                 .has_value()) {
            return false;
        }
    }

    std::vector<std::byte> payload(8, std::byte{0});
    const std::uint64_t native = unresolved ? 20'000U : 1'500U;
    put_u64(payload, 0, native);
    if (!writer->append(nexigen::recorder::RecordType::ComPayload, 1, payload, native, 0, 1)
             .has_value()) {
        return false;
    }
    return writer->close().has_value();
}

// Scenario checks ------------------------------------------------------------

[[nodiscard]] bool write_bulk_video_fixture(const std::string& root, std::size_t frame_count) {
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.video_frame_buffer_bytes = 16384;
    settings.write_buffer_bytes = 8192;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.max_record_bytes = 8192;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.BulkVideo";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    if (!writer->declare_schema(schema).has_value()) {
        return false;
    }
    const auto channel = writer->declare_channel(
        "test/bulkvideo", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    if (!channel.has_value()) {
        return false;
    }
    nexigen::recorder::VideoStreamConfig config{};
    config.set_stream_name("bulk");
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 320;
    config.height = 240;
    config.config_epoch = 1;
    for (std::size_t index = 0; index < frame_count; ++index) {
        const auto frame = make_frame(300U, static_cast<std::uint8_t>(index));
        nexigen::recorder::VideoFrameRef reference{};
        reference.set_stream_name("bulk");
        reference.capture_mono_ns = (index + 1U) * 1'000U;
        reference.source_sequence = index;
        reference.config_epoch = 1;
        if (!writer->append_video(*channel, config, reference, frame).has_value()) {
            return false;
        }
    }
    // Malformed trailing records are skipped by the visitors instead of failing.
    const std::array<std::byte, 4> malformed_frame{std::byte{1}, std::byte{2}, std::byte{3},
                                                   std::byte{4}};
    if (!writer
             ->append(nexigen::recorder::RecordType::VideoFrameRef, *channel, malformed_frame,
                      1'000'000U, 1'000U, 1)
             .has_value()) {
        return false;
    }
    const std::array<std::byte, 1> malformed_gap{std::byte{0}};
    if (!writer
             ->append(nexigen::recorder::RecordType::GapMarker, *channel, malformed_gap, 1'000'000U,
                      1'001U, 1)
             .has_value()) {
        return false;
    }
    return writer->close().has_value();
}

void test_help_and_usage() {
    const auto help = run_exporter({"--help"});
    NX_CHECK_RUN("help", help, help.code == 0);
    NX_CHECK(help.out.find("commands: list, info, extract") != std::string::npos);
    NX_CHECK(help.out.find("--channels <list>") != std::string::npos);

    const auto empty = run_exporter({});
    NX_CHECK_RUN("no-args", empty, empty.code == 2);
    NX_CHECK(empty.err.find("missing command") != std::string::npos);
    NX_CHECK(empty.err.find("usage:") != std::string::npos);
    NX_CHECK(empty.out.empty());

    const auto bad_option = run_exporter({"list", g_session, "--nope"});
    NX_CHECK_RUN("bad-option", bad_option, bad_option.code == 2);
    NX_CHECK(bad_option.err.find("unknown argument: --nope") != std::string::npos);

    const auto bad_bound =
        run_exporter({"extract", g_session, "--dataset", "1", "--start", "not-a-number"});
    NX_CHECK_RUN("bad-bound", bad_bound, bad_bound.code == 2);
    NX_CHECK(bad_bound.err.find("--start: invalid value: not-a-number") != std::string::npos);

    const auto unknown_command = run_exporter({"explode", g_session});
    NX_CHECK_RUN("unknown-command", unknown_command, unknown_command.code == 2);
    NX_CHECK(unknown_command.err.find("unknown command: explode") != std::string::npos);

    const auto follow = run_exporter({"list", g_session, "--follow"});
    // @scenario recorder/export#Live-follow is not offered
    NX_CHECK_RUN("follow-rejected", follow, follow.code == 2);
    NX_CHECK(follow.err.find("on demand") != std::string::npos);

    const auto late_help = run_exporter({"list", g_session, "--help"});
    NX_CHECK_RUN("late-help", late_help, late_help.code == 0);
    NX_CHECK(late_help.out.find("usage:") != std::string::npos);
}

/// Output-format contracts and value-option edge cases (change
/// raise-aggregate-coverage, task 5.2).
void test_error_contract() {
    // A malformed --end and a value option without its value are usage errors.
    {
        const auto bad_end = run_exporter({"extract", g_session, "--dataset", "1", "--end", "x"});
        // @scenario recorder/export#Invalid arguments fail
        NX_CHECK_RUN("bad-end", bad_end, bad_end.code == 2);
        const auto missing = run_exporter({"extract", g_session, "--dataset"});
        NX_CHECK_RUN("missing-value", missing, missing.code == 2);
        NX_CHECK(missing.err.find("missing value") != std::string::npos);
    }
    // Output formats that stream to a file require an explicit --output.
    {
        const auto perfetto =
            run_exporter({"extract", g_session, "--dataset", "2", "--format", "perfetto"});
        NX_CHECK_RUN("perfetto-no-output", perfetto, perfetto.code == 2);
        const auto elementary =
            run_exporter({"extract", g_session, "--dataset", "2", "--format", "elementary"});
        NX_CHECK_RUN("elementary-no-output", elementary, elementary.code == 2);
    }
    // An unwritable output path fails after parsing.
    {
        const auto unwritable = run_exporter({"extract", g_session, "--dataset", "1", "--format",
                                              "jsonl", "--output", "/proc/nexigen-export-out"});
        NX_CHECK_RUN("unwritable", unwritable, unwritable.code == 1);
    }
#if defined(NEXIGEN_HAS_MCAP)
    {
        const auto mcap =
            run_exporter({"extract", g_session, "--dataset", "1", "--format", "mcap"});
        NX_CHECK_RUN("mcap-no-output", mcap, mcap.code == 1);
        const auto mcap_unwritable =
            run_exporter({"extract", g_session, "--dataset", "1", "--format", "mcap", "--output",
                          "/proc/nexigen-export.mcap"});
        NX_CHECK_RUN("mcap-unwritable", mcap_unwritable, mcap_unwritable.code == 1);
    }
#endif
    // Unknown formats fall through to the usage contract.
    {
        const auto bad_format = run_exporter({"extract", g_session, "--dataset", "1", "--format",
                                              "bogus", "--output", g_root + "/bogus.out"});
        NX_CHECK_RUN("bad-format", bad_format, bad_format.code == 3);
    }
}

/// Corrupt artifacts and dataset selection errors (task 5.2).
void test_corrupt_artifacts() {
    {
        const auto missing = run_exporter({"extract", g_session, "--dataset", "nope", "--format",
                                           "jsonl", "--output", g_root + "/nope.jsonl"});
        NX_CHECK_RUN("extract-missing", missing, missing.code == 1);
        NX_CHECK(missing.err.find("dataset not found") != std::string::npos);
    }
    {
        const auto telemetry = run_exporter({"extract", g_session, "--dataset", "1", "--format",
                                             "elementary", "--output", g_root + "/t.h265"});
        NX_CHECK_RUN("elementary-telemetry", telemetry, telemetry.code == 1);
    }
    // A corrupt video blob fails extraction and verification but not listing.
    {
        const std::string root = g_root + "/corrupt-video";
        NX_CHECK(copy_tree(g_session, root));
        std::filesystem::path vid{};
        std::error_code error;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root, error)) {
            if (entry.path().extension() == ".nxvid") {
                vid = entry.path();
                break;
            }
        }
        NX_CHECK(!vid.empty());
        if (!vid.empty()) {
            std::fstream file(vid, std::ios::in | std::ios::out | std::ios::binary);
            NX_CHECK(file.good());
            file.seekg(-1, std::ios::end);
            char byte = 0;
            file.read(&byte, 1);
            byte = static_cast<char>(byte ^ 0x5A);
            file.seekp(-1, std::ios::end);
            file.write(&byte, 1);
            file.close();

            const std::string session = root;
            const auto extracted = run_exporter({"extract", session, "--dataset", "2", "--format",
                                                 "elementary", "--output", g_root + "/bad.h265"});
            NX_CHECK_RUN("corrupt-video-extract", extracted, extracted.code == 1);
            const auto listed = run_exporter({"list", session});
            NX_CHECK_RUN("corrupt-video-list", listed, listed.code == 0);
            const auto verified = run_exporter({"verify", session});
            NX_CHECK_RUN("corrupt-video-verify", verified, verified.code == 1);
        }
    }
    // A truncated record segment prevents inventory building.
    {
        const std::string root = g_root + "/corrupt-rec";
        NX_CHECK(copy_tree(g_session, root));
        std::filesystem::path rec{};
        std::error_code error;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root, error)) {
            if (entry.path().extension() == ".nxrec") {
                rec = entry.path();
                break;
            }
        }
        NX_CHECK(!rec.empty());
        if (!rec.empty()) {
            std::ofstream file(rec, std::ios::binary | std::ios::trunc);
            file.write("\0\0\0\0", 4);
            file.close();
            const auto listed = run_exporter({"list", root});
            NX_CHECK_RUN("corrupt-rec-list", listed, listed.code == 0);

            const auto verified = run_exporter({"verify", root});
            NX_CHECK_RUN("corrupt-rec-verify", verified, verified.code == 1);
            const auto inspected = run_exporter({"inspect", root});
            NX_CHECK_RUN("corrupt-rec-inspect", inspected, inspected.code == 0);
        }
    }
    // An old session format version is rejected as UnsupportedFormat.
    {
        const std::string root = g_root + "/old-version";
        NX_CHECK(copy_tree(g_session, root));
        const std::string manifest_path = root + "/session.json";
        std::ifstream input(manifest_path);
        const std::string content((std::istreambuf_iterator<char>(input)),
                                  std::istreambuf_iterator<char>());
        nlohmann::json document = nlohmann::json::parse(content, nullptr, false);
        NX_CHECK(document.is_object());
        if (document.is_object()) {
            document["version"] = 3;
            std::ofstream output(manifest_path, std::ios::trunc);
            output << document.dump();
        }
        const auto listed = run_exporter({"list", root});
        NX_CHECK_RUN("old-version-list", listed, listed.code == 1);
        NX_CHECK(listed.err.find("UnsupportedFormat") != std::string::npos);
    }
}

void test_list_and_inspect() {
    const auto list = run_exporter({"list", g_session});
    // @scenario recorder/export#List is available
    NX_CHECK_RUN("list", list, list.code == 0);
    // @scenario recorder/export#All datasets are listed
    NX_CHECK(list.out.find("id=1 kind=Telemetry name=test/log") != std::string::npos);
    NX_CHECK(list.out.find("id=2 kind=Video name=test/camera") != std::string::npos);
    NX_CHECK(list.out.find("id=3 kind=Opaque name=test/opaque") != std::string::npos);
    NX_CHECK(list.out.find("codec=H265") != std::string::npos);
    NX_CHECK(list.out.find("closed=true") != std::string::npos);
    NX_CHECK(list.out.find("segments=1") != std::string::npos);

    const auto list_json = run_exporter({"list", g_session, "--json"});
    NX_CHECK_RUN("list-json", list_json, list_json.code == 0);
    const auto array = parse_json(list_json.out);
    NX_CHECK(array.is_array());
    // @scenario recorder/export#JSON inventory is machine-readable
    NX_CHECK(array.is_array() && array.size() == 4U);
    const auto* video = find_entry(array, 2U);
    NX_CHECK(video != nullptr);
    if (video != nullptr) {
        NX_CHECK((*video)["kind"] == "Video");
        NX_CHECK((*video)["stream_name"] == "camera");
        NX_CHECK((*video)["schema_name"] == "nexigen.video.FrameRef");
        NX_CHECK((*video)["records"] == 2U);
        NX_CHECK((*video)["gaps"] == 0U);
        NX_CHECK((*video)["width"] == 1920U);
        NX_CHECK((*video)["height"] == 1080U);
        NX_CHECK((*video)["extradata_size"] == 3U);
        NX_CHECK((*video)["closed"] == true);
        NX_CHECK((*video)["config_epochs"].size() == 1U);
        NX_CHECK((*video)["config_epochs"][0] == 1U);
        NX_CHECK((*video)["first_event_ns"] == 1'000'000U);
        NX_CHECK((*video)["last_event_ns"] == 21'000'000U);
    }

    const auto inspect = run_exporter({"inspect", g_session});
    NX_CHECK_RUN("inspect", inspect, inspect.code == 0);
    NX_CHECK(inspect.out.find("format=Raw version=4 session=sess domain=MonotonicRaw "
                              "clean=true") != std::string::npos);
    NX_CHECK(inspect.out.find("dataset id=2 kind=Video codec=H265 bitstream=AnnexB") !=
             std::string::npos);

    const auto inspect_json = run_exporter({"inspect", g_session, "--json"});
    NX_CHECK_RUN("inspect-json", inspect_json, inspect_json.code == 0);
    const auto manifest = parse_json(inspect_json.out);
    NX_CHECK(manifest.is_object());
    NX_CHECK(manifest["format"] == "Raw");
    NX_CHECK(manifest["version"] == 4U);
    NX_CHECK(manifest["time_domain"] == "MonotonicRaw");
    NX_CHECK(manifest["clean_close"] == true);
    NX_CHECK(manifest["segments"].size() == 1U);
    NX_CHECK(manifest["schemas"].size() == 4U);
    NX_CHECK(manifest["channels"].size() == 4U);
}

void test_info() {
    const auto by_id = run_exporter({"info", g_session, "--dataset", "2", "--json"});
    NX_CHECK_RUN("info-id-json", by_id, by_id.code == 0);
    const auto info = parse_json(by_id.out);
    NX_CHECK(info.is_object());
    NX_CHECK(info["channel_id"] == 2U);
    NX_CHECK(info["name"] == "test/camera");
    NX_CHECK(info["codec"] == "H265");
    NX_CHECK(info["bitstream"] == "AnnexB");
    NX_CHECK(info["width"] == 1920U);
    NX_CHECK(info["height"] == 1080U);
    NX_CHECK(info["extradata_size"] == 3U);
    NX_CHECK(info["gaps"] == 0U);
    NX_CHECK(info["closed"] == true);
    NX_CHECK(info["segments"].size() == 1U);
    NX_CHECK(info["segments"][0]["closed"] == true);
    NX_CHECK(info["fields"].is_array());

    const auto by_topic = run_exporter({"info", g_session, "--dataset", "test/camera"});
    NX_CHECK_RUN("info-topic", by_topic, by_topic.code == 0);
    NX_CHECK(by_topic.out.find("DatasetInfo(id=2, name=test/camera") != std::string::npos);
    const auto with_fields = run_exporter({"info", g_session, "--dataset", "1"});
    NX_CHECK_RUN("info-fields", with_fields, with_fields.code == 0);
    NX_CHECK(with_fields.out.find("  field ") != std::string::npos);

    const auto unknown = run_exporter({"info", g_session, "--dataset", "nope"});
    // @scenario recorder/export#Unknown dataset is rejected
    NX_CHECK_RUN("info-unknown", unknown, unknown.code == 1);
    NX_CHECK(unknown.err.find("dataset not found: nope") != std::string::npos);
    NX_CHECK(unknown.err.find("available datasets:") != std::string::npos);
    NX_CHECK(unknown.err.find("1(test/log)") != std::string::npos);
}

void test_jsonl_and_ranges() {
    const std::string telemetry_path = g_root + "/telemetry.jsonl";
    const auto telemetry =
        run_exporter({"jsonl", g_session, "--dataset", "1", "--output", telemetry_path});
    // @scenario recorder/export#One invocation converts and exits
    NX_CHECK_RUN("jsonl-telemetry", telemetry, telemetry.code == 0);
    const auto lines = parse_lines(read_file(telemetry_path));
    // @scenario recorder/export#Extract one dataset
    NX_CHECK(lines.size() == 3U);
    if (lines.size() == 3U) {
        NX_CHECK(lines[0]["channel"] == 1U);
        NX_CHECK(lines[0]["type"] == 6U);
        NX_CHECK(lines[0]["encoding"] == "jsonschema");
        NX_CHECK(lines[0]["payload"]["value"] == 10U);
        NX_CHECK(lines[1]["payload"]["value"] == 20U);
        NX_CHECK(lines[2]["payload"]["value"] == 30U);
    }

    const std::string opaque_path = g_root + "/opaque.jsonl";
    const auto opaque =
        run_exporter({"jsonl", g_session, "--dataset", "3", "--output", opaque_path});
    NX_CHECK_RUN("jsonl-opaque", opaque, opaque.code == 0);
    const auto opaque_lines = parse_lines(read_file(opaque_path));
    NX_CHECK(opaque_lines.size() == 2U);
    if (opaque_lines.size() == 2U) {
        // @scenario recorder/export#Registered opaque channel decodes
        // @scenario recorder/export#No external lookup
        NX_CHECK(opaque_lines[0]["encoding"] == "protobuf");
        NX_CHECK(opaque_lines[0]["payload_base64"] == "CCoA");
    }

    const std::string ranged_path = g_root + "/ranged.jsonl";
    const auto ranged = run_exporter({"extract", g_session, "--dataset", "2", "--format", "jsonl",
                                      "--start", "20000000", "--output", ranged_path});
    // @scenario recorder/export#Indexed time window
    // @scenario recorder/export#Extract needs a selection
    NX_CHECK_RUN("jsonl-range", ranged, ranged.code == 0);
    const auto ranged_lines = parse_lines(read_file(ranged_path));
    // The stream configuration follows the first frame but carries its own
    // commit time, so the window keeps it together with the second frame.
    NX_CHECK(ranged_lines.size() == 2U);
    std::size_t frame_lines = 0;
    for (const auto& line : ranged_lines) {
        if (line["type"] == 7U) {
            ++frame_lines;
            NX_CHECK(line["payload"]["capture_mono_ns"] == 21'000'000U);
            NX_CHECK(line["payload"]["vid_size"] == 400U);
        }
    }
    NX_CHECK(frame_lines == 1U);

    const std::string combined_path = g_root + "/combined.jsonl";
    const auto combined = run_exporter({"extract", g_session, "--channels", "1,2", "--format",
                                        "jsonl", "--output", combined_path});
    // @scenario recorder/export#Channel filter
    NX_CHECK_RUN("jsonl-multi", combined, combined.code == 0);
    NX_CHECK(parse_lines(read_file(combined_path)).size() == 6U);

    const auto missing = run_exporter({"jsonl", g_session});
    NX_CHECK_RUN("jsonl-no-selection", missing, missing.code == 2);
    NX_CHECK(missing.err.find("no dataset selected") != std::string::npos);

    const auto no_output = run_exporter({"jsonl", g_session, "--dataset", "1"});
    NX_CHECK_RUN("jsonl-no-output", no_output, no_output.code == 2);
    NX_CHECK(no_output.err.find("--output") != std::string::npos);
}

void test_perfetto() {
    const std::string path = g_root + "/trace.json";
    const auto result = run_exporter({"perfetto", g_session, "--dataset", "4", "--output", path});
    NX_CHECK_RUN("perfetto", result, result.code == 0);
    const auto document = parse_json(read_file(path));
    NX_CHECK(document.is_object());
    NX_CHECK(document["displayTimeUnit"] == "ns");
    NX_CHECK(document["traceEvents"].is_array());
    // @scenario recorder/export#Clean dataset has no gap objects
    NX_CHECK(document["traceEvents"].size() == 1U);
    if (document["traceEvents"].size() == 1U) {
        const auto& event = document["traceEvents"][0];
        // @scenario recorder/export#Perfetto spans
        // @scenario recorder/export#Built-in frame decodes
        NX_CHECK(event["ph"] == "X");
        NX_CHECK(event["name"] == "export.span");
        NX_CHECK(event["ts"] == 5'000U);
        NX_CHECK(event["dur"] == 3'000U);
        NX_CHECK(event["pid"] == 42U);
        NX_CHECK(event["tid"] == 7U);
    }
}

[[nodiscard]] bool write_two_named_streams(const std::string& root) {
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 1024;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    nexigen::recorder::SchemaDeclare video{};
    video.id = 2;
    video.name = "nexigen.video.FrameRef";
    video.encoding = "jsonschema";
    video.data = json_bytes(R"({"type":"object","fields":[]})");
    if (!writer->declare_schema(video).has_value()) {
        return false;
    }
    struct StreamSpec {
        const char* service;
        const char* name;
        std::uint8_t seed;
    };
    const std::array<StreamSpec, 2> streams{{
        {"Nexigen/run-42/Video/up_right_front_cam", "up_right_front_cam", 0x11},
        {"Nexigen/run-42/Video/rear", "rear", 0x77},
    }};
    for (const auto& spec : streams) {
        const auto channel = writer->declare_channel(
            spec.service, 2, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
        if (!channel.has_value()) {
            return false;
        }
        nexigen::recorder::VideoStreamConfig config{};
        config.set_stream_name(spec.name);
        config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::RawRgb24);
        config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::Raw);
        config.width = 320;
        config.height = 240;
        config.config_epoch = 1;
        for (std::uint64_t sequence = 0; sequence < 2U; ++sequence) {
            nexigen::recorder::VideoFrameRef reference{};
            reference.set_stream_name(spec.name);
            reference.capture_mono_ns = 1'000'000U + sequence * 20'000'000U;
            reference.source_sequence = sequence;
            reference.config_epoch = 1;
            const auto frame = make_frame(128U, static_cast<std::uint8_t>(spec.seed + sequence));
            if (!writer->append_video(*channel, config, reference, frame).has_value()) {
                return false;
            }
        }
    }
    return writer->close().has_value();
}

void test_multiple_video_streams() {
    const std::string root = g_root + "/two-streams";
    NX_CHECK(write_two_named_streams(root));
    const std::string session = root + "/sess";
    const auto list = run_exporter({"list", session});
    NX_CHECK_RUN("two-streams-list", list, list.code == 0);
    // @scenario recorder/video-storage#several streams are distinguished
    NX_CHECK(list.out.find("name=Nexigen/run-42/Video/up_right_front_cam") != std::string::npos);
    NX_CHECK(list.out.find("stream=up_right_front_cam") != std::string::npos);
    NX_CHECK(list.out.find("name=Nexigen/run-42/Video/rear") != std::string::npos);
    NX_CHECK(list.out.find("stream=rear") != std::string::npos);

    const auto front_info = run_exporter({"info", session, "--dataset", "up_right_front_cam"});
    NX_CHECK_RUN("two-streams-info-front", front_info, front_info.code == 0);
    NX_CHECK(front_info.out.find("stream=up_right_front_cam") != std::string::npos);
    const auto rear_info = run_exporter({"info", session, "--dataset", "rear"});
    NX_CHECK_RUN("two-streams-info-rear", rear_info, rear_info.code == 0);
    NX_CHECK(rear_info.out.find("stream=rear") != std::string::npos);

    const std::string front_path = g_root + "/front.raw";
    const auto front =
        run_exporter({"video", session, "--dataset", "up_right_front_cam", "--output", front_path});
    // @scenario recorder/video-storage#video stays self-describing
    NX_CHECK_RUN("two-streams-video-front", front, front.code == 0);
    NX_CHECK(file_size(front_path) == 256U);
    const std::string rear_path = g_root + "/rear.raw";
    const auto rear = run_exporter({"video", session, "--dataset", "rear", "--output", rear_path});
    NX_CHECK_RUN("two-streams-video-rear", rear, rear.code == 0);
    NX_CHECK(file_size(rear_path) == 256U);
    NX_CHECK(read_file(front_path) != read_file(rear_path));
}

void test_video() {
    const std::string path = g_root + "/frames.h265";
    const auto result = run_exporter({"video", g_session, "--dataset", "2", "--output", path});
    NX_CHECK_RUN("video", result, result.code == 0);
    NX_CHECK(file_size(path) == 256U + 400U);
    std::vector<std::byte> expected = make_frame(256U, 0x10);
    const auto second = make_frame(400U, 0x90);
    expected.insert(expected.end(), second.begin(), second.end());
    const std::string bytes = read_file(path);
    // @scenario recorder/export#H.265 elementary stream
    NX_CHECK(bytes.size() == expected.size());
    NX_CHECK(bytes.size() == expected.size() &&
             std::memcmp(bytes.data(), expected.data(), expected.size()) == 0);

    const auto sidecar = parse_lines(read_file(path + ".timestamps.jsonl"));
    NX_CHECK(sidecar.size() == 2U);
    if (sidecar.size() == 2U) {
        NX_CHECK(sidecar[0]["stream_name"] == "camera");
        NX_CHECK(sidecar[0]["capture_mono_ns"] == 1'000'000U);
        NX_CHECK(sidecar[0]["size"] == 256U);
        NX_CHECK(sidecar[1]["capture_mono_ns"] == 21'000'000U);
        NX_CHECK(sidecar[1]["size"] == 400U);
    }

    // A recorded stream is selectable by its stream name, not only by id or
    // full service path (change video-streams).
    const std::string by_name_path = g_root + "/frames-by-name.h265";
    const auto by_name =
        run_exporter({"video", g_session, "--dataset", "camera", "--output", by_name_path});
    NX_CHECK_RUN("video-by-stream-name", by_name, by_name.code == 0);
    NX_CHECK(file_size(by_name_path) == 256U + 400U);

    const std::string ranged_path = g_root + "/frames-range.h265";
    const auto ranged =
        run_exporter({"extract", g_session, "--dataset", "2", "--format", "elementary", "--start",
                      "20000000", "--output", ranged_path});
    NX_CHECK_RUN("video-range", ranged, ranged.code == 0);
    NX_CHECK(file_size(ranged_path) == 400U);

    const auto telemetry =
        run_exporter({"video", g_session, "--dataset", "1", "--output", g_root + "/not-video.bin"});
    NX_CHECK_RUN("video-non-video", telemetry, telemetry.code == 1);
    NX_CHECK(telemetry.err.find("requires a video dataset") != std::string::npos);
}

void test_format_rejections() {
    const std::string mp4 = g_root + "/out.mp4";
    const auto mp4_run =
        run_exporter({"extract", g_session, "--dataset", "2", "--format", "mp4", "--output", mp4});
    // @scenario recorder/export#MP4/MKV is explicitly deferred
    // @scenario recorder/export#Unsupported format is controlled
    NX_CHECK_RUN("mp4", mp4_run, mp4_run.code == 3);
    NX_CHECK(mp4_run.err.find("UnsupportedFormat") != std::string::npos);
    NX_CHECK(mp4_run.err.find("nexigen_media") != std::string::npos);
    NX_CHECK(!std::filesystem::exists(mp4));

    const std::string mkv = g_root + "/out.mkv";
    const auto mkv_run =
        run_exporter({"extract", g_session, "--dataset", "2", "--format", "mkv", "--output", mkv});
    NX_CHECK_RUN("mkv", mkv_run, mkv_run.code == 3);
    NX_CHECK(!std::filesystem::exists(mkv));

    const auto bogus = run_exporter({"extract", g_session, "--dataset", "1", "--format", "bogus"});
    NX_CHECK_RUN("bogus-format", bogus, bogus.code == 3);
    NX_CHECK(bogus.err.find("UnsupportedFormat: bogus") != std::string::npos);

    const auto absent = run_exporter({"list", g_root + "/missing"});
    NX_CHECK_RUN("missing-session", absent, absent.code == 1);
    NX_CHECK(absent.err.find("cannot open session") != std::string::npos);
}

void test_verify() {
    const auto good = run_exporter({"verify", g_session});
    // @scenario recorder/export#Clean session verifies
    NX_CHECK_RUN("verify-good", good, good.code == 0);
    NX_CHECK(good.out.find("records=") != std::string::npos);
    NX_CHECK(good.out.find("gaps=0") != std::string::npos);
    NX_CHECK(good.out.find("clean=true") != std::string::npos);

    const std::string truncated_copy = g_root + "/truncated";
    NX_CHECK(copy_tree(g_session, truncated_copy));
    const std::string rec = truncated_copy + "/sess_000000.nxrec";
    std::error_code error;
    const auto size = std::filesystem::file_size(rec, error);
    NX_CHECK(!error && size > 20U);
    std::filesystem::resize_file(rec, size - 20U, error);
    NX_CHECK(!error);
    const auto truncated = run_exporter({"verify", truncated_copy});
    NX_CHECK_RUN("verify-truncated", truncated, truncated.code == 1);
    NX_CHECK(truncated.err.find("verification failed") != std::string::npos);
    NX_CHECK(truncated.err.find("segment=0") != std::string::npos);
    NX_CHECK(truncated.err.find("offset=") != std::string::npos);

    const std::string frame_copy = g_root + "/frame-corrupt";
    NX_CHECK(copy_tree(g_session, frame_copy));
    const std::string vid = frame_copy + "/sess_000000.nxvid";
    {
        std::fstream frame_file(vid, std::ios::in | std::ios::out | std::ios::binary);
        char first = 0;
        frame_file.read(&first, 1);
        const auto flipped = static_cast<char>(first ^ static_cast<char>(0x5A));
        frame_file.seekp(0);
        frame_file.write(&flipped, 1);
    }
    const auto corrupt_frame = run_exporter({"verify", frame_copy});
    NX_CHECK_RUN("verify-frame", corrupt_frame, corrupt_frame.code == 1);
    NX_CHECK(corrupt_frame.err.find("SecurityError") != std::string::npos);
    NX_CHECK(corrupt_frame.err.find("segment=0") != std::string::npos);
}

void test_relocated_session() {
    const std::string relocated = g_root + "/relocated";
    NX_CHECK(copy_tree(g_session, relocated));
    const auto list = run_exporter({"list", relocated});
    // @scenario recorder/export#Convert a copied session
    NX_CHECK_RUN("relocated-list", list, list.code == 0);
    NX_CHECK(list.out.find("id=2 kind=Video") != std::string::npos);
    const std::string relocated_path = g_root + "/relocated.jsonl";
    const auto extract =
        run_exporter({"jsonl", relocated, "--dataset", "1", "--output", relocated_path});
    NX_CHECK_RUN("relocated-jsonl", extract, extract.code == 0);
    NX_CHECK(parse_lines(read_file(relocated_path)).size() == 3U);
    const std::string relocated_video = g_root + "/relocated.h265";
    const auto video =
        run_exporter({"video", relocated, "--dataset", "2", "--output", relocated_video});
    // @scenario recorder/video-storage#Remux from a copied session
    NX_CHECK_RUN("relocated-video", video, video.code == 0);
    NX_CHECK(file_size(relocated_video) == 656U);
}

/// @brief An unclosed session is reported as incomplete, not as a clean close.
void test_unclosed_session() {
    const std::string copy = g_root + "/unclosed";
    NX_CHECK(copy_tree(g_session, copy));
    const std::string manifest_path = copy + "/session.json";
    auto manifest = parse_json(read_file(manifest_path));
    NX_CHECK(manifest.is_object());
    manifest["clean_close"] = false;
    if (manifest.contains("segments") && manifest["segments"].is_array()) {
        for (auto& segment : manifest["segments"]) {
            if (segment.is_object()) {
                segment["closed"] = false;
            }
        }
    }
    NX_CHECK(write_json(manifest_path, manifest));

    const std::string rec = copy + "/sess_000000.nxrec";
    const auto size = file_size(rec);
    NX_CHECK(size > sizeof(nexigen::recorder::SegmentFooter));
    std::error_code error;
    if (size > sizeof(nexigen::recorder::SegmentFooter)) {
        std::filesystem::resize_file(rec, size - sizeof(nexigen::recorder::SegmentFooter), error);
        NX_CHECK(!error);
    }

    const auto list = run_exporter({"list", copy, "--json"});
    NX_CHECK_RUN("unclosed-list", list, list.code == 0);
    const auto entries = parse_json(list.out);
    NX_CHECK(entries.is_array());
    if (entries.is_array()) {
        for (const auto& entry : entries) {
            // @scenario recorder/export#Unclosed session is explicit
            NX_CHECK(entry.value("closed", true) == false);
        }
    }
    const auto inspect = run_exporter({"inspect", copy, "--json"});
    NX_CHECK_RUN("unclosed-inspect", inspect, inspect.code == 0);
    const auto parsed = parse_json(inspect.out);
    NX_CHECK(parsed.value("clean_close", true) == false);
    const auto verify = run_exporter({"verify", copy});
    NX_CHECK(verify.out.find("clean=false") != std::string::npos);
}

/// @brief Inspection commands work from metadata alone, without `.nxvid`.
void test_inspection_ignores_video_bytes() {
    const std::string copy = g_root + "/video-removed";
    NX_CHECK(copy_tree(g_session, copy));
    std::error_code error;
    NX_CHECK(std::filesystem::remove(copy + "/sess_000000.nxvid", error));
    NX_CHECK(!error);

    const auto no_video_list = run_exporter({"list", copy});
    NX_CHECK_RUN("no-video-list", no_video_list, no_video_list.code == 0);
    const auto no_video_inspect = run_exporter({"inspect", copy});
    // @scenario recorder/export#Inspect does not scan video bytes
    NX_CHECK_RUN("no-video-inspect", no_video_inspect, no_video_inspect.code == 0);
    const auto no_video_info = run_exporter({"info", copy, "--dataset", "2"});
    // @scenario recorder/export#Info does not read payloads
    NX_CHECK_RUN("no-video-info", no_video_info, no_video_info.code == 0);
    const auto verify = run_exporter({"verify", copy});
    NX_CHECK(verify.code == 1);
}

/// @brief Gap markers appear as explicit JSONL objects at their positions.
void test_gap_jsonl() {
    const std::string root = g_root + "/gap-session";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Gap";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/gap", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::vector<std::byte> payload(8);
    NX_CHECK(
        writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, 1U, 0U, 1U)
            .has_value());
    nexigen::recorder::GapMarkerPayload gap{};
    gap.first_lost_sequence = 1U;
    gap.lost_count = 2U;
    gap.reason = static_cast<std::uint16_t>(nexigen::recorder::GapReason::StreamDiscontinuity);
    const auto gap_bytes =
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&gap), sizeof(gap));
    NX_CHECK(
        writer->append(nexigen::recorder::RecordType::GapMarker, *channel, gap_bytes, 2U, 1U, 1U)
            .has_value());
    NX_CHECK(
        writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, 3U, 3U, 1U)
            .has_value());
    NX_CHECK(writer->close().has_value());

    const std::string output = g_root + "/gap.jsonl";
    const auto exported =
        run_exporter({"jsonl", root + "/sess", "--dataset", "1", "--output", output});
    NX_CHECK_RUN("gap-jsonl", exported, exported.code == 0);
    const auto lines = parse_lines(read_file(output));
    NX_CHECK(lines.size() == 3U);
    std::size_t gaps = 0;
    for (const auto& line : lines) {
        if (line.value("type", 0U) ==
            static_cast<std::uint16_t>(nexigen::recorder::RecordType::GapMarker)) {
            ++gaps;
            NX_CHECK(line["payload"]["first_lost_sequence"] == 1U);
            NX_CHECK(line["payload"]["lost_count"] == 2U);
        }
    }
    NX_CHECK(gaps == 1U);

    const std::string gap_perfetto = g_root + "/gap-trace.json";
    const auto perfetto =
        run_exporter({"perfetto", root + "/sess", "--dataset", "1", "--output", gap_perfetto});
    NX_CHECK_RUN("gap-perfetto", perfetto, perfetto.code == 0);
    const auto document = parse_json(read_file(gap_perfetto));
    NX_CHECK(document["traceEvents"].is_array());
    std::size_t gap_events = 0;
    for (const auto& event : document["traceEvents"]) {
        if (event.value("name", "") != "gap") {
            continue;
        }
        ++gap_events;
        NX_CHECK(event["args"]["lost_count"] == 2U);
        NX_CHECK(event["args"]["first_lost_sequence"] == 1U);
    }
    NX_CHECK(gap_events == 1U);
}

/// @brief Uncompressed and JPEG XS frames are passed through byte-for-byte.
void test_video_codecs() {
    const std::string root = g_root + "/codec-session";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.video_frame_buffer_bytes = 8192;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Frames";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto raw = writer->declare_channel("test/raw", 1, nexigen::recorder::DatasetKind::Video,
                                             "nexigen.pod");
    const auto jxs = writer->declare_channel("test/jxs", 1, nexigen::recorder::DatasetKind::Video,
                                             "nexigen.pod");
    NX_CHECK(raw.has_value() && jxs.has_value());
    if (!raw.has_value() || !jxs.has_value()) {
        return;
    }
    struct Stream {
        std::uint32_t channel;
        std::uint16_t codec;
        std::uint8_t seed;
        std::string name;
    };
    const std::array<Stream, 2> streams{{
        {*raw, static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::RawRgb24), 0x11U, "raw"},
        {*jxs, static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::JpegXs), 0x22U, "jxs"},
    }};
    for (const auto& stream : streams) {
        nexigen::recorder::VideoStreamConfig config{};
        config.codec = stream.codec;
        config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::Raw);
        config.width = 32;
        config.height = 32;
        config.config_epoch = 1;
        const auto frame = make_frame(128U, stream.seed);
        for (std::uint64_t i = 0; i < 2; ++i) {
            nexigen::recorder::VideoFrameRef reference{};
            reference.capture_mono_ns = i * 20'000'000U;
            reference.source_sequence = i;
            reference.config_epoch = 1;
            NX_CHECK(writer->append_video(stream.channel, config, reference, frame).has_value());
        }
    }
    NX_CHECK(writer->close().has_value());
    for (const auto& stream : streams) {
        const auto frame = make_frame(128U, stream.seed);
        const std::string expected(frame.begin(), frame.end());
        const std::string output = g_root + "/codec-" + stream.name + ".bin";
        const auto result = run_exporter({"video", root + "/sess", "--dataset",
                                          std::to_string(stream.channel), "--output", output});
        NX_CHECK_RUN("codec", result, result.code == 0);
        // @scenario recorder/export#RAW or JPEG XS extraction
        NX_CHECK(read_file(output) == expected + expected);
    }
}

/// @brief Missing codec metadata and missing mandatory extradata are named.
void test_missing_video_metadata() {
    // (a) A frame reference with no VideoStreamConfig declaration.
    const std::string no_config_root = g_root + "/no-config";
    std::error_code error;
    std::filesystem::remove_all(no_config_root, error);
    std::filesystem::create_directories(no_config_root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = no_config_root;
    settings.session_id = "sess";
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto no_config = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(no_config.has_value());
    if (no_config.has_value()) {
        nexigen::recorder::SchemaDeclare schema{};
        schema.id = 1;
        schema.name = "test.NoConfig";
        schema.encoding = "jsonschema";
        schema.data = json_bytes(R"({"fields":[]})");
        NX_CHECK(no_config->declare_schema(schema).has_value());
        const auto channel = no_config->declare_channel(
            "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
        NX_CHECK(channel.has_value());
        if (channel.has_value()) {
            nexigen::recorder::VideoFrameRef reference{};
            reference.vid_offset = 0;
            reference.vid_size = 16;
            reference.config_epoch = 1;
            const auto bytes = std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(&reference), sizeof(reference));
            NX_CHECK(no_config
                         ->append(nexigen::recorder::RecordType::VideoFrameRef, *channel, bytes, 0U,
                                  0U, 1U)
                         .has_value());
        }
        NX_CHECK(no_config->close().has_value());
    }
    const auto missing_config = run_exporter({"video", no_config_root + "/sess", "--dataset", "1",
                                              "--output", g_root + "/no-config.bin"});
    // @scenario recorder/export#Missing metadata is explicit
    NX_CHECK(missing_config.code != 0);
    NX_CHECK(missing_config.err.find("missing codec configuration") != std::string::npos);

    // (b) Length-prefixed H.265 without extradata.
    const std::string no_extradata_root = g_root + "/no-extradata";
    std::filesystem::remove_all(no_extradata_root, error);
    std::filesystem::create_directories(no_extradata_root, error);
    settings.session_root = no_extradata_root;
    settings.video_frame_buffer_bytes = 8192;
    auto no_extradata = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(no_extradata.has_value());
    if (no_extradata.has_value()) {
        nexigen::recorder::SchemaDeclare schema{};
        schema.id = 1;
        schema.name = "test.NoExtradata";
        schema.encoding = "jsonschema";
        schema.data = json_bytes(R"({"fields":[]})");
        NX_CHECK(no_extradata->declare_schema(schema).has_value());
        const auto channel = no_extradata->declare_channel(
            "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
        NX_CHECK(channel.has_value());
        if (channel.has_value()) {
            nexigen::recorder::VideoStreamConfig config{};
            config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
            config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::Avcc);
            config.config_epoch = 1;
            const auto frame = make_frame(64U, 0x33U);
            nexigen::recorder::VideoFrameRef reference{};
            reference.capture_mono_ns = 1;
            reference.source_sequence = 0;
            reference.config_epoch = 1;
            NX_CHECK(no_extradata->append_video(*channel, config, reference, frame).has_value());
        }
        NX_CHECK(no_extradata->close().has_value());
    }
    const auto missing_extradata = run_exporter({"video", no_extradata_root + "/sess", "--dataset",
                                                 "1", "--output", g_root + "/no-extradata.bin"});
    // @scenario recorder/video-storage#Missing extradata is explicit
    NX_CHECK(missing_extradata.code != 0);
    NX_CHECK(missing_extradata.err.find("missing codec extradata") != std::string::npos);
}

void test_mcap() {
    const std::string path = g_root + "/export.mcap";
    const auto result = run_exporter(
        {"extract", g_session, "--channels", "1,2,3,4", "--format", "mcap", "--output", path});
#if !defined(NEXIGEN_HAS_MCAP)
    NX_CHECK_RUN("mcap-disabled", result, result.code == 1);
    NX_CHECK(result.err.find("NEXIGEN_ENABLE_MCAP=OFF") != std::string::npos);
    NX_CHECK(!std::filesystem::exists(path));
#else
    NX_CHECK_RUN("mcap", result, result.code == 0);
    const std::string bytes = read_file(path);
    NX_CHECK(bytes.size() > 64U);
    NX_CHECK(!bytes.empty() && static_cast<unsigned char>(bytes[0]) == 0x89U);
    NX_CHECK(bytes.size() >= 8U && bytes.compare(1U, 7U, "MCAP0\r\n") == 0);
    // @scenario recorder/export#Telemetry becomes MCAP
    NX_CHECK(bytes.find("test/log") != std::string::npos);
    NX_CHECK(bytes.find("test/camera") != std::string::npos);
    NX_CHECK(bytes.find("test/opaque") != std::string::npos);
    NX_CHECK(bytes.find("nexigen.log.LogFrame") != std::string::npos);
    NX_CHECK(bytes.find("protobuf") != std::string::npos);

    // TimeSync calibration converts commit time to UTC epoch nanoseconds:
    // each expected u64 timestamp must appear in the MCAP payload.
    auto reader = nexigen::recorder::SessionReader::open(g_session);
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        std::vector<std::uint64_t> commits;
        const auto collector = [](void* context, const nexigen::recorder::RecordHeader& header,
                                  std::span<const std::byte>, std::uint64_t) {
            if (header.channel_id != 0U) {
                static_cast<std::vector<std::uint64_t>*>(context)->push_back(header.commit_mono_ns);
            }
            return true;
        };
        NX_CHECK(reader->for_each(0, false, 0, 0, false, collector, &commits).has_value());
        NX_CHECK(!commits.empty());
        std::size_t found = 0;
        for (const auto commit : commits) {
            if (mcap_contains_u64(bytes, commit + 1'700'000'000'000'000'000ULL)) {
                ++found;
            }
        }
        // @scenario recorder/export#UTC timestamps
        NX_CHECK(found == commits.size());
    }
#endif
}

#if defined(NEXIGEN_HAS_MCAP)
[[nodiscard]] bool write_time_sync_fixture(const std::string& root, std::int64_t offset_ns) {
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    FixtureChannels ids{};
    const bool declared = declare_schemas(*writer) && declare_channels(*writer, ids);
    std::vector<std::byte> payload(16, std::byte{0});
    put_u64(payload, 0, 10U);
    nexigen::tracing::SpanFrame span{};
    span.start_ns = 100U;
    span.end_ns = 100U;
    span.pid = 7U;
    span.thread_id = 9U;
    std::snprintf(span.name, sizeof(span.name), "%s", "zero.span");
    const auto span_bytes =
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&span), sizeof(span));
    const bool appended =
        declared && writer->append_time_sync(offset_ns).has_value() &&
        writer->append(nexigen::recorder::RecordType::ComPayload, ids.telemetry, payload, 10U, 0, 1)
            .has_value() &&
        writer->append(nexigen::recorder::RecordType::SpanFrame, ids.trace, span_bytes, 100U, 0, 1)
            .has_value();
    return appended && writer->close().has_value();
}
#endif

[[nodiscard]] bool write_bulk_fixture(const std::string& root) {
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 22U;
    settings.write_buffer_bytes = 8192;
    settings.index_buffer_bytes = 8192;
    settings.index_stride_bytes = 4096;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    FixtureChannels ids{};
    bool ok = declare_schemas(*writer) && declare_channels(*writer, ids) &&
              writer->append_time_sync(1'700'000'000'000'000'000LL).has_value();
    const std::vector<std::byte> opaque(2048U, std::byte{0x2A});
    for (std::uint64_t index = 0; ok && index < 250U; ++index) {
        std::vector<std::byte> payload(16, std::byte{0});
        put_u64(payload, 0, index + 1U);
        ok = writer
                 ->append(nexigen::recorder::RecordType::ComPayload, ids.telemetry, payload,
                          index + 1U, index, 1)
                 .has_value();
    }
    for (std::uint64_t index = 0; ok && index < 80U; ++index) {
        ok = writer
                 ->append(nexigen::recorder::RecordType::ComPayload, ids.opaque, opaque, index + 1U,
                          index, 1)
                 .has_value();
    }
    return ok && writer->close().has_value();
}

void test_time_base_resolution() {
    const std::string valid_root = g_root + "/tb-valid";
    const std::string legacy_root = g_root + "/tb-legacy";
    NX_CHECK(write_time_base_fixture(valid_root, false));
    NX_CHECK(write_time_base_fixture(legacy_root, true));
    const std::string gap_root = g_root + "/tb-gap";
    NX_CHECK(write_time_base_fixture(gap_root, false, true));

    const auto verified = run_exporter({"verify", valid_root + "/sess"});
    NX_CHECK_RUN("time-base-verify", verified, verified.code == 0);
    NX_CHECK(verified.out.find("clean=true") != std::string::npos);

    const std::string path = g_root + "/time-base.jsonl";
    const auto run =
        run_exporter({"jsonl", valid_root + "/sess", "--dataset", "1", "--output", path});
    NX_CHECK_RUN("time-base-jsonl", run, run.code == 0);
    const auto lines = parse_lines(read_file(path));
    NX_CHECK(lines.size() == 1U);
    if (lines.size() == 1U) {
        NX_CHECK(lines[0]["time_base"] == "resolved");
        NX_CHECK(lines[0]["native_ns"] == 1'500U);
        NX_CHECK(lines[0]["native_domain"] == "device");
        NX_CHECK(lines[0]["domain_id"] == 7U);
        NX_CHECK(lines[0]["domain_epoch"] == 5U);
        NX_CHECK(lines[0]["canonical_ns"] == 2'500U);
        NX_CHECK(lines[0]["utc_ns"] == kFixtureRealtimeBase + 500U);
        NX_CHECK(lines[0].contains("tai_ns"));
        NX_CHECK(lines[0].contains("utc"));
        NX_CHECK(lines[0].contains("boot"));
    }

    const std::string gap_path = g_root + "/time-base-gap.jsonl";
    const auto gap_run =
        run_exporter({"jsonl", gap_root + "/sess", "--dataset", "1", "--output", gap_path});
    NX_CHECK_RUN("time-base-gap-jsonl", gap_run, gap_run.code == 0);
    const auto gap_lines = parse_lines(read_file(gap_path));
    NX_CHECK(gap_lines.size() == 1U);
    if (gap_lines.size() == 1U) {
        NX_CHECK(gap_lines[0]["time_base"] == "unresolved");
        NX_CHECK(!gap_lines[0].contains("utc_ns"));
        NX_CHECK(!gap_lines[0].contains("native_ns"));
    }

    const std::string legacy_path = g_root + "/time-base-legacy.jsonl";
    const auto legacy =
        run_exporter({"jsonl", legacy_root + "/sess", "--dataset", "1", "--output", legacy_path});
    NX_CHECK_RUN("time-base-legacy-jsonl", legacy, legacy.code == 0);
    const auto legacy_lines = parse_lines(read_file(legacy_path));
    NX_CHECK(legacy_lines.size() == 1U);
    if (legacy_lines.size() == 1U) {
        NX_CHECK(legacy_lines[0]["time_base"] == "legacy");
        NX_CHECK(!legacy_lines[0].contains("utc_ns"));
        NX_CHECK(!legacy_lines[0].contains("native_ns"));
        NX_CHECK(!legacy_lines[0].contains("boot"));
    }

    const std::string named_root = g_root + "/tb-domain-named";
    NX_CHECK(write_time_base_fixture(named_root, false, false, "realtime"));
    const std::string named_path = g_root + "/tb-domain-named.jsonl";
    const auto named =
        run_exporter({"jsonl", named_root + "/sess", "--dataset", "1", "--output", named_path});
    NX_CHECK_RUN("time-base-domain-named", named, named.code == 0);
    NX_CHECK(parse_lines(read_file(named_path)).size() == 1U);

    const std::string ticks_root = g_root + "/tb-ticks";
    NX_CHECK(write_time_base_fixture(ticks_root, false, false, {}, "ticks"));
    const std::string ticks_path = g_root + "/tb-ticks.jsonl";
    const auto ticks =
        run_exporter({"jsonl", ticks_root + "/sess", "--dataset", "1", "--output", ticks_path});
    NX_CHECK_RUN("time-base-ticks", ticks, ticks.code == 0);
    const auto ticks_lines = parse_lines(read_file(ticks_path));
    NX_CHECK(ticks_lines.size() == 1U);
    if (ticks_lines.size() == 1U) {
        NX_CHECK(ticks_lines[0].contains("native_ns") && ticks_lines[0]["native_ns"] == 1'500U);
    }

    const std::string other_root = g_root + "/tb-other-field";
    NX_CHECK(write_time_base_fixture(other_root, false, false, {}, "other"));
    const std::string other_path = g_root + "/tb-other-field.jsonl";
    const auto other =
        run_exporter({"jsonl", other_root + "/sess", "--dataset", "1", "--output", other_path});
    NX_CHECK_RUN("time-base-other-field", other, other.code == 0);
    const auto other_lines = parse_lines(read_file(other_path));
    NX_CHECK(other_lines.size() == 1U);
    if (other_lines.size() == 1U) {
        NX_CHECK(!other_lines[0].contains("native_ns"));
    }

    const std::string delayed_root = g_root + "/tb-delayed-utc";
    NX_CHECK(write_time_base_fixture(delayed_root, false, true, {}, "native_ticks", true));
    const std::string delayed_path = g_root + "/tb-delayed-utc.jsonl";
    const auto delayed =
        run_exporter({"jsonl", delayed_root + "/sess", "--dataset", "1", "--output", delayed_path});
    NX_CHECK_RUN("time-base-delayed-utc", delayed, delayed.code == 0);
    const auto delayed_lines = parse_lines(read_file(delayed_path));
    NX_CHECK(delayed_lines.size() == 1U);
    if (delayed_lines.size() == 1U) {
        NX_CHECK(delayed_lines[0].contains("time_base") &&
                 delayed_lines[0]["time_base"] == "unresolved");
    }

#if defined(NEXIGEN_HAS_MCAP)
    {
        const std::string mcap_path = g_root + "/tb-valid.mcap";
        const auto mcap_run = run_exporter({"extract", valid_root + "/sess", "--dataset", "1",
                                            "--format", "mcap", "--output", mcap_path});
        NX_CHECK_RUN("time-base-mcap-no-utc", mcap_run, mcap_run.code == 0);
    }
#endif
}

void test_coverage_edges() {
    // Direct helper error branches in the harness.
    NX_CHECK(read_file(g_root + "/does-not-exist").empty());
    NX_CHECK(!write_json(g_root, nlohmann::json{{"x", 1}}));
    NX_CHECK(find_entry(nlohmann::json::object(), 0U) == nullptr);
    NX_CHECK(find_entry(nlohmann::json::array(), 0U) == nullptr);
    NX_CHECK(parse_lines("{\"x\":1}").size() == 1U);

    const auto no_dataset = run_exporter({"info", g_session});
    NX_CHECK_RUN("info-no-dataset", no_dataset, no_dataset.code == 1);

    const auto multi_elementary =
        run_exporter({"extract", g_session, "--channels", "1,2", "--format", "elementary",
                      "--output", g_root + "/multi-elementary.bin"});
    NX_CHECK_RUN("multi-elementary", multi_elementary, multi_elementary.code == 2);

    const auto perfetto_unwritable =
        run_exporter({"extract", g_session, "--dataset", "2", "--format", "perfetto", "--output",
                      "/proc/nexigen-perfetto.json"});
    NX_CHECK_RUN("perfetto-unwritable", perfetto_unwritable, perfetto_unwritable.code == 1);

    const auto video_unwritable =
        run_exporter({"extract", g_session, "--dataset", "2", "--format", "elementary", "--output",
                      "/proc/nexigen-video.bin"});
    NX_CHECK_RUN("video-unwritable", video_unwritable, video_unwritable.code == 1);

#if defined(NEXIGEN_HAS_MCAP)
    {
        const auto mcap_full = run_exporter(
            {"extract", g_session, "--dataset", "1", "--format", "mcap", "--output", "/dev/full"});
        NX_CHECK_RUN("mcap-full", mcap_full, mcap_full.code == 1);
        const std::string negative_root = g_root + "/negative-offset";
        NX_CHECK(write_time_sync_fixture(negative_root, -1'000'000'000LL));
        const std::string negative_path = g_root + "/negative-offset.mcap";
        const auto negative_run =
            run_exporter({"extract", negative_root + "/sess", "--dataset", "1", "--format", "mcap",
                          "--output", negative_path});
        NX_CHECK_RUN("negative-offset-mcap", negative_run, negative_run.code == 0);
        const std::string zero_span_path = g_root + "/zero-span.json";
        const auto zero_span = run_exporter(
            {"perfetto", negative_root + "/sess", "--dataset", "4", "--output", zero_span_path});
        NX_CHECK_RUN("zero-duration-span", zero_span, zero_span.code == 0);
        const auto zero_document = parse_json(read_file(zero_span_path));
        NX_CHECK(zero_document.is_object() && zero_document.contains("traceEvents"));
        if (zero_document.is_object() && zero_document.contains("traceEvents") &&
            zero_document["traceEvents"].is_array() && !zero_document["traceEvents"].empty()) {
            NX_CHECK(zero_document["traceEvents"][0].value("dur", 1ULL) == 0ULL);
        }
    }
#endif

    const std::string bulk_root = g_root + "/bulk";
    NX_CHECK(write_bulk_fixture(bulk_root));
    const auto bulk_full =
        run_exporter({"jsonl", bulk_root + "/sess", "--dataset", "1", "--output", "/dev/full"});
    NX_CHECK_RUN("bulk-jsonl-full", bulk_full, bulk_full.code == 1);

    // Malformed trailing records are skipped, and video output failures are
    // reported for both the stream and its timestamp sidecar.
    {
        const std::string root = g_root + "/bulk-video";
        NX_CHECK(write_bulk_video_fixture(root, 100U));
        const std::string session = root + "/sess";
        const std::string normal_path = g_root + "/bulk-video.bin";
        const auto normal =
            run_exporter({"video", session, "--dataset", "1", "--output", normal_path});
        NX_CHECK_RUN("bulk-video", normal, normal.code == 0);
        const auto perfetto = run_exporter(
            {"perfetto", session, "--dataset", "1", "--output", g_root + "/bulk-video-trace.json"});
        NX_CHECK_RUN("bulk-video-perfetto", perfetto, perfetto.code == 0);
        std::error_code ec;
        const std::string full_stream = g_root + "/bulk-video-full.bin";
        std::filesystem::create_symlink("/dev/full", full_stream, ec);
        NX_CHECK(!ec);
        std::filesystem::create_symlink("/dev/null", full_stream + ".timestamps.jsonl", ec);
        NX_CHECK(!ec);
        const auto stream_failed =
            run_exporter({"video", session, "--dataset", "1", "--output", full_stream});
        NX_CHECK_RUN("bulk-video-stream-full", stream_failed, stream_failed.code == 1);
        std::filesystem::remove(full_stream, ec);
        std::filesystem::remove(full_stream + ".timestamps.jsonl", ec);
        const std::string full_sidecar = g_root + "/bulk-video-sidecar.bin";
        std::filesystem::create_symlink("/dev/null", full_sidecar, ec);
        NX_CHECK(!ec);
        std::filesystem::create_symlink("/dev/full", full_sidecar + ".timestamps.jsonl", ec);
        NX_CHECK(!ec);
        const auto sidecar_failed =
            run_exporter({"video", session, "--dataset", "1", "--output", full_sidecar});
        NX_CHECK_RUN("bulk-video-sidecar-full", sidecar_failed, sidecar_failed.code == 1);
        std::filesystem::remove(full_sidecar, ec);
        std::filesystem::remove(full_sidecar + ".timestamps.jsonl", ec);
    }

    // A corrupted record payload fails extraction for every output format.
    {
        const std::string root = g_root + "/corrupt-payload";
        NX_CHECK(copy_tree(g_session, root));
        const std::string rec = root + "/sess_000000.nxrec";
        std::fstream input(rec, std::ios::in | std::ios::out | std::ios::binary);
        NX_CHECK(input.good());
        if (input.good()) {
            input.seekg(64, std::ios::beg);
            char byte = 0;
            input.read(&byte, 1);
            byte = static_cast<char>(byte ^ 0x5A);
            input.seekp(64, std::ios::beg);
            input.write(&byte, 1);
            input.close();
            const auto perfetto = run_exporter(
                {"perfetto", root, "--dataset", "1", "--output", g_root + "/corrupt-payload.json"});
            NX_CHECK_RUN("corrupt-payload-perfetto", perfetto, perfetto.code == 1);
            const auto video = run_exporter(
                {"video", root, "--dataset", "2", "--output", g_root + "/corrupt-payload.bin"});
            NX_CHECK_RUN("corrupt-payload-video", video, video.code == 1);
#if defined(NEXIGEN_HAS_MCAP)
            const auto mcap = run_exporter({"extract", root, "--dataset", "1", "--format", "mcap",
                                            "--output", g_root + "/corrupt-payload.mcap"});
            NX_CHECK_RUN("corrupt-payload-mcap", mcap, mcap.code == 1);
#endif
        }
    }
}

/// @brief Rewrite the commit timestamp of matching records and refresh their header CRC.
[[nodiscard]] bool patch_record_headers(const std::string& rec_path,
                                        nexigen::recorder::RecordType type,
                                        std::uint32_t channel_id, std::uint64_t first_commit_ns,
                                        std::uint64_t step_ns) {
    std::fstream file(rec_path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file) {
        return false;
    }
    std::uint64_t commit = first_commit_ns;
    std::streamoff offset = 0;
    while (true) {
        file.clear();
        file.seekg(offset, std::ios::beg);
        nexigen::recorder::RecordHeader header{};
        if (!file.read(reinterpret_cast<char*>(&header), sizeof(header))) {
            return true;
        }
        if (header.magic != nexigen::recorder::kRecordMagic) {
            return true;
        }
        const std::streamoff next = offset + static_cast<std::streamoff>(sizeof(header)) +
                                    static_cast<std::streamoff>(header.payload_size);
        if (header.type == static_cast<std::uint16_t>(type) &&
            (channel_id == 0U || header.channel_id == channel_id)) {
            header.commit_mono_ns = commit;
            header.header_crc32c = nexigen::core::integrity::crc32c(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(&header),
                offsetof(nexigen::recorder::RecordHeader, header_crc32c)));
            file.seekp(offset, std::ios::beg);
            if (!file.write(reinterpret_cast<const char*>(&header), sizeof(header))) {
                return false;
            }
            file.flush();
            commit += step_ns;
        }
        offset = next;
    }
}

/// @brief Write a trace session with one gap between two spans, or three gaps.
[[nodiscard]] bool write_trace_gap_fixture(const std::string& root, std::size_t gap_count) {
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    nexigen::recorder::SchemaDeclare trace{};
    trace.id = 4;
    trace.name = "nexigen.trace.SpanFrame";
    trace.encoding = "jsonschema";
    trace.data = json_bytes(R"({"type":"object","fields":[]})");
    if (!writer->declare_schema(trace).has_value()) {
        return false;
    }
    const auto channel = writer->declare_channel(
        "test/trace", 4, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    if (!channel.has_value()) {
        return false;
    }
    const auto append_span = [&writer, &channel](std::uint64_t start, const char* name,
                                                 std::uint64_t sequence) {
        nexigen::tracing::SpanFrame span{};
        span.start_ns = start;
        span.end_ns = start + 500'000ULL;
        span.pid = 7;
        span.thread_id = 0;
        std::snprintf(span.name, sizeof(span.name), "%s", name);
        const auto bytes =
            std::span<const std::byte>(reinterpret_cast<const std::byte*>(&span), sizeof(span));
        return writer
            ->append(nexigen::recorder::RecordType::SpanFrame, *channel, bytes, start, sequence, 7)
            .has_value();
    };
    const auto append_gap =
        [&writer, &channel](std::uint64_t event_ns, std::uint64_t first, std::uint64_t lost,
                            nexigen::recorder::GapReason reason, std::uint64_t sequence) {
            nexigen::recorder::GapMarkerPayload gap{};
            gap.first_lost_sequence = first;
            gap.lost_count = lost;
            gap.reason = static_cast<std::uint16_t>(reason);
            const auto bytes =
                std::span<const std::byte>(reinterpret_cast<const std::byte*>(&gap), sizeof(gap));
            return writer
                ->append(nexigen::recorder::RecordType::GapMarker, *channel, bytes, event_ns,
                         sequence, 7)
                .has_value();
        };
    if (gap_count == 1U) {
        if (!append_span(1'000'000ULL, "span.before", 0U) ||
            !append_gap(2'000'000ULL, 11U, 3U, nexigen::recorder::GapReason::EncoderOverload, 1U) ||
            !append_span(3'000'000ULL, "span.after", 2U)) {
            return false;
        }
    } else {
        if (!append_span(1'000'000ULL, "span.before", 0U)) {
            return false;
        }
        for (std::uint64_t index = 0; index < gap_count; ++index) {
            if (!append_gap(1'500'000ULL + index * 500'000ULL, 1U + index * 3U, 3U - index,
                            nexigen::recorder::GapReason::StreamDiscontinuity, 1U + index)) {
                return false;
            }
        }
        if (!append_span(3'000'000ULL, "span.after", 1U + gap_count)) {
            return false;
        }
    }
    if (!writer->close().has_value()) {
        return false;
    }
    const std::uint64_t first_commit = gap_count == 1U ? 2'000'000ULL : 1'500'000ULL;
    return patch_record_headers(root + "/sess/sess_000000.nxrec",
                                nexigen::recorder::RecordType::GapMarker, *channel, first_commit,
                                500'000ULL);
}

/// @brief Registry/inventory and per-dataset information contracts.
void test_export_inspect_and_info_contracts() {
    const auto inspect = run_exporter({"inspect", g_session});
    NX_CHECK_RUN("focused-inspect", inspect, inspect.code == 0);
    // @scenario recorder/export#Inspect reports the registry
    NX_CHECK(inspect.out.find("schema id=1 name=nexigen.log.LogFrame") != std::string::npos);
    NX_CHECK(inspect.out.find("schema id=2 name=nexigen.video.FrameRef") != std::string::npos);
    NX_CHECK(inspect.out.find("schema id=3 name=test.Opaque") != std::string::npos);
    NX_CHECK(inspect.out.find("schema id=4 name=nexigen.trace.SpanFrame") != std::string::npos);
    NX_CHECK(inspect.out.find("channel id=1 topic=test/log") != std::string::npos);
    NX_CHECK(inspect.out.find("channel id=2 topic=test/camera") != std::string::npos);
    NX_CHECK(inspect.out.find("channel id=3 topic=test/opaque") != std::string::npos);
    NX_CHECK(inspect.out.find("channel id=4 topic=test/trace") != std::string::npos);
    NX_CHECK(inspect.out.find("codec=H265") != std::string::npos);
    NX_CHECK(inspect.out.find("segment seq=0") != std::string::npos);
    NX_CHECK(inspect.out.find("closed=true") != std::string::npos);

    const auto telem_info = run_exporter({"info", g_session, "--dataset", "1", "--json"});
    NX_CHECK_RUN("focused-info-telemetry", telem_info, telem_info.code == 0);
    const auto telemetry = parse_json(telem_info.out);
    NX_CHECK(telemetry.is_object());
    if (telemetry.is_object()) {
        // @scenario recorder/export#Telemetry dataset information
        NX_CHECK(telemetry["records"] == 3U);
        NX_CHECK(telemetry["payload_bytes"] == 48U);
        NX_CHECK(telemetry.contains("first_event_ns"));
        NX_CHECK(telemetry.contains("last_event_ns"));
        NX_CHECK(telemetry["first_event_ns"].get<std::uint64_t>() <=
                 telemetry["last_event_ns"].get<std::uint64_t>());
        NX_CHECK(telemetry.contains("first_rec_offset"));
        NX_CHECK(telemetry.contains("last_rec_offset"));
        NX_CHECK(telemetry["fields"].is_array() && telemetry["fields"].size() == 1U);
        if (telemetry["fields"].is_array() && telemetry["fields"].size() == 1U) {
            const auto& field = telemetry["fields"][0];
            NX_CHECK(field["name"] == "value");
            NX_CHECK(field["type"] == "u64");
            NX_CHECK(field["offset"] == 0U);
            NX_CHECK(field["element_size"] == 8U);
            NX_CHECK(field["count"] == 1U);
            NX_CHECK(field["stride"] == 8U);
        }
        NX_CHECK(telemetry["segments"].is_array() && telemetry["segments"].size() == 1U);
        if (telemetry["segments"].is_array() && telemetry["segments"].size() == 1U) {
            const auto& segment = telemetry["segments"][0];
            NX_CHECK(segment.contains("path"));
            NX_CHECK(segment["records"] == 3U);
            NX_CHECK(segment["bytes"] == 48U);
            NX_CHECK(segment.contains("start_event_ns"));
            NX_CHECK(segment.contains("end_event_ns"));
            NX_CHECK(segment["start_event_ns"].get<std::uint64_t>() <=
                     segment["end_event_ns"].get<std::uint64_t>());
        }
    }

    const auto telem_text = run_exporter({"info", g_session, "--dataset", "1"});
    NX_CHECK_RUN("focused-info-telemetry-text", telem_text, telem_text.code == 0);
    // @scenario recorder/export#Info needs a dataset
    NX_CHECK(telem_text.out.find("DatasetInfo(id=1, name=test/log") != std::string::npos);
    NX_CHECK(telem_text.out.find("records=3") != std::string::npos);
    NX_CHECK(telem_text.out.find("bytes=48") != std::string::npos);
    NX_CHECK(telem_text.out.find("event=[") != std::string::npos);
    NX_CHECK(telem_text.out.find("offset=[") != std::string::npos);
    NX_CHECK(telem_text.out.find("DatasetSegmentInfo(seq=0") != std::string::npos);
    NX_CHECK(telem_text.out.find("DatasetField(name=value, type=u64") != std::string::npos);

    const auto video_info = run_exporter({"info", g_session, "--dataset", "2", "--json"});
    NX_CHECK_RUN("focused-info-video", video_info, video_info.code == 0);
    const auto video = parse_json(video_info.out);
    NX_CHECK(video.is_object());
    if (video.is_object()) {
        // @scenario recorder/export#Video dataset information
        NX_CHECK(video["stream_name"] == "camera");
        NX_CHECK(video["codec"] == "H265");
        NX_CHECK(video["bitstream"] == "AnnexB");
        NX_CHECK(video["width"] == 1920U);
        NX_CHECK(video["height"] == 1080U);
        NX_CHECK(video["extradata_size"] == 3U);
        NX_CHECK(video["records"] == 2U);
        NX_CHECK(video["payload_bytes"] == 656U);
        NX_CHECK(video["first_event_ns"] == 1'000'000U);
        NX_CHECK(video["last_event_ns"] == 21'000'000U);
        NX_CHECK(video["config_epochs"].is_array() && video["config_epochs"].size() == 1U);
        if (video["config_epochs"].is_array() && video["config_epochs"].size() == 1U) {
            NX_CHECK(video["config_epochs"][0] == 1U);
        }
        NX_CHECK(video["segments"].is_array() && video["segments"].size() == 1U);
    }
}

/// @brief Common JSONL fields and explicit empty selections.
void test_export_jsonl_and_empty_contracts() {
    const std::string path = g_root + "/focused-common.jsonl";
    const auto exported = run_exporter({"jsonl", g_session, "--dataset", "1", "--output", path});
    NX_CHECK_RUN("focused-common-jsonl", exported, exported.code == 0);
    const auto lines = parse_lines(read_file(path));
    NX_CHECK(lines.size() == 3U);
    if (lines.size() == 3U) {
        // @scenario recorder/export#JSONL includes common fields
        NX_CHECK(lines[0]["type"] == 6U);
        NX_CHECK(lines[0]["channel"] == 1U);
        NX_CHECK(lines[0]["sequence"] == 0U);
        NX_CHECK(lines[0].contains("commit_mono_ns"));
        NX_CHECK(lines[0].contains("canonical_ns"));
        NX_CHECK(lines[0]["encoding"] == "jsonschema");
        NX_CHECK(lines[0]["payload"]["value"] == 10U);
    }
    const std::string opaque_path = g_root + "/focused-common-opaque.jsonl";
    const auto opaque =
        run_exporter({"jsonl", g_session, "--dataset", "3", "--output", opaque_path});
    NX_CHECK_RUN("focused-common-opaque", opaque, opaque.code == 0);
    const auto opaque_lines = parse_lines(read_file(opaque_path));
    NX_CHECK(opaque_lines.size() == 2U);
    if (opaque_lines.size() == 2U) {
        NX_CHECK(opaque_lines[0]["encoding"] == "protobuf");
        NX_CHECK(opaque_lines[0].contains("payload_base64"));
        NX_CHECK(opaque_lines[0]["sequence"] == 0U);
        NX_CHECK(opaque_lines[0].contains("commit_mono_ns"));
    }

    const std::string empty_path = g_root + "/focused-empty.jsonl";
    const auto empty = run_exporter({"extract", g_session, "--dataset", "1", "--format", "jsonl",
                                     "--start", "9000000000000000000", "--output", empty_path});
    // @scenario recorder/export#Empty selection is explicit
    NX_CHECK_RUN("focused-empty-selection", empty, empty.code == 0);
    NX_CHECK(file_size(empty_path) == 0U);
}

/// @brief Record CRC and video CRC failures exit non-zero with diagnostics.
void test_export_integrity_contracts() {
    const std::string record_root = g_root + "/focused-record-crc";
    NX_CHECK(copy_tree(g_session, record_root));
    const std::string rec = record_root + "/sess_000000.nxrec";
    std::streamoff payload_offset = -1;
    std::uint64_t record_offset = 0;
    {
        std::ifstream input(rec, std::ios::binary);
        while (input) {
            const std::streamoff position = input.tellg();
            nexigen::recorder::RecordHeader header{};
            if (!input.read(reinterpret_cast<char*>(&header), sizeof(header))) {
                break;
            }
            if (header.magic != nexigen::recorder::kRecordMagic) {
                break;
            }
            if (header.type ==
                    static_cast<std::uint16_t>(nexigen::recorder::RecordType::ComPayload) &&
                header.channel_id == 1U) {
                record_offset = static_cast<std::uint64_t>(position);
                payload_offset = position + static_cast<std::streamoff>(sizeof(header));
                break;
            }
            input.seekg(position + static_cast<std::streamoff>(sizeof(header)) +
                            static_cast<std::streamoff>(header.payload_size),
                        std::ios::beg);
        }
    }
    NX_CHECK(payload_offset > 0);
    if (payload_offset > 0) {
        std::fstream file(rec, std::ios::in | std::ios::out | std::ios::binary);
        NX_CHECK(file.good());
        if (file.good()) {
            char byte = 0;
            file.seekg(payload_offset, std::ios::beg);
            file.read(&byte, 1);
            byte = static_cast<char>(byte ^ 0x5A);
            file.seekp(payload_offset, std::ios::beg);
            file.write(&byte, 1);
        }
    }
    const auto verify_record = run_exporter({"verify", record_root});
    // @scenario recorder/export#Record CRC mismatch
    NX_CHECK_RUN("focused-record-crc-verify", verify_record, verify_record.code == 1);
    NX_CHECK(verify_record.err.find("verification failed") != std::string::npos);
    NX_CHECK(verify_record.err.find("SecurityError") != std::string::npos);
    NX_CHECK(verify_record.err.find("segment=0") != std::string::npos);
    NX_CHECK(verify_record.err.find("offset=" + std::to_string(static_cast<unsigned long long>(
                                                    record_offset))) != std::string::npos);
    NX_CHECK(verify_record.err.find("channel=1") != std::string::npos);

    const std::string video_root = g_root + "/focused-video-crc";
    NX_CHECK(copy_tree(g_session, video_root));
    const std::string vid = video_root + "/sess_000000.nxvid";
    {
        std::fstream file(vid, std::ios::in | std::ios::out | std::ios::binary);
        NX_CHECK(file.good());
        if (file.good()) {
            char first = 0;
            file.read(&first, 1);
            const char flipped = static_cast<char>(first ^ 0x5A);
            file.seekp(0, std::ios::beg);
            file.write(&flipped, 1);
        }
    }
    const auto extract_video =
        run_exporter({"video", video_root, "--dataset", "2", "--output", g_root + "/focused.h265"});
    // @scenario recorder/export#Frame integrity is checked
    NX_CHECK_RUN("focused-video-crc-extract", extract_video, extract_video.code == 1);
    NX_CHECK(extract_video.err.find("video extraction failed") != std::string::npos);
    const auto verify_video = run_exporter({"verify", video_root});
    // @scenario recorder/export#Video CRC mismatch
    NX_CHECK_RUN("focused-video-crc-verify", verify_video, verify_video.code == 1);
    NX_CHECK(verify_video.err.find("SecurityError") != std::string::npos);
    NX_CHECK(verify_video.err.find("segment=0") != std::string::npos);
    NX_CHECK(verify_video.err.find("offset=") != std::string::npos);
    NX_CHECK(verify_video.err.find("channel=2") != std::string::npos);
}

/// @brief Gap markers are explicit in JSONL and Perfetto at their positions.
void test_export_perfetto_gap_contracts() {
    const std::string one_root = g_root + "/focused-gap-one";
    NX_CHECK(write_trace_gap_fixture(one_root, 1U));
    const std::string one_session = one_root + "/sess";

    const std::string jsonl_path = g_root + "/focused-gap.jsonl";
    const auto jsonl =
        run_exporter({"jsonl", one_session, "--dataset", "1", "--output", jsonl_path});
    NX_CHECK_RUN("focused-gap-jsonl", jsonl, jsonl.code == 0);
    const auto jsonl_lines = parse_lines(read_file(jsonl_path));
    NX_CHECK(jsonl_lines.size() == 3U);
    if (jsonl_lines.size() == 3U) {
        const auto& gap_line = jsonl_lines[1];
        // @scenario recorder/export#Gap object is explicit
        NX_CHECK(gap_line["type"] == 9U);
        NX_CHECK(gap_line["commit_mono_ns"] == 2'000'000U);
        NX_CHECK(gap_line["payload"]["first_lost_sequence"] == 11U);
        NX_CHECK(gap_line["payload"]["lost_count"] == 3U);
        NX_CHECK(gap_line["payload"]["reason"] ==
                 static_cast<std::uint16_t>(nexigen::recorder::GapReason::EncoderOverload));
    }

    const std::string perfetto_path = g_root + "/focused-gap.json";
    const auto perfetto =
        run_exporter({"perfetto", one_session, "--dataset", "1", "--output", perfetto_path});
    NX_CHECK_RUN("focused-gap-perfetto", perfetto, perfetto.code == 0);
    const auto document = parse_json(read_file(perfetto_path));
    NX_CHECK(document.is_object());
    if (document.is_object()) {
        const auto& events = document["traceEvents"];
        NX_CHECK(events.is_array() && events.size() == 3U);
        if (events.is_array() && events.size() == 3U) {
            // @scenario recorder/export#Gap keeps its position
            NX_CHECK(events[0]["name"] == "span.before");
            NX_CHECK(events[1]["name"] == "gap");
            NX_CHECK(events[2]["name"] == "span.after");
            NX_CHECK(events[0]["ts"] == 1'000U);
            NX_CHECK(events[1]["ts"] == 2'000U);
            NX_CHECK(events[2]["ts"] == 3'000U);
            NX_CHECK(events[1]["pid"] == events[0]["pid"]);
            NX_CHECK(events[1]["pid"] == events[2]["pid"]);
            NX_CHECK(events[1]["tid"] == events[0]["tid"]);
            NX_CHECK(events[1]["tid"] == events[2]["tid"]);
            // @scenario recorder/export#Gap appears in Perfetto output
            NX_CHECK(events[1]["args"]["first_lost_sequence"] == 11U);
            NX_CHECK(events[1]["args"]["lost_count"] == 3U);
            NX_CHECK(events[1]["args"]["reason"] ==
                     static_cast<std::uint16_t>(nexigen::recorder::GapReason::EncoderOverload));
        }
    }

    const std::string three_root = g_root + "/focused-gap-three";
    NX_CHECK(write_trace_gap_fixture(three_root, 3U));
    const std::string three_path = g_root + "/focused-gap-three.json";
    const auto three =
        run_exporter({"perfetto", three_root + "/sess", "--dataset", "1", "--output", three_path});
    NX_CHECK_RUN("focused-gap-three", three, three.code == 0);
    const auto three_doc = parse_json(read_file(three_path));
    std::size_t gap_events = 0;
    if (three_doc.is_object() && three_doc.contains("traceEvents") &&
        three_doc["traceEvents"].is_array()) {
        for (const auto& event : three_doc["traceEvents"]) {
            if (event.is_object() && event.value("name", "") == "gap") {
                ++gap_events;
                NX_CHECK(event["args"].contains("first_lost_sequence"));
                NX_CHECK(event["args"].contains("lost_count"));
                NX_CHECK(event["args"].contains("reason"));
            }
        }
    }
    // @scenario recorder/export#Every gap is emitted
    NX_CHECK(gap_events == 3U);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <nexigen-export> [mcap-on|mcap-off]\n", argv[0]);
        return 2;
    }
    g_exporter = argv[1];

    std::error_code error;
    // Respect TMPDIR: CI images and sandboxes rarely pre-create a fixed prefix.
    const auto temp_base = std::filesystem::temp_directory_path(error);
    const std::string base = error ? std::string{"/tmp"} : temp_base.string();
    std::string pattern = base + "/nexigen_export_cli_XXXXXX";
    std::vector<char> pattern_buffer(pattern.begin(), pattern.end());
    pattern_buffer.push_back('\0');
    char* created = ::mkdtemp(pattern_buffer.data());
    if (created == nullptr) {
        std::fprintf(stderr, "cannot create temporary session root\n");
        return 2;
    }
    g_root = created;
    g_session = g_root + "/sess";
    if (!write_fixture()) {
        std::fprintf(stderr, "cannot create the fixture session under %s\n", g_root.c_str());
        return 2;
    }

    test_help_and_usage();
    test_error_contract();
    test_corrupt_artifacts();
    test_list_and_inspect();
    test_info();
    test_jsonl_and_ranges();
    test_perfetto();
    test_video();
    test_multiple_video_streams();
    test_format_rejections();
    test_verify();
    test_relocated_session();
    test_unclosed_session();
    test_inspection_ignores_video_bytes();
    test_gap_jsonl();
    test_video_codecs();
    test_missing_video_metadata();
    test_time_base_resolution();
    test_mcap();
    test_coverage_edges();
    test_export_inspect_and_info_contracts();
    test_export_jsonl_and_empty_contracts();
    test_export_integrity_contracts();
    test_export_perfetto_gap_contracts();

    std::printf("export CLI tests: %d checks, %d failed\n", g_checks, g_failures);
    if (std::getenv("NEXIGEN_EXPORT_CLI_KEEP") == nullptr) {
        std::filesystem::remove_all(g_root, error);
    }
    return g_failures == 0 ? 0 : 1;
}
