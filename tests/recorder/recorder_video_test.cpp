// nexigen::recorder — split test translation unit.
#include "recorder_test_support.hpp"

void test_video_gap() {
    const std::string root = temp_root() + "-gap";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Video";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    nexigen::recorder::SchemaDeclare schema2{};
    schema2.id = 2;
    schema2.name = "test.VideoV2";
    schema2.encoding = "jsonschema";
    schema2.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema2).has_value());
    // @scenario recorder/raw-storage#Schema change creates a new channel
    const auto first_id = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(first_id.has_value() && *first_id == 1);
    const auto second_id = writer->declare_channel(
        "test/camera", 2, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(second_id.has_value() && *second_id == 2);
    nexigen::recorder::VideoStreamConfig config{};
    config.set_stream_name("up_right_front_cam");
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 1920;
    config.height = 1080;
    config.config_epoch = 1;
    std::vector<std::byte> frame(1024);
    for (const std::uint64_t sequence : {0ULL, 2ULL}) {
        nexigen::recorder::VideoFrameRef reference{};
        reference.set_stream_name("up_right_front_cam");
        reference.source_sequence = sequence;
        reference.capture_mono_ns = sequence * 20'000'000;
        reference.config_epoch = 1;
        NX_CHECK(writer->append_video(1, config, reference, frame).has_value());
    }
    // A contiguous sequence on the second stream must not inherit the first
    // stream's gap (change video-streams, task 2.3).
    nexigen::recorder::VideoStreamConfig rear_config{};
    rear_config.set_stream_name("rear");
    rear_config.codec = config.codec;
    rear_config.bitstream = config.bitstream;
    rear_config.width = config.width;
    rear_config.height = config.height;
    rear_config.config_epoch = 1;
    for (const std::uint64_t sequence : {0ULL, 1ULL}) {
        nexigen::recorder::VideoFrameRef reference{};
        reference.set_stream_name("rear");
        reference.source_sequence = sequence;
        reference.capture_mono_ns = sequence * 20'000'000;
        reference.config_epoch = 1;
        NX_CHECK(writer->append_video(2, rear_config, reference, frame).has_value());
    }
    NX_CHECK(writer->close().has_value());
    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        std::uint64_t records = 0;
        std::uint64_t gaps = 0;
        NX_CHECK(reader->verify(records, gaps).has_value());
        NX_CHECK(gaps == 1);
        const auto datasets = reader->datasets();
        NX_CHECK(datasets.has_value());
        if (datasets.has_value()) {
            const auto found = std::find_if(
                datasets->begin(), datasets->end(),
                [](const nexigen::recorder::DatasetInfo& info) { return info.channel_id == 1; });
            NX_CHECK(found != datasets->end());
            if (found != datasets->end()) {
                NX_CHECK(found->kind == nexigen::recorder::DatasetKind::Video);
                NX_CHECK(found->codec == nexigen::recorder::VideoCodec::H265);
                NX_CHECK(found->bitstream == nexigen::recorder::BitstreamFormat::AnnexB);
                NX_CHECK(found->width == 1920);
                NX_CHECK(found->height == 1080);
                NX_CHECK(found->gaps == 1);
                NX_CHECK(found->closed);
                NX_CHECK(found->config_epochs.size() == 1 && found->config_epochs[0] == 1);
                NX_CHECK(found->segments.size() == 1 && found->segments[0].closed);
                NX_CHECK(found->segments[0].gaps == 1);
                // @scenario recorder/video-storage#Distinct streams are declared separately
                NX_CHECK(found->stream_name == "up_right_front_cam");
            }
            const auto rear = std::find_if(
                datasets->begin(), datasets->end(),
                [](const nexigen::recorder::DatasetInfo& info) { return info.channel_id == 2; });
            NX_CHECK(rear != datasets->end());
            if (rear != datasets->end()) {
                NX_CHECK(rear->gaps == 0U);
                NX_CHECK(rear->stream_name == "rear");
            }
        }
    }
    std::filesystem::remove_all(root, error);
}

/// @brief D10: `max_segment_bytes` covers `.nxrec` + `.nxvid`, not `.nxrec` alone.
void test_video_rotation_bytes() {
    const std::string root = temp_root() + "-video-rotation";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 64U * 1024U;
    settings.max_segment_duration_ns = 3600ULL * 1'000'000'000ULL;
    settings.max_segment_records = 0; // bytes alone must drive rotation
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.video_frame_buffer_bytes = 64U * 1024U;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Video";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    nexigen::recorder::VideoStreamConfig config{};
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 64;
    config.height = 64;
    config.config_epoch = 1;
    // 16 KiB per frame: four frames overshoot the 64 KiB cap once video bytes
    // count, while the `.nxrec` side stays far below it.
    const std::vector<std::byte> frame(16U * 1024U, std::byte{0x5A});
    for (std::uint64_t i = 0; i < 8; ++i) {
        nexigen::recorder::VideoFrameRef reference{};
        reference.capture_mono_ns = i * 20'000'000;
        reference.source_sequence = i;
        reference.config_epoch = 1;
        NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
    }
    NX_CHECK(writer->close().has_value());

    const auto& segments = writer->manifest().segments;
    NX_CHECK(segments.size() >= 2U);
    std::uint64_t vid_total = 0;
    std::uint64_t rec_total = 0;
    for (const auto& segment : segments) {
        vid_total += segment.vid_bytes;
        rec_total += segment.rec_bytes;
        // One frame may overshoot the cap, but never a whole extra frame.
        NX_CHECK(segment.rec_bytes + segment.vid_bytes <=
                 settings.max_segment_bytes + frame.size());
    }
    NX_CHECK(vid_total == frame.size() * 8U);
    // Without counting `.nxvid`, the 128 KiB run would stay in one segment.
    NX_CHECK(rec_total < settings.max_segment_bytes);
    std::filesystem::remove_all(root, error);
}

/// @brief Video references name the segment `seq` and stay readable after
///        circular retention has erased the leading segments.
void test_video_refs_survive_retention() {
    const std::string root = temp_root() + "-video-retention";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.max_segment_records = 3;
    settings.retention_max_bytes = 4096;
    settings.retention = nexigen::recorder::RetentionPolicy::Circular;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 1024;
    settings.index_interval_ns = 1;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Video";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    nexigen::recorder::VideoStreamConfig config{};
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 64;
    config.height = 64;
    config.config_epoch = 1;
    const std::vector<std::byte> frame(512, std::byte{0x42});
    for (std::uint64_t i = 0; i < 12; ++i) {
        nexigen::recorder::VideoFrameRef reference{};
        reference.capture_mono_ns = i * 20'000'000;
        reference.source_sequence = i;
        reference.config_epoch = 1;
        NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
    }
    const auto live_segments = writer->manifest().segments;
    NX_CHECK(!live_segments.empty());
    NX_CHECK(!live_segments.back().closed);
    for (std::size_t index = 0; index + 1 < live_segments.size(); ++index) {
        NX_CHECK(live_segments[index].closed);
    }
    // @scenario recorder/telemetry-capture#Retention deletes only closed segments
    NX_CHECK(live_segments.front().seq > 0U);
    NX_CHECK(writer->close().has_value());

    const auto& kept = writer->manifest().segments;
    NX_CHECK(!kept.empty());
    // @scenario recorder/raw-storage#Circular retention keeps the active segment
    NX_CHECK(kept.front().seq > 0U); // retention removed the leading segments
    if (kept.empty()) {
        return;
    }

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    struct VideoRefState {
        const nexigen::recorder::SessionReader* reader;
        std::vector<std::uint32_t> segment_seqs;
        std::size_t refs;
        std::size_t read_failures;
    } state{&*reader, {}, 0, 0};
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                            std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& s = *static_cast<VideoRefState*>(context);
        if (header.type !=
            static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef)) {
            return true;
        }
        nexigen::recorder::VideoFrameRef reference{};
        std::memcpy(&reference, payload.data(), sizeof(reference));
        ++s.refs;
        s.segment_seqs.push_back(reference.vid_segment_seq);
        if (!s.reader->read_video(reference).has_value()) {
            ++s.read_failures;
        }
        return true;
    };
    NX_CHECK(reader->for_each(0, false, 0, 0, false, visitor, &state).has_value());
    NX_CHECK(state.refs > 0U);
    NX_CHECK(state.read_failures == 0U);
    for (const auto seq : state.segment_seqs) {
        const bool belongs = std::any_of(
            kept.begin(), kept.end(),
            [seq](const nexigen::recorder::SegmentInfo& segment) { return segment.seq == seq; });
        NX_CHECK(belongs);
    }
    std::filesystem::remove_all(root, error);
}

/// @brief Hardware CRC bodies must agree with the portable table at every
///        length and alignment the writer can see.
void test_crc32c_hardware_matches_table() {
    const std::string root = temp_root() + "-crc";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 1;
    settings.index_interval_ns = 1;
    settings.max_record_bytes = 8192;
    settings.min_free_bytes = 0;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Crc";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/crc", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::array<std::size_t, 24> sizes{0U,  1U,  2U,  3U,   4U,   5U,   6U,    7U,
                                            8U,  9U,  15U, 16U,  17U,  31U,  32U,   33U,
                                            63U, 64U, 65U, 127U, 255U, 511U, 1024U, 4096U};
    for (std::uint64_t i = 0; i < sizes.size(); ++i) {
        std::vector<std::byte> payload(sizes[i]);
        for (std::size_t b = 0; b < payload.size(); ++b) {
            payload[b] = static_cast<std::byte>((b * 31U + i * 7U) & 0xffU);
        }
        NX_CHECK(
            writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, i, i, 1)
                .has_value());
    }
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    struct CrcState {
        std::size_t records;
        std::size_t mismatches;
    } state{0, 0};
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                            std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& s = *static_cast<CrcState*>(context);
        ++s.records;
        const auto payload_bytes = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(payload.data()), payload.size());
        if (nexigen::core::integrity::crc32c(payload_bytes) != header.payload_crc32c) {
            ++s.mismatches;
        }
        const auto header_bytes =
            std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(&header),
                                          offsetof(nexigen::recorder::RecordHeader, header_crc32c));
        if (nexigen::core::integrity::crc32c(header_bytes) != header.header_crc32c) {
            ++s.mismatches;
        }
        return true;
    };
    NX_CHECK(reader->for_each(*channel, true, 0, 0, false, visitor, &state).has_value());
    // @scenario recorder/raw-storage#CRC uses the accelerated path
    NX_CHECK(state.records == sizes.size());
    NX_CHECK(state.mismatches == 0U);
    std::filesystem::remove_all(root, error);
}

/// @brief `IndexEntry.channel_mask` names the channels of the interval.
void test_index_channel_mask() {
    const std::string root = temp_root() + "-channel-mask";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 1;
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
    schema.name = "test.Mask";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto first = writer->declare_channel(
        "test/one", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    const auto second = writer->declare_channel(
        "test/two", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(first.has_value() && second.has_value());
    if (!first.has_value() || !second.has_value()) {
        return;
    }
    const std::vector<std::byte> payload(8);
    for (std::uint32_t id : {*first, *second, *first}) {
        NX_CHECK(writer->append(nexigen::recorder::RecordType::ComPayload, id, payload, id, id, 1)
                     .has_value());
    }
    NX_CHECK(writer->close().has_value());

    const auto& segment = writer->manifest().segments.front();
    std::ifstream index(root + "/sess/" + segment.idx_path, std::ios::binary);
    NX_CHECK(index.good());
    std::uint64_t mask_union = 0;
    bool saw_interval = false;
    nexigen::recorder::IndexEntry entry{};
    // @scenario recorder/raw-storage#Index entry bounds an interval
    while (index.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
        NX_CHECK((entry.channel_mask & 1ULL) == 0U); // channel 0 is metadata-only
        NX_CHECK(entry.rec_offset < entry.end_rec_offset);
        NX_CHECK(entry.min_event_ns <= entry.max_event_ns);
        NX_CHECK(entry.record_count > 0U);
        saw_interval = true;
        mask_union |= entry.channel_mask;
    }
    NX_CHECK(saw_interval);
    NX_CHECK((mask_union & (1ULL << 1U)) != 0U);
    NX_CHECK((mask_union & (1ULL << 2U)) != 0U);
    std::filesystem::remove_all(root, error);
}

/// @brief `min_free_bytes` halts rotation cleanly and keeps closed triplets.
void test_low_disk_rotation() {
    const std::string root = temp_root() + "-low-disk";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U; // first data append must try to rotate
    settings.max_segment_duration_ns = 3600ULL * 1'000'000'000ULL;
    settings.max_segment_records = 0;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = std::numeric_limits<std::uint64_t>::max();

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Disk";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/disk", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::vector<std::byte> payload(16);
    const auto blocked =
        writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, 0U, 0U, 1);
    // @scenario recorder/raw-storage#Low disk stops rotation cleanly
    NX_CHECK(!blocked.has_value());
    NX_CHECK(blocked.error() == nexigen::core::ErrorCode::ResourceExhausted);
    NX_CHECK(writer->manifest().clean_close);
    NX_CHECK(writer->manifest().segments.size() == 1U);
    NX_CHECK(writer->manifest().segments.front().closed);
    NX_CHECK(
        !writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, 3U, 3U, 1)
             .has_value());
    const auto& segment = writer->manifest().segments.front();
    NX_CHECK(std::filesystem::exists(root + "/sess/" + segment.rec_path));
    NX_CHECK(std::filesystem::exists(root + "/sess/" + segment.vid_path));
    std::filesystem::remove_all(root, error);
}

/// @brief Sparse index intervals bound out-of-order event times.
void test_out_of_order_events() {
    const std::string root = temp_root() + "-out-of-order";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 1;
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
    schema.name = "test.Order";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/order", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::array<std::uint64_t, 4> events{100U, 50U, 150U, 75U};
    for (std::uint64_t i = 0; i < events.size(); ++i) {
        // `event_of()` takes the event time from VideoFrameRef.capture_mono_ns;
        // other record types are bounded by commit time.
        nexigen::recorder::VideoFrameRef reference{};
        reference.capture_mono_ns = events[i];
        reference.source_sequence = i;
        NX_CHECK(
            writer
                ->append(nexigen::recorder::RecordType::VideoFrameRef, *channel,
                         std::span<const std::byte>(reinterpret_cast<const std::byte*>(&reference),
                                                    sizeof(reference)),
                         events[i], i, 1)
                .has_value());
    }
    NX_CHECK(writer->close().has_value());

    // @scenario recorder/raw-storage#Out-of-order event times are tolerated
    {
        const auto& segment = writer->manifest().segments.front();
        std::ifstream index(root + "/sess/" + segment.idx_path, std::ios::binary);
        NX_CHECK(index.good());
        std::uint64_t min_event = std::numeric_limits<std::uint64_t>::max();
        std::uint64_t max_event = 0U;
        nexigen::recorder::IndexEntry entry{};
        while (index.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
            min_event = std::min(min_event, entry.min_event_ns);
            max_event = std::max(max_event, entry.max_event_ns);
        }
        NX_CHECK(min_event == 50U);
        NX_CHECK(max_event == 150U);
    }

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    std::size_t count = 0;
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader&,
                            std::span<const std::byte>, std::uint64_t) {
        ++*static_cast<std::size_t*>(context);
        return true;
    };
    // @scenario recorder/raw-storage#Time-range lookup uses the index
    NX_CHECK(reader->for_each(*channel, true, 0, 120, true, visitor, &count).has_value());
    NX_CHECK(count == 3U);
    count = 0;
    NX_CHECK(reader->for_each(*channel, true, 60, 160, true, visitor, &count).has_value());
    NX_CHECK(count == 3U);
    count = 0;
    NX_CHECK(reader->for_each(*channel, true, 40, 60, true, visitor, &count).has_value());
    NX_CHECK(count == 1U);
    std::filesystem::remove_all(root, error);
}

/// @brief Frames larger than the record write buffer are written whole; the
///        declared frame limit is reported before recording.
void test_large_video_frame() {
    const std::string root = temp_root() + "-large-frame";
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
    settings.video_frame_buffer_bytes = 64U * 1024U;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Large";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/large", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    nexigen::recorder::VideoStreamConfig config{};
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::RawRgb24);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::Raw);
    config.width = 64;
    config.height = 64;
    config.config_epoch = 1;
    std::vector<std::byte> frame(16U * 1024U, std::byte{0x3C});
    nexigen::recorder::VideoFrameRef reference{};
    reference.capture_mono_ns = 1;
    reference.source_sequence = 1;
    reference.config_epoch = 1;
    NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());

    std::vector<std::byte> oversized(128U * 1024U);
    // @scenario recorder/raw-storage#Buffers are sized at start
    NX_CHECK(!writer->append_video(*channel, config, reference, oversized).has_value());
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    auto collected = reader->datasets();
    NX_CHECK(collected.has_value());
    if (!collected.has_value()) {
        return;
    }
    struct FrameState {
        const nexigen::recorder::SessionReader* reader;
        std::size_t frames;
    } state{&*reader, 0};
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                            std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& s = *static_cast<FrameState*>(context);
        if (header.type !=
            static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef)) {
            return true;
        }
        nexigen::recorder::VideoFrameRef ref{};
        std::memcpy(&ref, payload.data(), sizeof(ref));
        const auto bytes = s.reader->read_video(ref);
        NX_CHECK(bytes.has_value());
        if (bytes.has_value()) {
            // @scenario recorder/video-storage#Large frame still fits
            NX_CHECK(bytes->size() == 16U * 1024U);
            NX_CHECK((*bytes)[0] == std::byte{0x3C});
        }
        NX_CHECK(ref.vid_offset % 4096U == 0U);
        ++s.frames;
        return true;
    };
    NX_CHECK(reader->for_each(0, false, 0, 0, false, visitor, &state).has_value());
    NX_CHECK(state.frames == 1U);
    std::filesystem::remove_all(root, error);
}

/// @brief A new config epoch resets the sequence without emitting a gap.
void test_encoder_restart_not_gap() {
    const std::string root = temp_root() + "-encoder-restart";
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
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Restart";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/restart", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::vector<std::byte> frame(256, std::byte{0x11});
    for (std::uint64_t epoch = 1; epoch <= 2; ++epoch) {
        nexigen::recorder::VideoStreamConfig config{};
        config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
        config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
        config.width = 64;
        config.height = 64;
        config.config_epoch = epoch;
        for (std::uint64_t sequence = 0; sequence < 3; ++sequence) {
            nexigen::recorder::VideoFrameRef reference{};
            reference.capture_mono_ns = epoch * 1000U + sequence;
            reference.source_sequence = sequence;
            reference.config_epoch = epoch;
            NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
        }
    }
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    std::uint64_t records = 0;
    std::uint64_t gaps = 0;
    NX_CHECK(reader->verify(records, gaps).has_value());
    // @scenario recorder/video-storage#Encoder restart is not a gap
    NX_CHECK(gaps == 0U);
    auto datasets = reader->datasets();
    NX_CHECK(datasets.has_value() && datasets->size() == 1U);
    if (datasets.has_value() && !datasets->empty()) {
        // @scenario recorder/video-storage#Config epoch groups frames
        NX_CHECK((*datasets)[0].config_epochs.size() == 2U);
        NX_CHECK((*datasets)[0].gaps == 0U);
    }
    std::filesystem::remove_all(root, error);
}

/// @brief Every video reference names the sequence of the segment it lives in,
///        also when a single `.nxrec` is opened without the manifest.
void test_multi_segment_video_refs() {
    const std::string root = temp_root() + "-multi-video";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_records = 4;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;

    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Segments";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    nexigen::recorder::VideoStreamConfig config{};
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 64;
    config.height = 64;
    config.config_epoch = 1;
    const std::vector<std::byte> frame(512, std::byte{0x27});
    for (std::uint64_t i = 0; i < 12; ++i) {
        nexigen::recorder::VideoFrameRef reference{};
        reference.capture_mono_ns = i * 20'000'000;
        reference.source_sequence = i;
        reference.config_epoch = 1;
        NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
    }
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    NX_CHECK(reader->manifest().segments.size() > 1U);
    std::size_t segments_checked = 0;
    std::size_t refs_checked = 0;
    for (const auto& segment : reader->manifest().segments) {
        if (segment.vid_bytes == 0U) {
            continue;
        }
        const auto isolated = nexigen::recorder::SessionReader::open_segment(
            reader->directory() + "/" + segment.rec_path);
        NX_CHECK(isolated.has_value());
        if (!isolated.has_value()) {
            continue;
        }
        NX_CHECK(isolated->manifest().segments.front().seq == segment.seq);
        ++segments_checked;
        struct RefState {
            const nexigen::recorder::SessionReader* reader;
            std::uint32_t expected_seq;
            std::size_t refs;
        } state{&*isolated, segment.seq, 0};
        const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                std::span<const std::byte> payload, std::uint64_t /*offset*/) {
            auto& s = *static_cast<RefState*>(context);
            if (header.type !=
                static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef)) {
                return true;
            }
            nexigen::recorder::VideoFrameRef ref{};
            std::memcpy(&ref, payload.data(), sizeof(ref));
            // @scenario recorder/video-storage#Reference identifies its segment
            NX_CHECK(ref.vid_segment_seq == s.expected_seq);
            NX_CHECK(s.reader->read_video(ref).has_value());
            ++s.refs;
            return true;
        };
        NX_CHECK(isolated->for_each(0, false, 0, 0, false, visitor, &state).has_value());
        refs_checked += state.refs;
    }
    NX_CHECK(segments_checked > 1U);
    NX_CHECK(refs_checked > 0U);
    std::filesystem::remove_all(root, error);
}

struct VideoDeclState {
    std::vector<std::uint16_t> order{};
    std::size_t declarations{0};
    std::size_t frames{0};
    bool declaration_before_first_frame{false};
    bool epoch2_declaration_before_epoch2_frame{false};
    bool names_ok{true};
    std::uint64_t current_epoch{0};
    bool epoch2_frame_seen{false};
};

bool visit_video_decl_record(void* context, const nexigen::recorder::RecordHeader& header,
                             std::span<const std::byte> payload, std::uint64_t /*offset*/) {
    auto& local = *static_cast<VideoDeclState*>(context);
    if (header.channel_id != 1U) {
        return true;
    }
    local.order.push_back(header.type);
    if (header.type ==
        static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoStreamConfig)) {
        nexigen::recorder::VideoStreamConfig config{};
        if (!nexigen::recorder::decode_video_stream_config(payload, config)) {
            local.names_ok = false;
            return true;
        }
        ++local.declarations;
        if (config.stream_name_view() != "cam") {
            local.names_ok = false;
        }
        local.current_epoch = config.config_epoch;
        if (local.frames == 0U) {
            local.declaration_before_first_frame = true;
        }
        if (config.config_epoch == 2U && local.frames > 0U && !local.epoch2_frame_seen) {
            local.epoch2_declaration_before_epoch2_frame = true;
        }
        return true;
    }
    if (header.type == static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef)) {
        nexigen::recorder::VideoFrameRef reference{};
        if (!nexigen::recorder::decode_video_frame_ref(payload, reference)) {
            local.names_ok = false;
            return true;
        }
        if (reference.stream_name_view() != "cam") {
            local.names_ok = false;
        }
        if (reference.config_epoch != local.current_epoch) {
            local.names_ok = false;
        }
        if (reference.config_epoch == 2U) {
            local.epoch2_frame_seen = true;
        }
        ++local.frames;
    }
    return true;
}

/// @brief The first frame is preceded by an epoch declaration and an encoder
///        restart writes a new declaration before its first frame.
void test_video_declarations_and_epochs() {
    const std::string root = temp_root() + "-video-declarations";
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
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.VideoDecl";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::vector<std::byte> frame(128, std::byte{0x22});
    for (std::uint64_t epoch = 1; epoch <= 2; ++epoch) {
        nexigen::recorder::VideoStreamConfig config{};
        config.set_stream_name("cam");
        config.codec =
            static_cast<std::uint16_t>(epoch == 1U ? nexigen::recorder::VideoCodec::H265
                                                   : nexigen::recorder::VideoCodec::H264);
        config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
        config.width = 64;
        config.height = 48;
        config.config_epoch = epoch;
        for (std::uint64_t sequence = 0; sequence < 2U; ++sequence) {
            nexigen::recorder::VideoFrameRef reference{};
            reference.set_stream_name("cam");
            reference.capture_mono_ns = epoch * 1'000'000U + sequence;
            reference.source_sequence = sequence;
            reference.config_epoch = epoch;
            reference.codec = config.codec;
            reference.bitstream = config.bitstream;
            reference.width = config.width;
            reference.height = config.height;
            NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
        }
    }
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    VideoDeclState state{};
    NX_CHECK(
        reader->for_each(0U, false, 0U, 0U, false, visit_video_decl_record, &state).has_value());
    NX_CHECK(!state.order.empty());
    // @scenario recorder/video-storage#First frame is preceded by a declaration
    NX_CHECK(!state.order.empty() &&
             state.order.front() ==
                 static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoStreamConfig));
    NX_CHECK(state.declaration_before_first_frame);
    NX_CHECK(state.declarations == 2U);
    NX_CHECK(state.frames == 4U);
    NX_CHECK(state.names_ok);
    // @scenario recorder/video-storage#Encoder restart starts an epoch
    NX_CHECK(state.epoch2_declaration_before_epoch2_frame);
    std::filesystem::remove_all(root, error);
}

/// @brief Default CRC-off references carry no per-frame CRC, an arbitrary
///        bitstream is stored verbatim, and the 64-bit source sequence survives.
void test_video_reference_metadata_and_default_off() {
    const std::string root = temp_root() + "-video-metadata";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    // @scenario recorder/video-storage#CRC off is the default
    NX_CHECK(settings.video_crc == nexigen::recorder::VideoCrcMode::Off);
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.VideoMeta";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    nexigen::recorder::VideoStreamConfig config{};
    config.set_stream_name("cam");
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 33;
    config.height = 17;
    config.config_epoch = 7;
    std::vector<std::byte> frame(257U);
    for (std::size_t i = 0; i < frame.size(); ++i) {
        frame[i] = static_cast<std::byte>((i * 37U + 11U) & 0xFFU);
    }
    constexpr std::uint64_t kSourceSequence = 0x1234'5678'9ABC'DEF0ULL;
    nexigen::recorder::VideoFrameRef reference{};
    reference.set_stream_name("cam");
    reference.capture_mono_ns = 123'456'789ULL;
    reference.source_sequence = kSourceSequence;
    reference.config_epoch = 7;
    reference.codec = config.codec;
    reference.bitstream = config.bitstream;
    reference.width = config.width;
    reference.height = config.height;
    NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    struct MetaState {
        bool found{false};
        nexigen::recorder::VideoFrameRef reference{};
    } state{};
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                            std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& local = *static_cast<MetaState*>(context);
        if (header.type !=
            static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef)) {
            return true;
        }
        local.found = nexigen::recorder::decode_video_frame_ref(payload, local.reference);
        return true;
    };
    NX_CHECK(reader->for_each(0U, false, 0U, 0U, false, visitor, &state).has_value());
    NX_CHECK(state.found);
    // @scenario recorder/video-storage#Source sequence survives
    NX_CHECK(state.reference.source_sequence == kSourceSequence);
    NX_CHECK(state.reference.vid_crc32c == 0U);
    NX_CHECK(state.reference.capture_mono_ns == 123'456'789ULL);
    NX_CHECK(state.reference.config_epoch == 7U);
    NX_CHECK(state.reference.stream_name_view() == "cam");
    const auto bytes = reader->read_video(state.reference);
    // @scenario recorder/video-storage#Encoder output is opaque bytes
    NX_CHECK(bytes.has_value());
    if (bytes.has_value()) {
        NX_CHECK(*bytes == frame);
    }
    std::filesystem::remove_all(root, error);
}

/// @brief Stream names survive text/format/JSON round-trips and hostile JSON
///        leaves video value objects unchanged without throwing.
void test_video_name_roundtrip_and_hostile_json() {
    using namespace nexigen::recorder;

    VideoStreamConfig config{};
    config.set_stream_name("up_right_front_cam");
    config.codec = static_cast<std::uint16_t>(VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(BitstreamFormat::AnnexB);
    config.width = 1920U;
    config.height = 1080U;
    config.timebase_num = 1U;
    config.timebase_den = 30U;
    config.config_epoch = 9U;
    config.extradata_size = 4U;
    config.extradata[0] = 0x01U;
    config.extradata[3] = 0x04U;
    VideoFrameRef reference{};
    reference.set_stream_name("up_right_front_cam");
    reference.vid_segment_seq = 3U;
    reference.vid_offset = 4096U;
    reference.vid_size = 1024U;
    reference.vid_crc32c = 0xABCDU;
    reference.codec = static_cast<std::uint16_t>(VideoCodec::H265);
    reference.bitstream = static_cast<std::uint16_t>(BitstreamFormat::AnnexB);
    reference.width = 1920U;
    reference.height = 1080U;
    reference.capture_mono_ns = 99U;
    reference.source_sequence = 5U;
    reference.config_epoch = 9U;

    // @scenario recorder/video-storage#Name round-trips through text and JSON
    NX_CHECK(config.to_string().find("up_right_front_cam") != std::string::npos);
    NX_CHECK(std::format("{}", config) == config.to_string());
    const nlohmann::json config_json = config;
    VideoStreamConfig config_back{};
    from_json(config_json, config_back);
    NX_CHECK(config_back.stream_name_view() == "up_right_front_cam");
    NX_CHECK(config_back.codec == config.codec);
    NX_CHECK(config_back.bitstream == config.bitstream);
    NX_CHECK(config_back.width == config.width && config_back.height == config.height);
    NX_CHECK(config_back.timebase_num == config.timebase_num &&
             config_back.timebase_den == config.timebase_den);
    NX_CHECK(config_back.config_epoch == config.config_epoch);
    NX_CHECK(config_back.extradata[0] == 0x01U && config_back.extradata[3] == 0x04U);
    NX_CHECK(reference.to_string().find("up_right_front_cam") != std::string::npos);
    NX_CHECK(std::format("{}", reference) == reference.to_string());
    const nlohmann::json reference_json = reference;
    VideoFrameRef reference_back{};
    from_json(reference_json, reference_back);
    NX_CHECK(reference_back.stream_name_view() == "up_right_front_cam");
    NX_CHECK(reference_back.vid_segment_seq == reference.vid_segment_seq);
    NX_CHECK(reference_back.vid_offset == reference.vid_offset);
    NX_CHECK(reference_back.vid_size == reference.vid_size);
    NX_CHECK(reference_back.vid_crc32c == reference.vid_crc32c);
    NX_CHECK(reference_back.capture_mono_ns == reference.capture_mono_ns);
    NX_CHECK(reference_back.source_sequence == reference.source_sequence);
    NX_CHECK(reference_back.config_epoch == reference.config_epoch);

    // @scenario recorder/video-storage#Hostile JSON is ignored
    VideoStreamConfig hostile_config = config_back;
    from_json(nlohmann::json{{"stream_name", 7},
                             {"width", "bad"},
                             {"codec", false},
                             {"config_epoch", "x"},
                             {"extradata", "bad"}},
              hostile_config);
    NX_CHECK(hostile_config.stream_name_view() == "up_right_front_cam");
    NX_CHECK(hostile_config.width == config.width);
    NX_CHECK(hostile_config.codec == config.codec);
    NX_CHECK(hostile_config.config_epoch == config.config_epoch);
    NX_CHECK(hostile_config.extradata_size == config.extradata_size);
    from_json(nlohmann::json::array(), hostile_config);
    NX_CHECK(hostile_config.stream_name_view() == "up_right_front_cam");
    VideoFrameRef hostile_reference = reference_back;
    from_json(nlohmann::json{{"stream_name", false},
                             {"vid_offset", "bad"},
                             {"source_sequence", 1.5},
                             {"vid_crc32c", -1}},
              hostile_reference);
    NX_CHECK(hostile_reference.stream_name_view() == "up_right_front_cam");
    NX_CHECK(hostile_reference.vid_offset == reference.vid_offset);
    NX_CHECK(hostile_reference.source_sequence == reference.source_sequence);
    NX_CHECK(hostile_reference.vid_crc32c == reference.vid_crc32c);
    from_json(nlohmann::json::array(), hostile_reference);
    NX_CHECK(hostile_reference.stream_name_view() == "up_right_front_cam");
}

/// @brief A sequence jump inside one epoch emits one explicit gap record with
///        the first lost sequence and lost count.
void test_video_gap_payload_contract() {
    const std::string root = temp_root() + "-video-gap-payload";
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
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.VideoGap";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    nexigen::recorder::VideoStreamConfig config{};
    config.set_stream_name("cam");
    config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    config.width = 64;
    config.height = 64;
    config.config_epoch = 1;
    const std::vector<std::byte> frame(64, std::byte{0x44});
    for (const std::uint64_t sequence : {0ULL, 3ULL}) {
        nexigen::recorder::VideoFrameRef reference{};
        reference.set_stream_name("cam");
        reference.source_sequence = sequence;
        reference.capture_mono_ns = 1'000U + sequence * 1'000U;
        reference.config_epoch = 1;
        NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
    }
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    struct GapState {
        bool found{false};
        nexigen::recorder::GapMarkerPayload gap{};
    } state{};
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                            std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& local = *static_cast<GapState*>(context);
        if (header.type != static_cast<std::uint16_t>(nexigen::recorder::RecordType::GapMarker) ||
            payload.size() != sizeof(nexigen::recorder::GapMarkerPayload)) {
            return true;
        }
        std::memcpy(&local.gap, payload.data(), sizeof(local.gap));
        local.found = true;
        return true;
    };
    NX_CHECK(reader->for_each(0U, false, 0U, 0U, false, visitor, &state).has_value());
    // @scenario recorder/video-storage#Lost frames produce a gap record
    NX_CHECK(state.found);
    NX_CHECK(state.gap.first_lost_sequence == 1U);
    NX_CHECK(state.gap.lost_count == 2U);
    NX_CHECK(state.gap.reason ==
             static_cast<std::uint16_t>(nexigen::recorder::GapReason::StreamDiscontinuity));
    std::filesystem::remove_all(root, error);
}

/// @brief Recording works for every codec tag without a media dependency.
void test_video_every_codec_tag_records() {
    const std::string root = temp_root() + "-video-codecs";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    const std::string recorder_cmake =
        read_text_file(repository_root() / "src/recorder/CMakeLists.txt");
    NX_CHECK(recorder_cmake.find("nexigen_media") == std::string::npos);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.index_stride_bytes = 4096;
    settings.index_interval_ns = 1;
    settings.video_frame_buffer_bytes = 8192;
    settings.max_record_bytes = 4096;
    settings.min_free_bytes = 0;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.VideoCodecs";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/camera", 1, nexigen::recorder::DatasetKind::Video, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::vector<std::byte> frame(64, std::byte{0x5A});
    std::uint64_t epoch = 1;
    for (const auto& entry : nexigen::core::EnumTraits<nexigen::recorder::VideoCodec>::entries) {
        nexigen::recorder::VideoStreamConfig config{};
        config.set_stream_name("cam");
        config.codec = static_cast<std::uint16_t>(entry.value);
        config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::Raw);
        config.width = 8;
        config.height = 8;
        config.config_epoch = epoch++;
        nexigen::recorder::VideoFrameRef reference{};
        reference.set_stream_name("cam");
        reference.capture_mono_ns = epoch * 1'000U;
        reference.source_sequence = 0;
        reference.config_epoch = config.config_epoch;
        reference.codec = config.codec;
        reference.bitstream = config.bitstream;
        reference.width = config.width;
        reference.height = config.height;
        NX_CHECK(writer->append_video(*channel, config, reference, frame).has_value());
    }
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    std::vector<std::uint16_t> stored{};
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                            std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        if (header.type !=
            static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef)) {
            return true;
        }
        nexigen::recorder::VideoFrameRef reference{};
        if (nexigen::recorder::decode_video_frame_ref(payload, reference)) {
            static_cast<std::vector<std::uint16_t>*>(context)->push_back(reference.codec);
        }
        return true;
    };
    NX_CHECK(reader->for_each(0U, false, 0U, 0U, false, visitor, &stored).has_value());
    // @scenario recorder/video-storage#No media dependency
    NX_CHECK(stored.size() ==
             nexigen::core::EnumTraits<nexigen::recorder::VideoCodec>::entries.size());
    for (const auto& entry : nexigen::core::EnumTraits<nexigen::recorder::VideoCodec>::entries) {
        const auto codec = static_cast<std::uint16_t>(entry.value);
        NX_CHECK(std::find(stored.begin(), stored.end(), codec) != stored.end());
    }
    std::filesystem::remove_all(root, error);
}
