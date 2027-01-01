// nexigen::recorder — split test translation unit.
#include "recorder_test_support.hpp"

#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/wire/schema/schema_layout.hpp>

void test_wire_layout() {
    static_assert(sizeof(nexigen::recorder::RecordHeader) == 48U);
    static_assert(sizeof(nexigen::recorder::IndexEntry) == 64U);
    static_assert(sizeof(nexigen::recorder::VideoFrameRef) == 120U);
    static_assert(sizeof(nexigen::recorder::VideoStreamConfig) == 1120U);
    static_assert(sizeof(nexigen::recorder::SegmentFooter) == 64U);
    static_assert(sizeof(nexigen::recorder::GapMarkerPayload) == 24U);
    static_assert(sizeof(nexigen::recorder::TimeSyncPayload) == 16U);
    static_assert(sizeof(nexigen::recorder::TimeBasePayload) == 4224U);
    static_assert(alignof(nexigen::recorder::TimeBasePayload) == 64U);
    static_assert(sizeof(nexigen::chrono::TimeSnapshot) == 896U);
    NX_CHECK(nexigen::recorder::to_string(nexigen::recorder::VideoCrcMode::Off) == "Off");
    NX_CHECK(nexigen::recorder::to_string(nexigen::recorder::DatasetKind::Video) == "Video");
    NX_CHECK(nexigen::recorder::to_string(nexigen::recorder::RecordType::TimeSnapshot) ==
             "TimeSnapshot");
    NX_CHECK(static_cast<std::uint16_t>(nexigen::recorder::RecordType::TimeSnapshot) == 12U);

    // Format v2 video payloads are rejected instead of reinterpreted.
    std::array<std::byte, 64U> legacy_ref{};
    nexigen::recorder::VideoFrameRef decoded_ref{};
    decoded_ref.set_stream_name("stale");
    NX_CHECK(!nexigen::recorder::decode_video_frame_ref(legacy_ref, decoded_ref));
    NX_CHECK(decoded_ref.stream_name_view() == "stale");

    std::array<std::byte, 1056U> legacy_config{};
    legacy_config[20] = std::byte{3}; // extradata_size = 3 in the v2 header.
    legacy_config[32] = std::byte{0xAA};
    nexigen::recorder::VideoStreamConfig decoded_config{};
    decoded_config.set_stream_name("stale");
    NX_CHECK(!nexigen::recorder::decode_video_stream_config(legacy_config, decoded_config));
    NX_CHECK(decoded_config.stream_name_view() == "stale");

    nexigen::recorder::VideoFrameRef current_ref{};
    current_ref.set_stream_name("camera");
    std::array<std::byte, sizeof(nexigen::recorder::VideoFrameRef)> current_bytes{};
    std::memcpy(current_bytes.data(), &current_ref, sizeof(current_ref));
    nexigen::recorder::VideoFrameRef decoded_current{};
    NX_CHECK(nexigen::recorder::decode_video_frame_ref(current_bytes, decoded_current));
    NX_CHECK(decoded_current.stream_name_view() == "camera");
}

void test_settings_roundtrip() {
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = temp_root();
    settings.session_id = "roundtrip";
    settings.max_segment_bytes = 4096;
    settings.index_stride_bytes = 1024;
    settings.index_interval_ns = 10;
    settings.video_crc = nexigen::recorder::VideoCrcMode::PerFrame;
    NX_CHECK(settings.validate().has_value());
    const nlohmann::json j = settings;
    nexigen::recorder::StorageSettings decoded{};
    nexigen::recorder::from_json(j, decoded);
    // @scenario recorder/raw-storage#Settings round-trip
    NX_CHECK(decoded.session_id == settings.session_id);
    NX_CHECK(decoded.max_segment_bytes == settings.max_segment_bytes);
    NX_CHECK(decoded.video_crc == nexigen::recorder::VideoCrcMode::PerFrame);
    nexigen::recorder::StorageSettings hostile = settings;
    nexigen::recorder::from_json(nlohmann::json{{"max_segment_bytes", "bad"}}, hostile);
    NX_CHECK(hostile.max_segment_bytes == settings.max_segment_bytes);
    NX_CHECK(!settings.to_string().empty());
    nexigen::recorder::StorageSettings unsafe = settings;
    unsafe.session_layout = "../outside";
    NX_CHECK(!unsafe.validate().has_value());
    unsafe.session_layout = "{session_id}";
    NX_CHECK(unsafe.validate().has_value());
}

void verify_manifest_surfaces(const std::string& root,
                              const nexigen::recorder::SessionManifest& live,
                              const nexigen::recorder::SchemaDeclare& log_schema,
                              const nexigen::recorder::SessionManifest& decoded) {
    // @scenario recorder/raw-storage#New session creates the triplet and manifest
    NX_CHECK(std::filesystem::exists(root + "/sess/session.json"));
    NX_CHECK(!live.segments.empty());
    if (!live.segments.empty()) {
        const auto& first_segment = live.segments.front();
        NX_CHECK(std::filesystem::exists(root + "/sess/" + first_segment.rec_path));
        NX_CHECK(std::filesystem::exists(root + "/sess/" + first_segment.idx_path));
        NX_CHECK(std::filesystem::exists(root + "/sess/" + first_segment.vid_path));
    }
    // @scenario recorder/raw-storage#Rotation updates the manifest
    NX_CHECK(live.segments.size() > 1U);
    NX_CHECK(live.segments.front().closed);
    NX_CHECK(live.segments.front().records > 0U);
    NX_CHECK(std::filesystem::exists(root + "/sess/" + live.segments.back().rec_path));
    // @scenario recorder/raw-storage#Declarations carry no external references
    NX_CHECK(!decoded.schemas.empty());
    if (!decoded.schemas.empty()) {
        NX_CHECK(decoded.schemas[0].data == log_schema.data);
    }
    // @scenario recorder/raw-storage#unscoped session has an empty run_id
    NX_CHECK(decoded.run_id.empty());
}

void verify_capture_times(const std::vector<nexigen::recorder::VideoFrameRef>& references) {
    // @scenario recorder/raw-storage#Capture time survives storage
    // @scenario recorder/video-storage#Capture time is not replaced
    for (std::size_t i = 0; i < references.size(); ++i) {
        NX_CHECK(references[i].capture_mono_ns == 1'000'000 + i * 20'000'000);
    }
}

void verify_copied_session(const nexigen::recorder::SessionReader& reader) {
    // @scenario recorder/raw-storage#Copy session and converter only
    const auto copied_datasets = reader.datasets();
    NX_CHECK(copied_datasets.has_value() && copied_datasets->size() == 2);
    if (copied_datasets.has_value() && !copied_datasets->empty()) {
        NX_CHECK(!(*copied_datasets)[0].fields.empty());
    }
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& /*header*/,
                            std::span<const std::byte> /*payload*/, std::uint64_t /*offset*/) {
        ++static_cast<std::uint64_t*>(context)[0];
        return true;
    };
    std::uint64_t copied_records = 0;
    NX_CHECK(reader.for_each(1, true, 0, 0, false, visitor, &copied_records).has_value());
    NX_CHECK(copied_records == 120);
}

void test_write_read_roundtrip() {
    const std::string root = temp_root();
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_records = 50;
    settings.max_segment_bytes = 1U << 20U;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.video_crc = nexigen::recorder::VideoCrcMode::PerFrame;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }

    nexigen::recorder::SchemaDeclare log_schema{};
    log_schema.id = 1;
    log_schema.name = "nexigen.log.LogFrame";
    log_schema.encoding = "jsonschema";
    log_schema.units = "ns";
    log_schema.data = json_bytes(
        R"({"type":"object","fields":[{"name":"timestamp_ns","type":"u64","offset":0,"element_size":8,"count":1,"stride":8}]})");
    NX_CHECK(writer->declare_schema(log_schema).has_value());

    nexigen::recorder::SchemaDeclare video_schema{};
    video_schema.id = 2;
    video_schema.name = "nexigen.video.FrameRef";
    video_schema.encoding = "jsonschema";
    video_schema.data = json_bytes(R"({"type":"object","fields":[]})");
    NX_CHECK(writer->declare_schema(video_schema).has_value());

    nexigen::recorder::ChannelDeclare log_channel{};
    log_channel.id = 1;
    log_channel.schema_id = 1;
    log_channel.topic = "test/log";
    log_channel.kind = nexigen::recorder::DatasetKind::Telemetry;
    log_channel.message_encoding = "nexigen.pod";
    NX_CHECK(writer->declare_channel(log_channel).has_value());

    nexigen::recorder::ChannelDeclare video_channel{};
    video_channel.id = 2;
    video_channel.schema_id = 2;
    video_channel.topic = "test/camera";
    video_channel.kind = nexigen::recorder::DatasetKind::Video;
    video_channel.message_encoding = "nexigen.pod";
    NX_CHECK(writer->declare_channel(video_channel).has_value());

    NX_CHECK(writer->append_time_sync(1'700'000'000'000'000'000LL).has_value());

    std::vector<std::byte> payload(256);
    for (std::uint64_t i = 0; i < 120; ++i) {
        for (std::size_t b = 0; b < payload.size(); ++b) {
            payload[b] = static_cast<std::byte>(i + b);
        }
        NX_CHECK(writer->append(nexigen::recorder::RecordType::LogFrame, 1, payload, i * 1000, i, 7)
                     .has_value());
    }

    nexigen::recorder::VideoStreamConfig config{};
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 1920;
    config.height = 1080;
    config.extradata_size = 3;
    config.extradata[0] = 1;
    config.extradata[1] = 2;
    config.extradata[2] = 3;
    config.config_epoch = 1;
    config.set_stream_name("up_right_front_cam");

    std::vector<std::byte> frame(5000);
    for (std::uint64_t i = 0; i < 5; ++i) {
        nexigen::recorder::VideoFrameRef reference{};
        reference.set_stream_name("up_right_front_cam");
        reference.capture_mono_ns = 1'000'000 + i * 20'000'000;
        reference.source_sequence = i;
        reference.config_epoch = 1;
        reference.width = 1920;
        reference.height = 1080;
        reference.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
        reference.bitstream =
            static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
        NX_CHECK(writer->append_video(2, config, reference, frame).has_value());
    }
    // @scenario recorder/raw-storage#Unclosed segment is visible
    NX_CHECK(!writer->manifest().segments.empty());
    NX_CHECK(!writer->manifest().segments.back().closed);
    NX_CHECK(!writer->manifest().clean_close);
    NX_CHECK(writer->close().has_value());

    const auto manifest_json = nlohmann::json(writer->manifest());
    nexigen::recorder::SessionManifest decoded_manifest{};
    nexigen::recorder::from_json(manifest_json, decoded_manifest);
    NX_CHECK(decoded_manifest.session_id == "sess");
    verify_manifest_surfaces(root, writer->manifest(), log_schema, decoded_manifest);
    NX_CHECK(decoded_manifest.validate().has_value());
    NX_CHECK(decoded_manifest.schemas.size() == 2);
    NX_CHECK(decoded_manifest.channels.size() == 2);
    NX_CHECK(decoded_manifest.clean_close);

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    const auto datasets = reader->datasets();
    NX_CHECK(datasets.has_value());
    if (datasets.has_value()) {
        NX_CHECK(datasets->size() == 2);
        const auto& log = (*datasets)[0];
        NX_CHECK(log.channel_id == 1);
        NX_CHECK(log.records == 120);
        NX_CHECK(!log.fields.empty());
        const auto& video = (*datasets)[1];
        NX_CHECK(video.channel_id == 2);
        NX_CHECK(video.records == 5);
        NX_CHECK(video.payload_bytes == 5U * frame.size());
        NX_CHECK(video.codec == nexigen::recorder::VideoCodec::H265);
        NX_CHECK(video.stream_name == "up_right_front_cam");
        NX_CHECK(!video.segments.empty());
    }

    std::uint64_t visited = 0;
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& /*header*/,
                            std::span<const std::byte> /*payload*/, std::uint64_t /*offset*/) {
        ++static_cast<std::uint64_t*>(context)[0];
        return true;
    };
    NX_CHECK(reader->for_each(1, true, 0, 0, false, visitor, &visited).has_value());
    NX_CHECK(visited == 120);

    std::vector<nexigen::recorder::VideoFrameRef> references;
    const auto ref_visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                std::span<const std::byte> record_payload,
                                std::uint64_t /*offset*/) {
        if (header.type ==
                static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef) &&
            record_payload.size() == sizeof(nexigen::recorder::VideoFrameRef)) {
            nexigen::recorder::VideoFrameRef reference{};
            std::memcpy(&reference, record_payload.data(), sizeof(reference));
            static_cast<std::vector<nexigen::recorder::VideoFrameRef>*>(context)->push_back(
                reference);
        }
        return true;
    };
    NX_CHECK(reader->for_each(2, true, 0, 0, false, ref_visitor, &references).has_value());
    NX_CHECK(references.size() == 5);
    verify_capture_times(references);
    std::uint64_t ranged = 0;
    const auto range_visitor = [](void* context, const nexigen::recorder::RecordHeader& /*header*/,
                                  std::span<const std::byte> /*payload*/,
                                  std::uint64_t /*offset*/) {
        ++static_cast<std::uint64_t*>(context)[0];
        return true;
    };
    NX_CHECK(reader->for_each(2, true, 50'000'000, 100'000'000, true, range_visitor, &ranged)
                 .has_value());
    NX_CHECK(ranged == 2);
    if (!references.empty()) {
        // @scenario recorder/video-storage#Reference carries the stream name
        NX_CHECK(references[0].stream_name_view() == "up_right_front_cam");
        // @scenario recorder/video-storage#Every frame offset is aligned
        NX_CHECK(references[0].vid_offset % nexigen::recorder::kVideoAlignment == 0U);
        NX_CHECK(references[0].vid_crc32c != 0U);
        const auto bytes = reader->read_video(references[0]);
        // @scenario recorder/video-storage#Reference locates the frame
        NX_CHECK(bytes.has_value());
        if (bytes.has_value()) {
            NX_CHECK(bytes->size() == frame.size());
        }
    }

    std::uint64_t records = 0;
    std::uint64_t gaps = 0;
    NX_CHECK(reader->verify(records, gaps).has_value());
    NX_CHECK(records > 120);
    NX_CHECK(gaps == 0);

    const std::string copied = root + "/copied";
    std::filesystem::copy(root + "/sess", copied,
                          std::filesystem::copy_options::recursive |
                              std::filesystem::copy_options::overwrite_existing,
                          error);
    NX_CHECK(!error);
    const auto copied_reader = nexigen::recorder::SessionReader::open(copied);
    NX_CHECK(copied_reader.has_value());
    if (copied_reader.has_value()) {
        verify_copied_session(*copied_reader);
    }

    if (std::getenv("NEXIGEN_RECORDER_KEEP") == nullptr) {
        std::filesystem::remove_all(root, error);
    }
}

void test_retention_and_truncation() {
    const std::string root = temp_root() + "-retention";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_records = 20;
    settings.max_segment_bytes = 1U << 20U;
    settings.retention_max_bytes = 2048;
    settings.retention = nexigen::recorder::RetentionPolicy::Circular;
    settings.index_stride_bytes = 1024;
    settings.index_interval_ns = 1;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 4096;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Payload";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    nexigen::recorder::ChannelDeclare channel{};
    channel.id = 1;
    channel.schema_id = 1;
    channel.topic = "test/retention";
    channel.kind = nexigen::recorder::DatasetKind::Telemetry;
    channel.message_encoding = "nexigen.pod";
    NX_CHECK(writer->declare_channel(channel).has_value());

    std::vector<std::byte> payload(128);
    for (std::uint64_t i = 0; i < 100; ++i) {
        NX_CHECK(writer->append(nexigen::recorder::RecordType::LogFrame, 1, payload, i, i, 1)
                     .has_value());
    }
    NX_CHECK(writer->close().has_value());
    NX_CHECK(writer->manifest().segments.size() < 5U);

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    std::uint64_t records = 0;
    std::uint64_t gaps = 0;
    NX_CHECK(reader->verify(records, gaps).has_value());

    const std::uint32_t segment_seq = reader->manifest().segments.front().seq;
    std::filesystem::remove(
        reader->directory() + "/" + reader->manifest().segments.front().idx_path, error);
    // @scenario recorder/raw-storage#Missing index is rebuilt
    const auto rebuilt = reader->recover_index(segment_seq);
    NX_CHECK(rebuilt.has_value() && !rebuilt->empty());

    // Truncate the last record of the last segment and require verification to fail.
    const std::string last_rec = reader->rec_path(reader->manifest().segments.back().seq);
    std::filesystem::resize_file(last_rec, std::filesystem::file_size(last_rec, error) - 20U,
                                 error);
    NX_CHECK(!error);
    std::uint64_t trunc_records = 0;
    NX_CHECK(!reader->verify(trunc_records, gaps).has_value());
    std::filesystem::remove_all(root, error);
}

void test_verify_footer_diagnostics() {
    const std::string root = temp_root() + "-footer";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Footer";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    nexigen::recorder::ChannelDeclare channel{};
    channel.id = 1;
    channel.schema_id = 1;
    channel.topic = "test/footer";
    channel.kind = nexigen::recorder::DatasetKind::Telemetry;
    channel.message_encoding = "nexigen.pod";
    NX_CHECK(writer->declare_channel(channel).has_value());
    const std::vector<std::byte> payload(64);
    for (std::uint64_t i = 0; i < 8; ++i) {
        NX_CHECK(writer->append(nexigen::recorder::RecordType::LogFrame, 1, payload, i, i, 1)
                     .has_value());
    }
    NX_CHECK(writer->close().has_value());

    const std::string original = root + "/sess";
    const auto shared = nexigen::recorder::SessionReader::open(original);
    NX_CHECK(shared.has_value());
    if (!shared.has_value()) {
        std::filesystem::remove_all(root, error);
        return;
    }
    const nexigen::recorder::SegmentInfo segment = shared->manifest().segments.back();
    // @scenario recorder/raw-storage#Clean footer validates
    // @scenario recorder/video-storage#Footer remains covered
    NX_CHECK(segment.closed);
    {
        std::uint64_t verified_records = 0;
        std::uint64_t verified_gaps = 0;
        NX_CHECK(shared->verify(verified_records, verified_gaps).has_value());
    }

    const auto copy_session = [&](std::string_view tag) {
        const std::string target = root + "/" + std::string(tag);
        std::error_code copy_error;
        std::filesystem::copy(original, target,
                              std::filesystem::copy_options::recursive |
                                  std::filesystem::copy_options::overwrite_existing,
                              copy_error);
        NX_CHECK(!copy_error);
        return target;
    };

    // (a) A damaged footer of a closed segment is located by the diagnostic.
    {
        const std::string copy = copy_session("bad_footer");
        const std::string rec = copy + "/" + segment.rec_path;
        const auto size = std::filesystem::file_size(rec, error);
        NX_CHECK(!error && size > 8U);
        {
            std::fstream file(rec, std::ios::binary | std::ios::in | std::ios::out);
            NX_CHECK(file.is_open());
            // Damage the trailing magic byte (fixed 0x46 -> 0x5A) so the
            // corruption is deterministic regardless of the footer CRC value.
            file.seekp(static_cast<std::streamoff>(size) - 1);
            const char damage = static_cast<char>(0x5A);
            file.write(&damage, 1);
        }
        const auto reader = nexigen::recorder::SessionReader::open(copy);
        NX_CHECK(reader.has_value());
        if (reader.has_value()) {
            std::uint64_t records = 0;
            std::uint64_t gaps = 0;
            nexigen::recorder::VerifyFailure failure{};
            NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
            NX_CHECK(failure.segment_seq == segment.seq);
            // The footer is diagnosed at its own offset, not as a bad record.
            NX_CHECK(failure.offset == size);
        }
    }

    // (b) A .nxrec shorter than one footer is a footer failure at offset 0.
    {
        const std::string copy = copy_session("short_footer");
        const std::string rec = copy + "/" + segment.rec_path;
        std::error_code resize_error;
        std::filesystem::resize_file(rec, 8U, resize_error);
        NX_CHECK(!resize_error);
        const auto reader = nexigen::recorder::SessionReader::open(copy);
        NX_CHECK(reader.has_value());
        if (reader.has_value()) {
            std::uint64_t records = 0;
            std::uint64_t gaps = 0;
            nexigen::recorder::VerifyFailure failure{};
            NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
            NX_CHECK(failure.segment_seq == segment.seq);
            NX_CHECK(failure.offset == 0U);
        }
    }

    // (c) A missing .nxrec is reported at the segment's first record, and a
    // rebuilt index over a missing file is empty instead of an error.
    {
        const std::string copy = copy_session("missing_rec");
        const std::string rec = copy + "/" + segment.rec_path;
        std::filesystem::remove(rec, error);
        NX_CHECK(!error);
        const auto reader = nexigen::recorder::SessionReader::open(copy);
        if (reader.has_value()) {
            std::uint64_t records = 0;
            std::uint64_t gaps = 0;
            nexigen::recorder::VerifyFailure failure{};
            NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
            NX_CHECK(failure.segment_seq == segment.seq);
            NX_CHECK(failure.offset == 0U);
            const auto rebuilt = reader->recover_index(segment.seq);
            NX_CHECK(rebuilt.has_value() && rebuilt->empty());
        }
    }

    // (d) A corrupt .nxidx stops at the damaged entry and is rebuilt from the
    // intact record stream.
    {
        const std::string copy = copy_session("corrupt_idx");
        const std::string idx = copy + "/" + segment.idx_path;
        {
            std::fstream file(idx, std::ios::binary | std::ios::in | std::ios::out);
            NX_CHECK(file.is_open());
            std::array<char, 512> garbage{};
            garbage.fill('!');
            file.write(garbage.data(), static_cast<std::streamsize>(garbage.size()));
        }
        const auto reader = nexigen::recorder::SessionReader::open(copy);
        NX_CHECK(reader.has_value());
        if (reader.has_value()) {
            const auto rebuilt = reader->recover_index(segment.seq);
            NX_CHECK(rebuilt.has_value());
            // A ranged read consults the index first: the damaged entries stop
            // the scan and the rebuilt index serves the request.
            std::uint64_t ranged = 0;
            const auto visitor =
                [](void* context, const nexigen::recorder::RecordHeader& /*header*/,
                   std::span<const std::byte> /*payload*/, std::uint64_t /*offset*/) {
                    ++*static_cast<std::uint64_t*>(context);
                    return true;
                };
            NX_CHECK(reader
                         ->for_each(segment.seq, true, 1U,
                                    std::numeric_limits<std::uint64_t>::max(), true, visitor,
                                    &ranged)
                         .has_value());
            NX_CHECK(ranged > 0U);
        }
    }

    std::filesystem::remove_all(root, error);
}

namespace {

struct CodegenSampleBefore {
    std::uint64_t first;
    std::uint32_t second;
};

struct CodegenSampleAfter {
    std::uint32_t second;
    std::uint64_t first;
};

} // namespace

std::string verify_codegen_descriptor_contracts() {
    using nexigen::wire::can::CanMessageBatch;
    using nexigen::wire::schema::FieldDescriptor;
    using nexigen::wire::schema::fields_to_json;

    constexpr std::array<FieldDescriptor, 5> batch_fields{{
        NEXIGEN_SCHEMA_FIELD(CanMessageBatch, first_sequence, "first_sequence", "u64"),
        NEXIGEN_SCHEMA_FIELD(CanMessageBatch, channel_id, "channel_id", "u16"),
        NEXIGEN_SCHEMA_FIELD(CanMessageBatch, count, "count", "u16"),
        NEXIGEN_SCHEMA_FIELD(CanMessageBatch, reserved, "reserved", "u32"),
        NEXIGEN_SCHEMA_BLOB(CanMessageBatch, messages, "messages", "u8[11200]"),
    }};
    // @scenario recorder/schema-codegen#a generated descriptor matches the struct layout
    NX_CHECK(batch_fields[0].offset == offsetof(CanMessageBatch, first_sequence));
    NX_CHECK(batch_fields[0].element_size == 8U && batch_fields[0].count == 1U &&
             batch_fields[0].stride == 8U);
    NX_CHECK(batch_fields[1].offset == offsetof(CanMessageBatch, channel_id));
    NX_CHECK(batch_fields[1].element_size == 2U && batch_fields[1].count == 1U &&
             batch_fields[1].stride == 2U);
    NX_CHECK(batch_fields[2].offset == offsetof(CanMessageBatch, count));
    NX_CHECK(batch_fields[2].element_size == 2U && batch_fields[2].count == 1U &&
             batch_fields[2].stride == 2U);
    NX_CHECK(batch_fields[3].offset == offsetof(CanMessageBatch, reserved));
    NX_CHECK(batch_fields[3].element_size == 4U && batch_fields[3].count == 1U &&
             batch_fields[3].stride == 4U);
    NX_CHECK(batch_fields[4].offset == offsetof(CanMessageBatch, messages));
    NX_CHECK(batch_fields[4].element_size == 1U &&
             batch_fields[4].count == sizeof(CanMessageBatch::messages) &&
             batch_fields[4].stride == 1U);
    const std::string batch_json = fields_to_json(batch_fields);
    const auto parsed_batch = nlohmann::json::parse(batch_json, nullptr, false);
    NX_CHECK(parsed_batch.is_array() && parsed_batch.size() == 5U);
    if (parsed_batch.is_array() && parsed_batch.size() == 5U) {
        NX_CHECK(parsed_batch[0]["name"] == "first_sequence");
        NX_CHECK(parsed_batch[0]["offset"].get<std::size_t>() ==
                 offsetof(CanMessageBatch, first_sequence));
        NX_CHECK(parsed_batch[4]["name"] == "messages");
        NX_CHECK(parsed_batch[4]["count"].get<std::size_t>() == sizeof(CanMessageBatch::messages));
    }

    constexpr std::array<FieldDescriptor, 2> before_fields{{
        NEXIGEN_SCHEMA_FIELD(CodegenSampleBefore, first, "first", "u64"),
        NEXIGEN_SCHEMA_FIELD(CodegenSampleBefore, second, "second", "u32"),
    }};
    constexpr std::array<FieldDescriptor, 2> after_fields{{
        NEXIGEN_SCHEMA_FIELD(CodegenSampleAfter, second, "second", "u32"),
        NEXIGEN_SCHEMA_FIELD(CodegenSampleAfter, first, "first", "u64"),
    }};
    // @scenario recorder/schema-codegen#a struct change updates the descriptor
    NX_CHECK(before_fields[0].offset == offsetof(CodegenSampleBefore, first));
    NX_CHECK(before_fields[1].offset == offsetof(CodegenSampleBefore, second));
    NX_CHECK(std::string_view(after_fields[0].name) == "second");
    NX_CHECK(after_fields[0].offset == offsetof(CodegenSampleAfter, second));
    NX_CHECK(after_fields[1].offset == offsetof(CodegenSampleAfter, first));
    NX_CHECK(after_fields[1].offset != before_fields[0].offset);
    NX_CHECK(fields_to_json(before_fields) != fields_to_json(after_fields));
    return batch_json;
}

void verify_codegen_recorder_roundtrip(const std::string& batch_json) {
    using nexigen::wire::can::CanMessageBatch;
    const std::string root = temp_root() + "-codegen";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 16384;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        std::filesystem::remove_all(root, error);
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "nexigen.hw.can.CanMessageBatch";
    schema.encoding = "nexigen.pod.v1";
    const std::string descriptor_text = R"({"type":"object","fields":)" + batch_json + "}";
    schema.data = json_bytes(descriptor_text);
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "can/batch", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (channel.has_value()) {
        CanMessageBatch payload{};
        payload.first_sequence = 42U;
        payload.channel_id = 7U;
        payload.count = 2U;
        payload.reserved = 9U;
        payload.messages[0].data[0] = 0xABU;
        const auto payload_bytes = std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(&payload), sizeof(payload));
        NX_CHECK(writer
                     ->append(nexigen::recorder::RecordType::ComPayload, *channel, payload_bytes,
                              10U, 0U, 1U)
                     .has_value());
    }
    NX_CHECK(writer->close().has_value());
    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        const auto datasets = reader->datasets();
        NX_CHECK(datasets.has_value() && datasets->size() == 1U);
        if (datasets.has_value() && !datasets->empty()) {
            const auto& dataset = datasets->front();
            NX_CHECK(dataset.fields.size() == 5U);
            NX_CHECK(!reader->manifest().schemas.empty());
            CanMessageBatch payload{};
            payload.first_sequence = 42U;
            payload.channel_id = 7U;
            payload.count = 2U;
            payload.reserved = 9U;
            payload.messages[0].data[0] = 0xABU;
            const auto payload_bytes = std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(&payload), sizeof(payload));
            const auto schema_data =
                reader->manifest().schemas.empty()
                    ? std::span<const std::uint8_t>{}
                    : std::span<const std::uint8_t>(reader->manifest().schemas.front().data);
            const auto decoded = nexigen::recorder::decode_payload(
                dataset.schema_encoding, schema_data, dataset.fields, payload_bytes);
            // clang-format off
            // @scenario recorder/schema-codegen#generated descriptors round-trip through the recorder
            // clang-format on
            NX_CHECK(decoded.has_value());
            if (decoded.has_value()) {
                const auto document = nlohmann::json::parse(decoded->text, nullptr, false);
                NX_CHECK(!document.is_discarded());
                NX_CHECK(document["first_sequence"] == 42U);
                NX_CHECK(document["channel_id"] == 7U);
                NX_CHECK(document["count"] == 2U);
                NX_CHECK(document["reserved"] == 9U);
                NX_CHECK(document["messages"].is_array() &&
                         document["messages"].size() == sizeof(CanMessageBatch::messages));
                if (document["messages"].is_array() &&
                    document["messages"].size() == sizeof(CanMessageBatch::messages)) {
                    NX_CHECK(document["messages"][offsetof(nexigen::wire::can::CanMessage, data)] ==
                             0xAB);
                }
            }
        }
    }
    std::filesystem::remove_all(root, error);
}

void test_schema_codegen_contracts() {
    const std::string batch_json = verify_codegen_descriptor_contracts();
    verify_codegen_recorder_roundtrip(batch_json);
}
