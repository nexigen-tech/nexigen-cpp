// nexigen::recorder — split test translation unit.
#include "recorder_test_support.hpp"

void check_wire_struct_serialization() {
    using namespace nexigen::recorder;

    using namespace nexigen::recorder;

    // @scenario recorder/raw-storage#Enums round-trip
    check_recorder_enum_vocabulary<RecorderFormat>();
    check_recorder_enum_vocabulary<TimeDomain>();
    check_recorder_enum_vocabulary<RecordType>();
    // @scenario recorder/video-storage#Video enums round-trip
    check_recorder_enum_vocabulary<GapReason>();
    check_recorder_enum_vocabulary<VideoCodec>();
    check_recorder_enum_vocabulary<BitstreamFormat>();
    check_recorder_enum_vocabulary<VideoCrcMode>();
    check_recorder_enum_vocabulary<DatasetKind>();
    check_recorder_enum_vocabulary<RetentionPolicy>();
    // @scenario recorder/export#Export formats round-trip
    check_recorder_enum_vocabulary<ExportFormat>();
    check_recorder_enum_vocabulary<VideoExportFormat>();
    for (const auto& entry : nexigen::core::EnumTraits<nexigen::chrono::TimeDomainClass>::entries) {
        NX_CHECK(nexigen::chrono::to_string(entry.value) == entry.name);
        nexigen::chrono::TimeDomainClass parsed{};
        NX_CHECK(nexigen::chrono::from_string(entry.name, parsed));
        NX_CHECK(parsed == entry.value);
        NX_CHECK(std::format("{}", entry.value) == entry.name);
        const nlohmann::json encoded = entry.value;
        nexigen::chrono::TimeDomainClass decoded{};
        nexigen::chrono::from_json(encoded, decoded);
        NX_CHECK(decoded == entry.value);
    }

    RecordHeader header{};
    header.magic = kRecordMagic;
    header.type = static_cast<std::uint16_t>(RecordType::ComPayload);
    header.flags = 3U;
    header.channel_id = 7U;
    header.payload_size = 11U;
    header.commit_mono_ns = 13U;
    header.sequence = 17U;
    header.publisher_id = 19U;
    header.header_crc32c = 23U;
    header.payload_crc32c = 29U;
    NX_CHECK(!header.to_string().empty());
    NX_CHECK(std::format("{}", header) == header.to_string());
    {
        const nlohmann::json j = header;
        RecordHeader back{};
        from_json(j, back);
        NX_CHECK(back.magic == header.magic && back.type == header.type);
        NX_CHECK(back.channel_id == header.channel_id);
        NX_CHECK(back.payload_size == header.payload_size);
        NX_CHECK(back.commit_mono_ns == header.commit_mono_ns);
        NX_CHECK(back.sequence == header.sequence && back.publisher_id == header.publisher_id);
        NX_CHECK(back.header_crc32c == header.header_crc32c);
        NX_CHECK(back.payload_crc32c == header.payload_crc32c);
    }

    IndexEntry index{};
    index.commit_ns = 1U;
    index.rec_offset = 2U;
    index.min_event_ns = 3U;
    index.max_event_ns = 4U;
    index.channel_mask = 5U;
    index.end_rec_offset = 6U;
    index.record_count = 7U;
    index.flags = 8U;
    index.entry_crc32c = 9U;
    NX_CHECK(!index.to_string().empty());
    {
        const nlohmann::json j = index;
        IndexEntry back{};
        from_json(j, back);
        NX_CHECK(back.commit_ns == 1U && back.rec_offset == 2U && back.record_count == 7U);
        NX_CHECK(back.entry_crc32c == 9U);
    }

    VideoFrameRef frame{};
    frame.vid_segment_seq = 2U;
    frame.vid_offset = 4096U;
    frame.vid_size = 1024U;
    frame.vid_crc32c = 0xABCDU;
    frame.codec = static_cast<std::uint16_t>(VideoCodec::H265);
    frame.bitstream = static_cast<std::uint16_t>(BitstreamFormat::AnnexB);
    frame.width = 1920U;
    frame.height = 1080U;
    frame.capture_mono_ns = 99U;
    frame.source_sequence = 5U;
    frame.config_epoch = 3U;
    NX_CHECK(!frame.to_string().empty());
    {
        // @scenario recorder/video-storage#Frame reference round-trips
        const nlohmann::json j = frame;
        VideoFrameRef back{};
        from_json(j, back);
        NX_CHECK(back.vid_offset == 4096U && back.vid_size == 1024U);
        NX_CHECK(back.codec == static_cast<std::uint16_t>(VideoCodec::H265));
        NX_CHECK(back.bitstream == static_cast<std::uint16_t>(BitstreamFormat::AnnexB));
        NX_CHECK(back.width == 1920U && back.capture_mono_ns == 99U);
    }

    VideoStreamConfig config{};
    config.codec = static_cast<std::uint16_t>(VideoCodec::H264);
    config.bitstream = static_cast<std::uint16_t>(BitstreamFormat::Avcc);
    config.width = 1280U;
    config.height = 720U;
    config.timebase_num = 1U;
    config.timebase_den = 30U;
    config.extradata_size = 3U;
    config.config_epoch = 4U;
    config.extradata[0] = 0xAAU;
    config.extradata[1] = 0xBBU;
    config.extradata[2] = 0xCCU;
    NX_CHECK(!config.to_string().empty());
    {
        // @scenario recorder/video-storage#Stream configuration round-trips
        const nlohmann::json j = config;
        VideoStreamConfig back{};
        from_json(j, back);
        NX_CHECK(back.width == 1280U && back.timebase_den == 30U);
        NX_CHECK(back.extradata[0] == 0xAAU && back.extradata[2] == 0xCCU);
    }

    GapMarkerPayload gap{};
    gap.first_lost_sequence = 11U;
    gap.lost_count = 3U;
    gap.reason = static_cast<std::uint16_t>(GapReason::IoBackpressure);
    NX_CHECK(!gap.to_string().empty());
    {
        const nlohmann::json j = gap;
        GapMarkerPayload back{};
        from_json(j, back);
        NX_CHECK(back.first_lost_sequence == 11U && back.lost_count == 3U);
        NX_CHECK(back.reason == static_cast<std::uint16_t>(GapReason::IoBackpressure));
    }

    TimeSyncPayload sync{};
    sync.mono_ns = 5U;
    sync.utc_offset_ns = 100U;
    NX_CHECK(!sync.to_string().empty());
    {
        const nlohmann::json j = sync;
        TimeSyncPayload back{};
        from_json(j, back);
        NX_CHECK(back.mono_ns == 5U && back.utc_offset_ns == 100U);
    }

    // @scenario recorder/raw-storage#Snapshot round-trip
    nexigen::chrono::TimeSnapshot snapshot{};
    snapshot.generation = 9U;
    snapshot.boot_token = 0x1234U;
    snapshot.sync_mode = nexigen::chrono::SyncMode::PtpSynced;
    snapshot.status = nexigen::chrono::TimeBaseStatus::Ready;
    snapshot.service_flags = nexigen::chrono::ServiceFlag::PhcPresent |
                             nexigen::chrono::ServiceFlag::DeclaredDomainsComplete;
    snapshot.monotonic_raw_ns = 123U;
    snapshot.domain_count = 2U;
    snapshot.domains[0].domain_id = 7U;
    snapshot.domains[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    snapshot.domains[0].lock = nexigen::chrono::LockState::Locked;
    snapshot.domains[0].epoch = 5U;
    snapshot.domains[0].value = 4'000U;
    snapshot.domains[1].domain_id = nexigen::chrono::k_realtime_domain_id;
    snapshot.domains[1].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    snapshot.domains[1].lock = nexigen::chrono::LockState::FreeRun;
    snapshot.domains[1].epoch = 1U;
    snapshot.domains[1].value = 5'000U;
    const nlohmann::json snapshot_json = snapshot;
    nexigen::chrono::TimeSnapshot snapshot_back{};
    nexigen::chrono::from_json(snapshot_json, snapshot_back);
    NX_CHECK(snapshot_back.generation == snapshot.generation);
    NX_CHECK(snapshot_back.boot_token == snapshot.boot_token);
    NX_CHECK(snapshot_back.sync_mode == snapshot.sync_mode);
    NX_CHECK(snapshot_back.status == snapshot.status);
    NX_CHECK(snapshot_back.service_flags.has(nexigen::chrono::ServiceFlag::PhcPresent));
    NX_CHECK(
        snapshot_back.service_flags.has(nexigen::chrono::ServiceFlag::DeclaredDomainsComplete));
    NX_CHECK(snapshot_back.domain_count == 2U);
    NX_CHECK(snapshot_back.domains[0].domain_id == 7U);
    NX_CHECK(snapshot_back.domains[0].epoch == 5U);
    NX_CHECK(snapshot_back.domains[0].value == 4'000U);
    NX_CHECK(snapshot_back.domains[0].lock == nexigen::chrono::LockState::Locked);
    NX_CHECK(snapshot_back.domains[1].domain_class ==
             nexigen::chrono::TimeDomainClass::SystemClock);

    SegmentFooter footer{};
    footer.magic = kFooterMagic;
    footer.version = kFormatVersion;
    footer.total_records = 10U;
    footer.total_gaps = 1U;
    footer.rec_bytes = 1000U;
    footer.vid_bytes = 2000U;
    footer.index_entries = 4U;
    footer.end_commit_ns = 42U;
    footer.footer_crc32c = 7U;
    NX_CHECK(!footer.to_string().empty());
    {
        const nlohmann::json j = footer;
        SegmentFooter back{};
        from_json(j, back);
        NX_CHECK(back.magic == kFooterMagic && back.total_records == 10U);
        NX_CHECK(back.rec_bytes == 1000U && back.footer_crc32c == 7U);
    }
}

void check_declaration_and_manifest_serialization() {
    using namespace nexigen::recorder;
    // @scenario recorder/raw-storage#Manifest, segment, and declarations round-trip
    SchemaDeclare schema{};
    schema.id = 5U;
    schema.name = "test.Schema";
    schema.version = 2U;
    schema.encoding = "jsonschema";
    schema.units = "m/s";
    schema.endianness = "big";
    schema.data = {1U, 2U, 3U};
    schema.data_crc32c = 99U;
    NX_CHECK(!schema.to_string().empty());
    NX_CHECK(nexigen::recorder::to_string(schema) == schema.to_string());
    NX_CHECK(schema.validate().has_value());
    {
        const nlohmann::json j = schema;
        SchemaDeclare back{};
        from_json(j, back);
        NX_CHECK(back.id == 5U && back.name == "test.Schema");
        NX_CHECK(back.units == "m/s" && back.endianness == "big");
        NX_CHECK(back.data.size() == 3U && back.data_crc32c == 99U);
    }

    ChannelDeclare channel{};
    channel.id = 2U;
    channel.schema_id = 5U;
    channel.topic = "test/topic";
    channel.kind = DatasetKind::Video;
    channel.message_encoding = "raw";
    channel.metadata = R"({"k":1})";
    channel.native_domain = "device";
    channel.domain_id = 7U;
    channel.domain_epoch = 8U;
    channel.domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    channel.access_mode = nexigen::chrono::DeviceAccessMode::ManualPair;
    NX_CHECK(!channel.to_string().empty());
    NX_CHECK(channel.validate().has_value());
    {
        const nlohmann::json j = channel;
        ChannelDeclare back{};
        from_json(j, back);
        NX_CHECK(back.topic == "test/topic" && back.kind == DatasetKind::Video);
        NX_CHECK(back.metadata == channel.metadata);
        NX_CHECK(back.domain_class == nexigen::chrono::TimeDomainClass::DeviceClock);
        NX_CHECK(back.access_mode == nexigen::chrono::DeviceAccessMode::ManualPair);
    }

    SegmentInfo segment{};
    segment.seq = 3U;
    segment.rec_path = "seg.nxrec";
    segment.idx_path = "seg.nxidx";
    segment.vid_path = "seg.nxvid";
    segment.closed = true;
    segment.records = 12U;
    segment.gaps = 1U;
    segment.rec_bytes = 500U;
    segment.vid_bytes = 600U;
    segment.start_commit_ns = 1U;
    segment.end_commit_ns = 2U;
    NX_CHECK(!segment.to_string().empty());
    NX_CHECK(nexigen::recorder::to_string(segment) == segment.to_string());
    {
        const nlohmann::json j = segment;
        SegmentInfo back{};
        from_json(j, back);
        NX_CHECK(back.seq == 3U && back.rec_path == "seg.nxrec");
        NX_CHECK(back.closed && back.records == 12U && back.vid_bytes == 600U);
    }
    SessionManifest manifest{};
    manifest.format = RecorderFormat::Raw;
    manifest.version = kFormatVersion;
    manifest.session_id = "sess";
    manifest.time_domain = TimeDomain::MonotonicRaw;
    manifest.boot_token = "0123456789abcdef";
    manifest.boot_uuid = "01234567-89ab-cdef-0123-456789abcdef";
    manifest.time_base_epoch = 7U;
    manifest.run_id = "run-42";
    manifest.settings.session_root = "/tmp";
    manifest.settings.session_id = "sess";
    manifest.schemas.push_back(schema);
    manifest.channels.push_back(channel);
    manifest.segments.push_back(segment);
    manifest.clean_close = true;
    NX_CHECK(!manifest.to_string().empty());
    NX_CHECK(nexigen::recorder::to_string(manifest) == manifest.to_string());
    {
        const nlohmann::json j = manifest;
        SessionManifest back{};
        from_json(j, back);
        NX_CHECK(back.session_id == "sess" && back.time_domain == TimeDomain::MonotonicRaw);
        NX_CHECK(back.boot_uuid == manifest.boot_uuid && back.time_base_epoch == 7U);
        // @scenario recorder/raw-storage#run_id round-trips
        NX_CHECK(back.run_id == "run-42");
        NX_CHECK(back.schemas.size() == 1U && back.channels.size() == 1U);
        NX_CHECK(back.segments.size() == 1U && back.clean_close);
        NX_CHECK(back.validate().has_value());
    }
}

void check_dataset_serialization() {
    using namespace nexigen::recorder;
    DatasetField field{};
    field.name = "speed";
    field.type = "f32";
    field.units = "m/s";
    field.offset = 4U;
    field.element_size = 4U;
    field.count = 1U;
    field.stride = 4U;
    NX_CHECK(!field.to_string().empty());
    NX_CHECK(nexigen::recorder::to_string(field) == field.to_string());
    {
        const nlohmann::json j = field;
        DatasetField back{};
        from_json(j, back);
        NX_CHECK(back.name == "speed" && back.type == "f32" && back.units == "m/s");
        NX_CHECK(back.offset == 4U && back.stride == 4U);
    }

    DatasetSegmentInfo dataset_segment{};
    dataset_segment.seq = 1U;
    dataset_segment.path = "seg.nxrec";
    dataset_segment.records = 9U;
    dataset_segment.gaps = 0U;
    dataset_segment.bytes = 123U;
    dataset_segment.start_event_ns = 10U;
    dataset_segment.end_event_ns = 20U;
    dataset_segment.closed = true;
    NX_CHECK(!dataset_segment.to_string().empty());
    NX_CHECK(nexigen::recorder::to_string(dataset_segment) == dataset_segment.to_string());
    {
        const nlohmann::json j = dataset_segment;
        DatasetSegmentInfo back{};
        from_json(j, back);
        NX_CHECK(back.seq == 1U && back.path == "seg.nxrec" && back.closed);
        NX_CHECK(back.bytes == 123U && back.end_event_ns == 20U);
    }

    DatasetInfo dataset{};
    dataset.channel_id = 2U;
    dataset.kind = DatasetKind::Telemetry;
    dataset.name = "test/topic";
    dataset.schema_id = 5U;
    dataset.schema_name = "test.Schema";
    dataset.schema_encoding = "jsonschema";
    dataset.message_encoding = "nexigen.pod";
    dataset.native_domain = "host_counter";
    dataset.domain_id = 4U;
    dataset.domain_epoch = 1U;
    dataset.codec = VideoCodec::H265;
    dataset.bitstream = BitstreamFormat::AnnexB;
    dataset.width = 64U;
    dataset.height = 32U;
    dataset.extradata_size = 1U;
    dataset.records = 9U;
    dataset.gaps = 1U;
    dataset.payload_bytes = 100U;
    dataset.first_event_ns = 1U;
    dataset.last_event_ns = 2U;
    dataset.first_rec_offset = 48U;
    dataset.last_rec_offset = 96U;
    dataset.closed = true;
    dataset.config_epochs = {1U, 2U};
    dataset.fields.push_back(field);
    dataset.segments.push_back(dataset_segment);
    NX_CHECK(!dataset.to_string().empty());
    NX_CHECK(nexigen::recorder::to_string(dataset) == dataset.to_string());
    {
        // @scenario recorder/export#Dataset information round-trips
        const nlohmann::json j = dataset;
        DatasetInfo back{};
        from_json(j, back);
        NX_CHECK(back.channel_id == 2U && back.name == "test/topic");
        NX_CHECK(back.native_domain == "host_counter" && back.domain_id == 4U);
        NX_CHECK(back.codec == VideoCodec::H265);
        NX_CHECK(back.config_epochs.size() == 2U && back.config_epochs[1] == 2U);
        NX_CHECK(back.fields.size() == 1U && back.fields[0].name == "speed");
        NX_CHECK(back.segments.size() == 1U && back.segments[0].path == "seg.nxrec");
    }
}

void test_recorder_serialization_extended() {
    check_wire_struct_serialization();
    check_declaration_and_manifest_serialization();
    check_dataset_serialization();
}

void test_config_loader_errors() {
    const std::string root = temp_root() + "-cfg-errors";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    const auto write = [&root](const std::string& name, const std::string& text) {
        const std::string path = root + "/" + name;
        std::ofstream output(path);
        output << text;
        return path;
    };

    NX_CHECK(!nexigen::recorder::load_recorder_config(root + "/missing.json").has_value());
    if (const auto missing = nexigen::recorder::load_recorder_config(root + "/missing.json");
        !missing.has_value()) {
        NX_CHECK(missing.error() == nexigen::core::ErrorCode::NotFound);
    }

    const auto malformed = write("malformed.json", "{not json");
    NX_CHECK(!nexigen::recorder::load_recorder_config(malformed).has_value());
    const auto no_storage = write("no-storage.json", R"({"schemas":[]})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(no_storage).has_value());
    const auto bad_storage =
        write("bad-storage.json", R"({"storage":{"session_root":"relative","session_id":"s"}})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(bad_storage).has_value());

    const std::string schema_path = write("schema.json", R"({"type":"object"})");
    const auto bad_schema_entry =
        write("bad-schema-entry.json",
              R"({"storage":{"session_root":")" + root + R"(","session_id":"s"},"schemas":[42]})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(bad_schema_entry).has_value());
    const auto no_schema_path =
        write("no-schema-path.json", R"({"storage":{"session_root":")" + root +
                                         R"(","session_id":"s"},"schemas":[{"id":1}]})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(no_schema_path).has_value());
    const auto unreadable_schema =
        write("unreadable-schema.json",
              R"({"storage":{"session_root":")" + root +
                  R"(","session_id":"s"},)"
                  R"("schemas":[{"id":1,"name":"n","encoding":"jsonschema","path":")" +
                  root + R"(/nope.json"}]})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(unreadable_schema).has_value());
    const auto bad_digest = write(
        "bad-digest.json", R"({"storage":{"session_root":")" + root +
                               R"(","session_id":"s"},)"
                               R"("schemas":[{"id":1,"name":"n","encoding":"jsonschema","path":")" +
                               schema_path + R"(","sha256":"deadbeef"}]})");
    const auto digest = nexigen::recorder::load_recorder_config(bad_digest);
    NX_CHECK(!digest.has_value());
    if (!digest.has_value()) {
        NX_CHECK(digest.error() == nexigen::core::ErrorCode::SecurityError);
    }

    const std::string big_schema = root + "/big-schema.json";
    {
        std::ofstream out(big_schema, std::ios::binary);
        std::vector<char> blob(nexigen::recorder::kMaxSchemaBytes + 1U, 'x');
        out.write(blob.data(), static_cast<std::streamsize>(blob.size()));
    }
    const auto oversized_schema =
        write("oversized-schema.json",
              R"({"storage":{"session_root":")" + root +
                  R"(","session_id":"s"},)"
                  R"("schemas":[{"id":1,"name":"n","encoding":"jsonschema","path":")" +
                  big_schema + R"("}]})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(oversized_schema).has_value());

    const auto zero_digest =
        write("zero-digest.json",
              R"({"storage":{"session_root":")" + root +
                  R"(","session_id":"s"},)"
                  R"("schemas":[{"id":1,"name":"n","encoding":"jsonschema","path":")" +
                  schema_path + R"(","sha256":")" + std::string(64U, '0') + R"("}]})");
    const auto zero = nexigen::recorder::load_recorder_config(zero_digest);
    NX_CHECK(!zero.has_value());
    if (!zero.has_value()) {
        NX_CHECK(zero.error() == nexigen::core::ErrorCode::SecurityError);
    }

    const auto no_digest = write(
        "no-digest.json", R"({"storage":{"session_root":")" + root +
                              R"(","session_id":"s"},)"
                              R"("schemas":[{"id":1,"name":"n","encoding":"jsonschema","path":")" +
                              schema_path + R"("}]})");
    NX_CHECK(nexigen::recorder::load_recorder_config(no_digest).has_value());

    const auto bad_channel_entry =
        write("bad-channel-entry.json",
              R"({"storage":{"session_root":")" + root + R"(","session_id":"s"},"channels":[7]})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(bad_channel_entry).has_value());
    const auto invalid_channel =
        write("invalid-channel.json",
              R"({"storage":{"session_root":")" + root +
                  R"(","session_id":"s"},)"
                  R"("channels":[{"id":1,"schema_id":1,"topic":"","message_encoding":"raw"}]})");
    NX_CHECK(!nexigen::recorder::load_recorder_config(invalid_channel).has_value());

    std::filesystem::remove_all(root, error);
}

void run_writer_video_paths(const nexigen::recorder::StorageSettings& settings,
                            const nexigen::recorder::SchemaDeclare& schema,
                            const nexigen::recorder::ChannelDeclare& channel) {
    using namespace nexigen::recorder;
    // Video paths: wrong kind, oversized frame, per-frame CRC, and closed writer.
    nexigen::recorder::StorageSettings video_settings = settings;
    video_settings.session_id = "video";
    video_settings.video_crc = nexigen::recorder::VideoCrcMode::PerFrame;
    auto video_writer = nexigen::recorder::SessionWriter::create(video_settings);
    NX_CHECK(video_writer.has_value());
    if (video_writer.has_value()) {
        NX_CHECK(video_writer->declare_schema(schema).has_value());
        nexigen::recorder::ChannelDeclare video_channel = channel;
        video_channel.id = 1U;
        video_channel.kind = nexigen::recorder::DatasetKind::Video;
        NX_CHECK(video_writer->declare_channel(video_channel).has_value());
        nexigen::recorder::VideoStreamConfig stream{};
        stream.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H264);
        stream.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
        stream.width = 16U;
        stream.height = 16U;
        stream.timebase_num = 1U;
        stream.timebase_den = 30U;
        nexigen::recorder::VideoFrameRef reference{};
        reference.capture_mono_ns = 1U;
        const std::array<std::byte, 4> frame{std::byte{1}, std::byte{2}, std::byte{3},
                                             std::byte{4}};
        NX_CHECK(video_writer->append_video(1U, stream, reference, frame).has_value());
        NX_CHECK(!video_writer->append_video(9U, stream, reference, frame).has_value());
        const std::vector<std::byte> huge_frame(5000);
        NX_CHECK(!video_writer->append_video(1U, stream, reference, huge_frame).has_value());
        NX_CHECK(video_writer->close().has_value());
        NX_CHECK(!video_writer->append_video(1U, stream, reference, frame).has_value());
    }
}

void run_writer_move_and_retention_paths(const std::string& root,
                                         const nexigen::recorder::StorageSettings& settings,
                                         const nexigen::recorder::SchemaDeclare& schema,
                                         const nexigen::recorder::ChannelDeclare& channel,
                                         const std::vector<std::byte>& payload) {
    using namespace nexigen::recorder;
    std::error_code error;
    // A moved-from writer reports NotInitialized instead of touching null state.
    auto owner = nexigen::recorder::SessionWriter::create(settings);
    auto moved = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(owner.has_value() && moved.has_value());
    if (owner.has_value() && moved.has_value()) {
        *owner = std::move(*moved);
        NX_CHECK(!moved->declare_schema(schema).has_value());
        NX_CHECK(
            !moved->declare_channel("topic/x", 1U, nexigen::recorder::DatasetKind::Telemetry, "raw")
                 .has_value());
        NX_CHECK(!moved->rotate().has_value());
        nexigen::recorder::RecordShard shard{};
        NX_CHECK(!moved->append_from_shard(shard).has_value());
        static_cast<void>(owner->close());
    }

    // Retention Stop halts cleanly once the retention limit is exceeded.
    nexigen::recorder::StorageSettings stop = settings;
    stop.session_id = "stop";
    stop.retention = nexigen::recorder::RetentionPolicy::Stop;
    stop.retention_max_bytes = 1U;
    auto stop_writer = nexigen::recorder::SessionWriter::create(stop);
    NX_CHECK(stop_writer.has_value());
    if (stop_writer.has_value()) {
        NX_CHECK(stop_writer->declare_schema(schema).has_value());
        NX_CHECK(stop_writer->declare_channel(channel).has_value());
        NX_CHECK(
            stop_writer->append(nexigen::recorder::RecordType::ComPayload, 1U, payload, 1U, 1U, 1U)
                .has_value());
        const auto halted = stop_writer->rotate();
        NX_CHECK(!halted.has_value());
        if (!halted.has_value()) {
            NX_CHECK(halted.error() == nexigen::core::ErrorCode::ResourceExhausted);
        }
        static_cast<void>(stop_writer->close());
    }

    std::filesystem::remove_all(root, error);
}

void test_session_writer_error_paths() {
    using namespace nexigen::recorder;

    std::error_code error;
    const std::string root = temp_root() + "-writer-errors";
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings invalid{};
    invalid.session_root = "relative";
    invalid.session_id = "s";
    NX_CHECK(!nexigen::recorder::SessionWriter::create(invalid).has_value());

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = ""; // auto-generated
    settings.session_layout = "{session_id}/{label}";
    settings.min_free_bytes = 0;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 4096;
    settings.video_frame_buffer_bytes = 4096;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    NX_CHECK(!writer->manifest().session_id.empty());
    NX_CHECK(writer->current_segment_seq() == 0U);
    // @scenario recorder/raw-storage#Valid nested layout is created
    bool nested_session_found = false;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && entry.path().filename() == "session.json") {
            nested_session_found = entry.path().parent_path() != std::filesystem::path(root);
            break;
        }
    }
    NX_CHECK(nested_session_found);

    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Errors";
    schema.encoding = "jsonschema";
    schema.data = {1U, 2U, 3U};
    NX_CHECK(writer->declare_schema(schema).has_value());
    nexigen::recorder::SchemaDeclare duplicate = schema;
    duplicate.name = "test.Duplicate";
    NX_CHECK(!writer->declare_schema(duplicate).has_value()); // conflict
    nexigen::recorder::SchemaDeclare invalid_schema{};
    invalid_schema.id = 0;
    NX_CHECK(!writer->declare_schema(invalid_schema).has_value()); // invalid

    nexigen::recorder::ChannelDeclare channel{};
    channel.id = 1;
    channel.schema_id = 1;
    channel.topic = "test/topic";
    channel.message_encoding = "nexigen.pod";
    NX_CHECK(writer->declare_channel(channel).has_value());
    nexigen::recorder::ChannelDeclare duplicate_channel = channel;
    duplicate_channel.topic = "test/other";
    NX_CHECK(!writer->declare_channel(duplicate_channel).has_value()); // conflict id
    nexigen::recorder::ChannelDeclare missing_schema = channel;
    missing_schema.id = 2;
    missing_schema.schema_id = 99;
    NX_CHECK(!writer->declare_channel(missing_schema).has_value()); // not found
    nexigen::recorder::ChannelDeclare invalid_channel = channel;
    invalid_channel.id = 3;
    invalid_channel.topic = "";
    NX_CHECK(!writer->declare_channel(invalid_channel).has_value()); // invalid

    // Declare-by-topic reuses the id for the same pair and allocates a new one.
    const auto first_id = writer->declare_channel(
        "topic/a", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    const auto same_id = writer->declare_channel(
        "topic/a", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    const auto second_id =
        writer->declare_channel("topic/b", 1, nexigen::recorder::DatasetKind::Opaque, "protobuf");
    NX_CHECK(first_id.has_value() && same_id.has_value() && second_id.has_value());
    if (first_id && same_id && second_id) {
        NX_CHECK(*first_id == *same_id);
        NX_CHECK(*first_id != *second_id);
    }

    const std::vector<std::byte> payload(8);
    NX_CHECK(!writer->append(nexigen::recorder::RecordType::ComPayload, 55U, payload, 1U, 1U, 1U)
                  .has_value()); // undeclared channel
    const std::vector<std::byte> oversized(5000);
    NX_CHECK(
        !writer->append(nexigen::recorder::RecordType::ComPayload, *first_id, oversized, 1U, 1U, 1U)
             .has_value()); // above max_record_bytes
    NX_CHECK(
        writer->append(nexigen::recorder::RecordType::ComPayload, *first_id, payload, 1U, 1U, 1U)
            .has_value());

    NX_CHECK(writer->rotate().has_value());
    NX_CHECK(writer->current_segment_seq() == 1U);
    NX_CHECK(writer->close().has_value());
    NX_CHECK(
        !writer->append(nexigen::recorder::RecordType::ComPayload, *first_id, payload, 1U, 1U, 1U)
             .has_value());                  // closed
    NX_CHECK(!writer->rotate().has_value()); // closed
    NX_CHECK(writer->close().has_value());   // idempotent

    // Move assignment transfers ownership.
    auto first_writer = nexigen::recorder::SessionWriter::create(settings);
    auto second_writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(first_writer.has_value() && second_writer.has_value());
    if (first_writer.has_value() && second_writer.has_value()) {
        *first_writer = std::move(*second_writer);
        NX_CHECK(!first_writer->manifest().session_id.empty());
        static_cast<void>(first_writer->close());
    }

    // A directory that cannot be created maps to SystemError.
    nexigen::recorder::StorageSettings bad_root = settings;
    bad_root.session_id = "badroot";
    bad_root.session_root = "/proc/nexigen-no-such";
    const auto denied = nexigen::recorder::SessionWriter::create(bad_root);
    NX_CHECK(!denied.has_value());
    if (!denied.has_value()) {
        NX_CHECK(denied.error() == nexigen::core::ErrorCode::SystemError);
    }

    run_writer_video_paths(settings, schema, channel);
    run_writer_move_and_retention_paths(root, settings, schema, channel, payload);
}

void test_session_reader_error_paths() {
    using nexigen::recorder::RecordHeader;
    using nexigen::recorder::RecordType;
    using nexigen::recorder::SessionReader;
    using nexigen::recorder::SessionWriter;
    using nexigen::recorder::VerifyFailure;

    std::error_code error;
    const std::string root = temp_root() + "-reader-errors";
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.min_free_bytes = 0;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 4096;
    auto writer = SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Reader";
    schema.encoding = "jsonschema";
    schema.data = {1U, 2U, 3U};
    NX_CHECK(writer->declare_schema(schema).has_value());
    nexigen::recorder::ChannelDeclare channel{};
    channel.id = 1;
    channel.schema_id = 1;
    channel.topic = "test/topic";
    channel.message_encoding = "nexigen.pod";
    NX_CHECK(writer->declare_channel(channel).has_value());
    const std::vector<std::byte> payload(8, std::byte{0x11});
    NX_CHECK(writer->append(RecordType::ComPayload, 1U, payload, 10U, 0U, 1U).has_value());
    NX_CHECK(writer->append(RecordType::ComPayload, 1U, payload, 20U, 1U, 1U).has_value());
    NX_CHECK(writer->close().has_value());

    const std::string directory = root + "/sess";
    const auto segment = writer->manifest().segments.front();
    const std::string rec = directory + "/" + segment.rec_path;

    // Open failures: absent directory/manifest, malformed and rejected manifests.
    NX_CHECK(!SessionReader::open(root + "/absent").has_value());
    const std::string bad_dir = root + "/bad";
    std::filesystem::create_directories(bad_dir, error);
    {
        std::ofstream out(bad_dir + "/session.json");
        out << "{broken";
    }
    NX_CHECK(!SessionReader::open(bad_dir).has_value());
    {
        std::ofstream out(bad_dir + "/session.json");
        out << R"({"session_id":"x","version":1})";
    }
    NX_CHECK(!SessionReader::open(bad_dir).has_value());

    // Bare-segment open failures.
    NX_CHECK(!SessionReader::open_segment(root + "/missing.nxrec").has_value());
    const std::string empty_segment = root + "/empty_000000.nxrec";
    { std::ofstream out(empty_segment, std::ios::binary); }
    NX_CHECK(!SessionReader::open_segment(empty_segment).has_value());

    auto reader = SessionReader::open(directory);
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    NX_CHECK(!reader->recover_index(99U).has_value());

    std::uint64_t records = 0;
    std::uint64_t gaps = 0;
    VerifyFailure failure{};
    NX_CHECK(reader->verify(records, gaps, &failure).has_value());

    // Locate the first ComPayload payload for corruption.
    std::ifstream input(rec, std::ios::binary);
    std::streamoff payload_offset = -1;
    while (true) {
        const std::streamoff position = input.tellg();
        RecordHeader header{};
        if (!input.read(reinterpret_cast<char*>(&header), sizeof(header))) {
            break;
        }
        if (header.type == static_cast<std::uint16_t>(RecordType::ComPayload)) {
            payload_offset = position + static_cast<std::streamoff>(sizeof(RecordHeader));
            break;
        }
        input.seekg(static_cast<std::streamoff>(header.payload_size), std::ios::cur);
    }
    NX_CHECK(payload_offset > 0);

    std::vector<char> original;
    {
        std::ifstream in(rec, std::ios::binary);
        original.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const auto write_bytes = [&](const std::vector<char>& bytes) {
        std::ofstream out(rec, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    };

    // A corrupt payload CRC is diagnosed with its segment and offset.
    // @scenario recorder/raw-storage#Header and payload are validated
    auto corrupted = original;
    corrupted[static_cast<std::size_t>(payload_offset)] ^= 0x5A;
    write_bytes(corrupted);
    NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
    NX_CHECK(failure.segment_seq == segment.seq);
    NX_CHECK(failure.offset > 0U);
    write_bytes(original);
    NX_CHECK(reader->verify(records, gaps).has_value());

    auto corrupt_header = original;
    corrupt_header[static_cast<std::size_t>(payload_offset) - sizeof(RecordHeader) + 4U] ^= 0x5A;
    write_bytes(corrupt_header);
    NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
    NX_CHECK(failure.segment_seq == segment.seq);
    write_bytes(original);
    NX_CHECK(reader->verify(records, gaps).has_value());

    // A corrupt footer is diagnosed for the closed segment.
    auto bad_footer = original;
    bad_footer.back() = static_cast<char>(bad_footer.back() ^ 0xFF);
    write_bytes(bad_footer);
    NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
    NX_CHECK(failure.segment_seq == segment.seq);
    write_bytes(original);

    // A segment shorter than its footer cannot be verified.
    auto truncated_segment = original;
    truncated_segment.resize(sizeof(RecordHeader));
    write_bytes(truncated_segment);
    NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
    NX_CHECK(failure.segment_seq == segment.seq);
    write_bytes(original);

    // A missing segment file is diagnosed.
    std::filesystem::rename(rec, rec + ".gone", error);
    NX_CHECK(!error);
    NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
    NX_CHECK(failure.segment_seq == segment.seq);
    std::filesystem::rename(rec + ".gone", rec, error);
    NX_CHECK(!error);

    // Video reads reject an unknown segment, oversized reference, truncated
    // blob and CRC mismatch, and accept a verified frame.
    nexigen::recorder::VideoFrameRef reference{};
    reference.vid_segment_seq = 0U;
    reference.vid_offset = 0U;
    reference.vid_size = 4U;
    {
        std::ofstream vid(directory + "/" + segment.vid_path, std::ios::binary | std::ios::trunc);
        const std::array<char, 4> bytes{1, 2, 3, 4};
        vid.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    NX_CHECK(reader->read_video(reference).has_value());
    reference.vid_crc32c = 0xDEADBEEFU;
    const auto bad_crc = reader->read_video(reference);
    NX_CHECK(!bad_crc.has_value());
    if (!bad_crc.has_value()) {
        NX_CHECK(bad_crc.error() == nexigen::core::ErrorCode::SecurityError);
    }
    reference.vid_crc32c = 0U;
    reference.vid_size = 0xFFFFFFFFU;
    const auto oversized = reader->read_video(reference);
    NX_CHECK(!oversized.has_value());
    if (!oversized.has_value()) {
        NX_CHECK(oversized.error() == nexigen::core::ErrorCode::CorruptData);
    }
    reference.vid_size = 4U;
    reference.vid_segment_seq = 99U;
    const auto unknown = reader->read_video(reference);
    NX_CHECK(!unknown.has_value());
    if (!unknown.has_value()) {
        NX_CHECK(unknown.error() == nexigen::core::ErrorCode::NotFound);
    }

    // A standalone segment opens from its declarations and yields an inventory.
    reference.vid_segment_seq = 0U;
    const std::string standalone = root + "/standalone_000000.nxrec";
    std::filesystem::copy_file(rec, standalone, std::filesystem::copy_options::overwrite_existing,
                               error);
    NX_CHECK(!error);
    auto bare = SessionReader::open_segment(standalone);
    NX_CHECK(bare.has_value());
    if (bare.has_value()) {
        const auto bare_inventory = bare->datasets();
        NX_CHECK(bare_inventory.has_value() && !bare_inventory->empty());
    }
    const auto inventory = reader->datasets();
    NX_CHECK(inventory.has_value() && !inventory->empty());

    // Channel and event-range filters narrow the scan.
    std::uint64_t channel_hits = 0;
    std::uint64_t range_hits = 0;
    auto count_visitor = +[](void* context, const RecordHeader&, std::span<const std::byte>,
                             std::uint64_t) noexcept {
        ++*static_cast<std::uint64_t*>(context);
        return true;
    };
    NX_CHECK(reader->for_each(1U, true, 0U, 0U, false, count_visitor, &channel_hits).has_value());
    NX_CHECK(channel_hits >= 2U);
    channel_hits = 0;
    NX_CHECK(reader->for_each(9U, true, 0U, 0U, false, count_visitor, &channel_hits).has_value());
    NX_CHECK(channel_hits == 0U);
    NX_CHECK(reader
                 ->for_each(0U, false, 0U, std::numeric_limits<std::uint64_t>::max(), true,
                            count_visitor, &range_hits)
                 .has_value());
    NX_CHECK(range_hits >= 1U);
    range_hits = 0;
    NX_CHECK(reader->for_each(0U, false, 0U, 1U, true, count_visitor, &range_hits).has_value());
    NX_CHECK(range_hits == 0U);

    // A missing blob and a truncated blob are named errors.
    std::filesystem::remove(directory + "/" + segment.vid_path, error);
    const auto missing_blob = reader->read_video(reference);
    NX_CHECK(!missing_blob.has_value());
    if (!missing_blob.has_value()) {
        NX_CHECK(missing_blob.error() == nexigen::core::ErrorCode::NotFound);
    }
    {
        std::ofstream vid(directory + "/" + segment.vid_path, std::ios::binary | std::ios::trunc);
        const std::array<char, 2> bytes{1, 2};
        vid.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    const auto truncated_blob = reader->read_video(reference);
    NX_CHECK(!truncated_blob.has_value());
    if (!truncated_blob.has_value()) {
        NX_CHECK(truncated_blob.error() == nexigen::core::ErrorCode::SystemError);
    }

    std::filesystem::remove_all(root, error);
}
