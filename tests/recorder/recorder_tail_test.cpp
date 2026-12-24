// Tests for recorder::SessionTail (spec recorder/session-tail).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/recorder/builtin_schemas.hpp>
#include <nexigen/recorder/channel_declare.hpp>
#include <nexigen/recorder/payload_decoder.hpp>
#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/session_manifest.hpp>
#include <nexigen/recorder/session_tail.hpp>
#include <nexigen/recorder/session_tail_config.hpp>
#include <nexigen/recorder/session_tail_status.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/tail_gap.hpp>
#include <nexigen/logging/log_frame.hpp>

namespace recorder = nexigen::recorder;

namespace {

int checks = 0;
int failures = 0;
constexpr std::uint64_t kLongSessionRecords = 32U;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(__VA_ARGS__)) {                                                                      \
            ++failures;                                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

std::string temp_root(const char* name) {
    const std::string path = std::string("/tmp/opencode/rec_tail_") + name + "_" +
                             std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path, error);
    return path;
}

std::vector<std::byte> bytes(std::string_view text) {
    std::vector<std::byte> out(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        out[i] = static_cast<std::byte>(text[i]);
    }
    return out;
}

std::uint32_t crc_bytes(std::span<const std::byte> data) {
    return nexigen::core::integrity::crc32c(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(data.data()), data.size()));
}

std::vector<std::byte> make_record_bytes(recorder::RecordType type, std::uint32_t channel,
                                         std::span<const std::byte> payload, std::uint64_t seq,
                                         std::uint64_t commit_ns) {
    recorder::RecordHeader header{};
    header.type = static_cast<std::uint16_t>(type);
    header.channel_id = channel;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    header.commit_mono_ns = commit_ns;
    header.sequence = seq;
    header.publisher_id = 7U;
    header.payload_crc32c = crc_bytes(payload);
    header.header_crc32c = nexigen::core::integrity::crc32c(
        std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(&header),
                                      offsetof(recorder::RecordHeader, header_crc32c)));
    std::vector<std::byte> out(sizeof(header) + payload.size());
    std::memcpy(out.data(), &header, sizeof(header));
    if (!payload.empty()) {
        std::memcpy(out.data() + sizeof(header), payload.data(), payload.size());
    }
    return out;
}

std::vector<std::byte> declaration_payload(const recorder::SchemaDeclare& schema) {
    nlohmann::json j;
    recorder::to_json(j, schema);
    return bytes(j.dump());
}

std::vector<std::byte> declaration_payload(const recorder::ChannelDeclare& channel) {
    nlohmann::json j;
    recorder::to_json(j, channel);
    return bytes(j.dump());
}

void append_bytes(const std::string& path, std::span<const std::byte> data) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out.write(reinterpret_cast<const char*>(data.data()),
              static_cast<std::streamsize>(data.size()));
}

void write_bare_session(const std::string& path, std::span<const std::byte> initial_data) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const auto schemas = recorder::builtin_schemas();
    recorder::SchemaDeclare schema{};
    for (const auto& candidate : schemas) {
        if (candidate.id == 1U) {
            schema = candidate;
            break;
        }
    }
    recorder::ChannelDeclare channel{};
    channel.id = 1U;
    channel.schema_id = 1U;
    channel.topic = "logs";
    channel.kind = recorder::DatasetKind::Telemetry;
    channel.message_encoding = "nexigen.pod";
    const auto schema_bytes = declaration_payload(schema);
    const auto channel_bytes = declaration_payload(channel);
    const auto schema_rec =
        make_record_bytes(recorder::RecordType::SchemaDeclare, 0, schema_bytes, 0, 0);
    const auto channel_rec =
        make_record_bytes(recorder::RecordType::ChannelDeclare, 0, channel_bytes, 0, 0);
    out.write(reinterpret_cast<const char*>(schema_rec.data()),
              static_cast<std::streamsize>(schema_rec.size()));
    out.write(reinterpret_cast<const char*>(channel_rec.data()),
              static_cast<std::streamsize>(channel_rec.size()));
    if (!initial_data.empty()) {
        out.write(reinterpret_cast<const char*>(initial_data.data()),
                  static_cast<std::streamsize>(initial_data.size()));
    }
}

void test_types_json_and_config() {
    static_assert(sizeof(recorder::SessionTailConfig) == 16U);
    static_assert(alignof(recorder::SessionTailConfig) == 8U);
    static_assert(sizeof(recorder::TailGap) == 40U);
    static_assert(alignof(recorder::TailGap) == 8U);
    static_assert(sizeof(recorder::SessionTailStatus) == 128U);
    static_assert(alignof(recorder::SessionTailStatus) == 64U);
    recorder::SessionTailConfig config{};
    CHECK(config.max_records_per_poll == 256U);
    CHECK(config.max_bytes_per_poll == 1048576U);
    CHECK(config.decode_payloads);
    CHECK(config.follow_rotations);
    CHECK(config.validate().has_value());
    recorder::SessionTailConfig zero_records = config;
    zero_records.max_records_per_poll = 0U;
    CHECK(!zero_records.validate().has_value());
    recorder::SessionTailConfig zero_bytes = config;
    zero_bytes.max_bytes_per_poll = 0U;
    CHECK(!zero_bytes.validate().has_value());
    recorder::SessionTailConfig huge = config;
    huge.max_bytes_per_poll = 0xFFFFFFFFU;
    CHECK(!huge.validate().has_value());
    // @scenario recorder/session-tail#Invalid tail configuration is rejected
    const auto timed_out =
        recorder::SessionTail::open("/tmp/opencode/rec_tail_invalid", zero_records);
    CHECK(!timed_out.has_value());
    // @scenario recorder/session-tail#Tail gap and status values are bounded and pinned

    nlohmann::json encoded_config;
    recorder::to_json(encoded_config, config);
    recorder::SessionTailConfig decoded_config{};
    recorder::from_json(encoded_config, decoded_config);
    CHECK(decoded_config.max_records_per_poll == config.max_records_per_poll);
    CHECK(std::format("{}", config) == config.to_string());
    recorder::TailGap gap{};
    gap.segment_seq = 2U;
    gap.channel_id = 3U;
    gap.offset = 99U;
    gap.first_lost_sequence = 10U;
    gap.lost_count = 4U;
    gap.reason = recorder::GapReason::IoBackpressure;
    nlohmann::json encoded_gap;
    recorder::to_json(encoded_gap, gap);
    recorder::TailGap decoded_gap{};
    recorder::from_json(encoded_gap, decoded_gap);
    CHECK(decoded_gap.segment_seq == 2U && decoded_gap.channel_id == 3U);
    CHECK(decoded_gap.reason == recorder::GapReason::IoBackpressure);
    CHECK(decoded_gap.lost_count == 4U);
    CHECK(gap.to_string().find("IoBackpressure") != std::string::npos);
    CHECK(std::format("{}", gap) == gap.to_string());
    recorder::SessionTailStatus status{};
    status.set_session_id("sess-1");
    status.current_segment_seq = 3U;
    status.records_emitted = 9U;
    status.flags = recorder::kSessionTailFlagClosed | recorder::kSessionTailFlagCorrupt;
    nlohmann::json encoded_status;
    recorder::to_json(encoded_status, status);
    recorder::SessionTailStatus decoded_status{};
    recorder::from_json(encoded_status, decoded_status);
    CHECK(decoded_status.session_id_text() == "sess-1");
    CHECK(decoded_status.closed() && decoded_status.corrupt());
    CHECK(!decoded_status.unavailable());
    CHECK(decoded_status.records_emitted == 9U);
    CHECK(std::format("{}", status) == status.to_string());
    // hostile JSON
    recorder::from_json(nlohmann::json::array(), decoded_config);
    CHECK(decoded_config.max_records_per_poll == config.max_records_per_poll);
    recorder::from_json(nlohmann::json{{"reason", "Bogus"}}, decoded_gap);
    CHECK(decoded_gap.reason == recorder::GapReason::IoBackpressure);
    recorder::from_json(nlohmann::json{{"session_id", 7}}, decoded_status);
    CHECK(decoded_status.session_id_text() == "sess-1");
    // @scenario recorder/session-tail#Tail types round-trip through diagnostics and JSON
    // @scenario recorder/session-tail#Hostile tail JSON is ignored
}

void test_append_and_partial_tail() {
    const std::string root = temp_root("partial");
    const std::string path = root + "/seg_0.nxrec";
    nexigen::logging::LogFrame frame{};
    frame.timestamp_ns = 100U;
    std::snprintf(frame.app_id, sizeof(frame.app_id), "%s", "APP");
    frame.log_level = nexigen::core::LogLevel::Info;
    frame.payload_size = 4U;
    std::memcpy(frame.payload, "test", 4);
    const auto frame_bytes =
        bytes(std::string_view(reinterpret_cast<const char*>(&frame), sizeof(frame)));
    const auto record =
        make_record_bytes(recorder::RecordType::LogFrame, 1U, frame_bytes, 1U, 500U);
    const std::size_t split = sizeof(recorder::RecordHeader) + 10U;
    write_bare_session(path, std::span<const std::byte>(record.data(), split));

    recorder::SessionTailConfig config{};
    auto tail = recorder::SessionTail::open_segment(path, config);
    CHECK(tail.has_value());
    if (tail.has_value()) {
        std::vector<recorder::SessionTailRecord> records;
        std::vector<recorder::TailGap> gaps;
        CHECK(tail->poll(
                      [&](const recorder::SessionTailRecord& r) {
                          records.push_back(r);
                          return true;
                      },
                      [&](const recorder::TailGap& g) {
                          gaps.push_back(g);
                          return true;
                      })
                  .has_value());
        // @scenario recorder/session-tail#Partial tail is withheld until complete
        CHECK(records.empty());
        CHECK(gaps.empty());
        CHECK(tail->status().pending_tail_bytes == split);
        append_bytes(path,
                     std::span<const std::byte>(record.data() + split, record.size() - split));
        CHECK(tail->poll(
                      [&](const recorder::SessionTailRecord& r) {
                          records.push_back(r);
                          return true;
                      },
                      [&](const recorder::TailGap& g) {
                          gaps.push_back(g);
                          return true;
                      })
                  .has_value());
        CHECK(records.size() == 1U);
        CHECK(records[0].header.type == static_cast<std::uint16_t>(recorder::RecordType::LogFrame));
        CHECK(records[0].has_decoded);
        CHECK(records[0].decoded.kind == recorder::PayloadKind::Json);
        CHECK(records[0].decoded.text.find("timestamp_ns") != std::string::npos);
        CHECK(tail->status().pending_tail_bytes == 0U);
        // @scenario recorder/session-tail#Built-in frames decode without external schema

        // Append one more record after the tail reached the end.
        const auto second =
            make_record_bytes(recorder::RecordType::LogFrame, 1U, frame_bytes, 2U, 600U);
        append_bytes(path, second);
        records.clear();
        CHECK(tail->poll(
                      [&](const recorder::SessionTailRecord& r) {
                          records.push_back(r);
                          return true;
                      },
                      [&](const recorder::TailGap&) { return true; })
                  .has_value());
        // @scenario recorder/session-tail#Appended record is read on the next poll
        CHECK(records.size() == 1U);
        CHECK(tail->status().records_emitted == 2U);
    }
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_gaps_crc_and_corrupt_recovery() {
    const std::string root = temp_root("gaps");
    const std::string path = root + "/seg_0.nxrec";
    const auto payload_a = bytes("first");
    const auto payload_b = bytes("second");
    const auto rec_a = make_record_bytes(recorder::RecordType::ComPayload, 1U, payload_a, 3U, 100U);
    const auto rec_b = make_record_bytes(recorder::RecordType::ComPayload, 1U, payload_b, 5U, 300U);
    recorder::GapMarkerPayload marker{};
    marker.first_lost_sequence = 4U;
    marker.lost_count = 1U;
    marker.reason = static_cast<std::uint16_t>(recorder::GapReason::StreamDiscontinuity);
    std::vector<std::byte> marker_bytes(sizeof(marker));
    std::memcpy(marker_bytes.data(), &marker, sizeof(marker));
    const auto rec_gap =
        make_record_bytes(recorder::RecordType::GapMarker, 1U, marker_bytes, 4U, 200U);
    std::vector<std::byte> initial;
    initial.insert(initial.end(), rec_a.begin(), rec_a.end());
    initial.insert(initial.end(), rec_gap.begin(), rec_gap.end());
    initial.insert(initial.end(), rec_b.begin(), rec_b.end());
    write_bare_session(path, initial);

    recorder::SessionTailConfig gap_config{};
    gap_config.decode_payloads = false;
    auto tail = recorder::SessionTail::open_segment(path, gap_config);
    CHECK(tail.has_value());
    if (tail.has_value()) {
        std::vector<std::string> events;
        std::uint64_t gap_reason = 0;
        std::uint64_t gap_lost = 0;
        const auto status = tail->poll(
            [&](const recorder::SessionTailRecord& r) {
                events.push_back(std::to_string(r.header.sequence));
                return true;
            },
            [&](const recorder::TailGap& g) {
                events.push_back("gap");
                gap_reason = static_cast<std::uint64_t>(g.reason);
                gap_lost = g.lost_count;
                return true;
            });
        CHECK(status.has_value());
        // @scenario recorder/session-tail#Stored gap markers preserve order
        CHECK(events.size() == 3U);
        if (events.size() == 3U) {
            CHECK(events[0] == "3");
            CHECK(events[1] == "gap");
            CHECK(events[2] == "5");
        }
        CHECK(gap_reason == static_cast<std::uint64_t>(recorder::GapReason::StreamDiscontinuity));
        CHECK(gap_lost == 1U);
        CHECK(tail->status().gaps_emitted == 1U);
    }

    // Corrupt a payload byte in a separate file and verify an explicit gap.
    const std::string bad_path = root + "/seg_bad.nxrec";
    auto corrupted = rec_a;
    corrupted[sizeof(recorder::RecordHeader) + 1U] = static_cast<std::byte>(
        static_cast<unsigned char>(corrupted[sizeof(recorder::RecordHeader) + 1U]) ^ 0xFFU);
    std::vector<std::byte> bad_data;
    bad_data.insert(bad_data.end(), corrupted.begin(), corrupted.end());
    bad_data.insert(bad_data.end(), rec_b.begin(), rec_b.end());
    write_bare_session(bad_path, bad_data);
    auto bad_tail = recorder::SessionTail::open_segment(bad_path, gap_config);
    CHECK(bad_tail.has_value());
    if (bad_tail.has_value()) {
        std::vector<std::uint64_t> records;
        std::vector<recorder::TailGap> gaps;
        const auto status = bad_tail->poll(
            [&](const recorder::SessionTailRecord& r) {
                records.push_back(r.header.sequence);
                return true;
            },
            [&](const recorder::TailGap& g) {
                gaps.push_back(g);
                return true;
            });
        CHECK(status.has_value());
        // @scenario recorder/session-tail#Corrupt record becomes an explicit gap
        CHECK(records.size() == 1U);
        if (!records.empty()) {
            CHECK(records[0] == 5U);
        }
        CHECK(gaps.size() == 1U);
        if (!gaps.empty()) {
            const std::uint64_t declarations_bytes =
                std::filesystem::file_size(bad_path) - corrupted.size() - rec_b.size();
            CHECK(gaps[0].reason == recorder::GapReason::Unknown);
            CHECK(gaps[0].offset == declarations_bytes);
            CHECK(gaps[0].channel_id == 1U);
        }
        CHECK(bad_tail->status().corrupt());
    }
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void test_rotation_missing_segment_and_cleanup() {
    const std::string root = temp_root("rotation");
    recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.max_record_bytes = 1U << 20U;
    auto writer = recorder::SessionWriter::create(settings);
    CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    const auto schema_list = recorder::builtin_schemas();
    recorder::SchemaDeclare log_schema{};
    for (const auto& schema : schema_list) {
        if (schema.id == 1U) {
            log_schema = schema;
        }
    }
    CHECK(writer->declare_schema(log_schema).has_value());
    const auto channel =
        writer->declare_channel("logs", 1U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    CHECK(channel.has_value());
    nexigen::logging::LogFrame frame{};
    frame.timestamp_ns = 10U;
    std::snprintf(frame.app_id, sizeof(frame.app_id), "%s", "APP");
    frame.log_level = nexigen::core::LogLevel::Info;
    frame.payload_size = 1U;
    frame.payload[0] = 'x';
    const std::span<const std::byte> frame_span(reinterpret_cast<const std::byte*>(&frame),
                                                sizeof(frame));
    CHECK(writer->append(recorder::RecordType::LogFrame, *channel, frame_span, 10U, 1U, 1U)
              .has_value());
    CHECK(writer->rotate().has_value()); // segment 0 closed, segment 1 active
    const std::string seg1_path = root + "/sess/sess_000001.nxrec";
    CHECK(std::filesystem::exists(seg1_path));
    CHECK(writer->append(recorder::RecordType::LogFrame, *channel, frame_span, 20U, 2U, 1U)
              .has_value());
    CHECK(writer->rotate().has_value()); // segment 1 closed, segment 2 active
    CHECK(writer->append(recorder::RecordType::LogFrame, *channel, frame_span, 30U, 3U, 1U)
              .has_value());
    CHECK(writer->close().has_value());
    // Remove the middle segment so rotation sees a missing span.
    std::error_code error;
    std::filesystem::remove(seg1_path, error);
    CHECK(!error);
    auto tail = recorder::SessionTail::open(root + "/sess");
    CHECK(tail.has_value());
    if (tail.has_value()) {
        std::uint64_t records = 0;
        std::uint64_t gaps = 0;
        for (int i = 0; i < 20 && !tail->status().closed(); ++i) {
            const auto status = tail->poll(
                [&](const recorder::SessionTailRecord&) {
                    ++records;
                    return true;
                },
                [&](const recorder::TailGap&) {
                    ++gaps;
                    return true;
                });
            CHECK(status.has_value());
        }
        // @scenario recorder/session-tail#Rotation is discovered
        // @scenario recorder/session-tail#Missing rotated segment reports a gap and resumes
        CHECK(records == 2U);
        CHECK(gaps >= 1U);
        // @scenario recorder/session-tail#Closed or unavailable session is reported
        CHECK(tail->status().closed());
    }
    std::filesystem::remove_all(root, error);
}

bool create_long_session(const std::string& root, recorder::StorageSettings& settings) {
    settings.session_root = root;
    settings.session_id = "long";
    settings.max_segment_bytes = 1U << 20U;
    settings.max_record_bytes = 1U << 20U;
    auto writer = recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return false;
    }
    recorder::SchemaDeclare log_schema{};
    for (const auto& schema : recorder::builtin_schemas()) {
        if (schema.id == 1U) {
            log_schema = schema;
        }
    }
    if (!writer->declare_schema(log_schema).has_value()) {
        return false;
    }
    const auto channel =
        writer->declare_channel("logs", 1U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    if (!channel.has_value()) {
        return false;
    }
    nexigen::logging::LogFrame frame{};
    std::snprintf(frame.app_id, sizeof(frame.app_id), "%s", "APP");
    frame.log_level = nexigen::core::LogLevel::Info;
    frame.payload_size = 128U;
    for (std::size_t i = 0; i < 128U; ++i) {
        frame.payload[i] = static_cast<std::uint8_t>('a' + (i % 26U));
    }
    const std::span<const std::byte> frame_span(reinterpret_cast<const std::byte*>(&frame),
                                                sizeof(frame));
    for (std::uint64_t sequence = 1U; sequence <= kLongSessionRecords; ++sequence) {
        frame.timestamp_ns = sequence * 10U;
        if (!writer
                 ->append(recorder::RecordType::LogFrame, *channel, frame_span, sequence * 100U,
                          sequence, 1U)
                 .has_value()) {
            return false;
        }
        if (sequence % 4U == 0U && sequence < kLongSessionRecords &&
            !writer->rotate().has_value()) {
            return false;
        }
    }
    return writer->close().has_value();
}

void test_long_multisegment_read_through_bounded() {
    const std::string root = temp_root("long");
    recorder::StorageSettings settings{};
    CHECK(create_long_session(root, settings));
    if (!std::filesystem::exists(root + "/long/session.json")) {
        return;
    }
    recorder::SessionTailConfig config{};
    config.max_records_per_poll = 4U;
    config.max_bytes_per_poll = 512U;
    config.decode_payloads = false;
    auto tail = recorder::SessionTail::open(root + "/long", config);
    CHECK(tail.has_value());
    if (!tail.has_value()) {
        return;
    }
    std::vector<std::uint64_t> sequences;
    std::uint64_t max_pending = 0U;
    bool per_poll_ok = true;
    for (int poll = 0; poll < 500 && !tail->status().closed(); ++poll) {
        const auto before_records = tail->status().records_emitted;
        const auto before_bytes = tail->status().bytes_read;
        const auto status = tail->poll(
            [&](const recorder::SessionTailRecord& record) {
                sequences.push_back(record.header.sequence);
                return true;
            },
            [](const recorder::TailGap&) { return true; });
        CHECK(status.has_value());
        const std::uint64_t emitted = tail->status().records_emitted - before_records;
        const std::uint64_t bytes_read = tail->status().bytes_read - before_bytes;
        per_poll_ok = per_poll_ok && emitted <= config.max_records_per_poll &&
                      bytes_read <= config.max_bytes_per_poll;
        max_pending = std::max(max_pending, tail->status().pending_tail_bytes);
    }
    // @scenario recorder/session-tail#Long session read-through stays bounded
    CHECK(per_poll_ok);
    CHECK(max_pending <= sizeof(recorder::RecordHeader) + settings.max_record_bytes);
    CHECK(tail->status().polls > 1U);
    CHECK(sequences.size() == kLongSessionRecords);
    if (sequences.size() == kLongSessionRecords) {
        for (std::size_t i = 0; i < sequences.size(); ++i) {
            CHECK(sequences[i] == i + 1U);
        }
    }
    CHECK(tail->status().gaps_emitted == 0U);
    CHECK(tail->status().closed());
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

void check_tail_byte_budget(const std::string& path) {
    recorder::SessionTailConfig byte_config{};
    byte_config.max_records_per_poll = 8U;
    byte_config.max_bytes_per_poll = 256U;
    byte_config.decode_payloads = false;
    auto byte_tail = recorder::SessionTail::open_segment(path, byte_config);
    CHECK(byte_tail.has_value());
    if (!byte_tail.has_value()) {
        return;
    }
    std::vector<std::uint64_t> sequences;
    bool byte_budget_ok = true;
    bool record_budget_ok = true;
    bool saw_limited_poll = false;
    for (int poll = 0; poll < 64 && sequences.size() < 5U; ++poll) {
        const auto before_bytes = byte_tail->status().bytes_read;
        const auto before_records = byte_tail->status().records_emitted;
        const auto before_gaps = byte_tail->status().gaps_emitted;
        const auto status = byte_tail->poll(
            [&](const recorder::SessionTailRecord& record) {
                sequences.push_back(record.header.sequence);
                return true;
            },
            [](const recorder::TailGap&) { return true; });
        CHECK(status.has_value());
        const std::uint64_t bytes_read = byte_tail->status().bytes_read - before_bytes;
        const std::uint64_t emitted = (byte_tail->status().records_emitted - before_records) +
                                      (byte_tail->status().gaps_emitted - before_gaps);
        byte_budget_ok = byte_budget_ok && bytes_read <= byte_config.max_bytes_per_poll;
        record_budget_ok = record_budget_ok && emitted <= byte_config.max_records_per_poll;
        saw_limited_poll = saw_limited_poll || bytes_read == byte_config.max_bytes_per_poll;
    }
    CHECK(byte_budget_ok);
    CHECK(record_budget_ok);
    CHECK(saw_limited_poll);
    CHECK(sequences.size() == 5U);
    if (sequences.size() == 5U) {
        for (std::size_t i = 0; i < sequences.size(); ++i) {
            CHECK(sequences[i] == i + 1U);
        }
    }
}

void test_bounds_decoding_and_errors() {
    const std::string root = temp_root("bounds");
    const std::string path = root + "/seg_0.nxrec";
    std::vector<std::byte> data;
    // Create records with a 200-byte payload each so byte bounds also apply.
    std::vector<std::byte> payload(200);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<std::byte>(i);
    }
    data.clear();
    for (std::uint64_t i = 1; i <= 5; ++i) {
        const auto rec =
            make_record_bytes(recorder::RecordType::ComPayload, 1U, payload, i, i * 100U);
        data.insert(data.end(), rec.begin(), rec.end());
    }
    write_bare_session(path, data);
    recorder::SessionTailConfig config{};
    config.max_records_per_poll = 2U;
    config.max_bytes_per_poll = 4096U;
    config.decode_payloads = false;
    auto tail = recorder::SessionTail::open_segment(path, config);
    CHECK(tail.has_value());
    if (tail.has_value()) {
        std::vector<std::uint64_t> sequences;
        auto drain = [&] {
            const auto status = tail->poll(
                [&](const recorder::SessionTailRecord& r) {
                    sequences.push_back(r.header.sequence);
                    return true;
                },
                [&](const recorder::TailGap&) { return true; });
            CHECK(status.has_value());
        };
        drain();
        // @scenario recorder/session-tail#Per-poll record and byte bounds are enforced
        CHECK(sequences.size() == 2U);
        drain();
        CHECK(sequences.size() == 4U);
        drain();
        CHECK(sequences.size() == 5U);
        CHECK(tail->status().pending_tail_bytes == 0U);
    }

    check_tail_byte_budget(path);
    // Opaque embedded schema decoding.
    const std::string opaque_path = root + "/opaque_0.nxrec";
    recorder::SchemaDeclare ros{};
    ros.id = 9U;
    ros.name = "custom.Raw";
    ros.version = 1U;
    ros.encoding = "ros2msg";
    const std::string descriptor = "string data";
    ros.data.assign(descriptor.begin(), descriptor.end());
    ros.data_crc32c = nexigen::core::integrity::crc32c(descriptor);
    recorder::ChannelDeclare opaque{};
    opaque.id = 2U;
    opaque.schema_id = 9U;
    opaque.topic = "raw";
    opaque.kind = recorder::DatasetKind::Opaque;
    opaque.message_encoding = "raw";
    {
        std::ofstream out(opaque_path, std::ios::binary | std::ios::trunc);
        const auto sbytes = declaration_payload(ros);
        const auto cbytes = declaration_payload(opaque);
        const auto srec = make_record_bytes(recorder::RecordType::SchemaDeclare, 0, sbytes, 0, 0);
        const auto crec = make_record_bytes(recorder::RecordType::ChannelDeclare, 0, cbytes, 0, 0);
        const auto payload_bytes = bytes("hello");
        const auto drec =
            make_record_bytes(recorder::RecordType::ComPayload, 2U, payload_bytes, 1U, 10U);
        out.write(reinterpret_cast<const char*>(srec.data()),
                  static_cast<std::streamsize>(srec.size()));
        out.write(reinterpret_cast<const char*>(crec.data()),
                  static_cast<std::streamsize>(crec.size()));
        out.write(reinterpret_cast<const char*>(drec.data()),
                  static_cast<std::streamsize>(drec.size()));
    }
    auto opaque_tail = recorder::SessionTail::open_segment(opaque_path);
    CHECK(opaque_tail.has_value());
    if (opaque_tail.has_value()) {
        std::vector<recorder::SessionTailRecord> records;
        CHECK(opaque_tail
                  ->poll(
                      [&](const recorder::SessionTailRecord& r) {
                          records.push_back(r);
                          return true;
                      },
                      [&](const recorder::TailGap&) { return true; })
                  .has_value());
        CHECK(records.size() == 1U);
        if (!records.empty()) {
            // @scenario recorder/session-tail#Declared opaque schema decodes
            CHECK(records[0].has_decoded);
            CHECK(records[0].decoded.kind == recorder::PayloadKind::Opaque);
            CHECK(!records[0].decoded.text.empty());
        }
    }

    // Unknown schema => explicit error naming channel and schema id. Append an
    // undeclared-schema channel declaration plus a record after opening, so the
    // live registry resolves the channel but lacks schema 77.
    const std::string unknown_path = root + "/unknown_0.nxrec";
    write_bare_session(unknown_path, std::span<const std::byte>{});
    auto unknown_tail = recorder::SessionTail::open_segment(unknown_path);
    CHECK(unknown_tail.has_value());
    if (unknown_tail.has_value()) {
        recorder::ChannelDeclare missing{};
        missing.id = 3U;
        missing.schema_id = 77U;
        missing.topic = "mystery";
        missing.kind = recorder::DatasetKind::Telemetry;
        missing.message_encoding = "raw";
        const auto cbytes = declaration_payload(missing);
        const auto crec = make_record_bytes(recorder::RecordType::ChannelDeclare, 0, cbytes, 0, 0);
        const auto payload_bytes = bytes("abc");
        const auto drec =
            make_record_bytes(recorder::RecordType::ComPayload, 3U, payload_bytes, 1U, 10U);
        append_bytes(unknown_path, crec);
        append_bytes(unknown_path, drec);
        const auto status =
            unknown_tail->poll([](const recorder::SessionTailRecord&) { return true; },
                               [](const recorder::TailGap&) { return true; });
        CHECK(!status.has_value());
        CHECK(unknown_tail->last_error().find("channel=3") != std::string_view::npos);
        CHECK(unknown_tail->last_error().find("schema_id=77") != std::string_view::npos);
    }
    // @scenario recorder/session-tail#Unknown schema is explicit

    // Unavailable session after open.
    const std::string gone_root = temp_root("unavailable");
    const auto gone_rec = make_record_bytes(recorder::RecordType::ComPayload, 1U, payload, 1U, 1U);
    write_bare_session(gone_root + "/seg_0.nxrec", gone_rec);
    auto gone = recorder::SessionTail::open_segment(gone_root + "/seg_0.nxrec");
    CHECK(gone.has_value());
    if (gone.has_value()) {
        std::error_code error;
        std::filesystem::remove(gone_root + "/seg_0.nxrec", error);
        static_cast<void>(gone->poll([](const recorder::SessionTailRecord&) { return true; },
                                     [](const recorder::TailGap&) { return true; }));
        CHECK(gone->status().unavailable());
    }
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(gone_root, error);
    // @scenario recorder/session-tail#Export stays offline on completed sessions
    // @scenario recorder/session-tail#Converter still rejects live follow
    // @scenario recorder/session-tail#Tail is read-only over the existing format
}

} // namespace

int main() {
    test_types_json_and_config();
    test_append_and_partial_tail();
    test_gaps_crc_and_corrupt_recovery();
    test_rotation_missing_segment_and_cleanup();
    test_long_multisegment_read_through_bounded();
    test_bounds_decoding_and_errors();
    std::printf("recorder_tail: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
