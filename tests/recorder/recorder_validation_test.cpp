// nexigen::recorder — split test translation unit.
#include "recorder_test_support.hpp"

void test_time_base_resolver_edges() {
    using nexigen::recorder::TimeBasePayload;
    using nexigen::recorder::TimeBaseResolver;

    TimeBasePayload entry{};
    entry.generation = 7U;
    entry.time_base_epoch = 42U;
    entry.boot_token = 0xABCDU;
    entry.status = nexigen::chrono::TimeBaseStatus::Ready;
    entry.domain_count = 2U;
    entry.rows[0].domain_id = 7U;
    entry.rows[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    entry.rows[0].lock = nexigen::chrono::LockState::Locked;
    entry.rows[0].epoch = 5U;
    entry.rows[0].native_anchor = 1'000U;
    entry.rows[0].canonical_anchor_ns = 2'000;
    entry.rows[0].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[0].scale_rev_q32 = 1ULL << 32U;
    entry.rows[0].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    entry.rows[0].valid_from_native = 0U;
    entry.rows[0].valid_to_native = 10'000U;
    entry.rows[0].valid_from_canonical = 1'000U;
    entry.rows[0].valid_to_canonical = 11'000U;
    entry.rows[1].domain_id = nexigen::chrono::k_realtime_domain_id;
    entry.rows[1].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    entry.rows[1].lock = nexigen::chrono::LockState::Locked;
    entry.rows[1].epoch = 1U;
    entry.rows[1].native_anchor = 10'000U;
    entry.rows[1].canonical_anchor_ns = 2'000;
    entry.rows[1].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[1].scale_rev_q32 = 1ULL << 32U;
    entry.rows[1].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    entry.rows[1].valid_from_canonical = 1'000U;
    entry.rows[1].valid_to_canonical = 11'000U;

    TimeBaseResolver resolver{};
    NX_CHECK(resolver.add(entry));
    NX_CHECK(resolver.boot_token() == std::optional<std::uint64_t>{0xABCDU});
    NX_CHECK(resolver.time_base_epoch() == std::optional<std::uint64_t>{42U});

    NX_CHECK(resolver.canonical_from_native(nexigen::chrono::k_monotonic_raw_domain_id, 0U, 123U) ==
             std::optional<std::int64_t>{123});
    NX_CHECK(!resolver.canonical_from_native(7U, 6U, 1'500U).has_value());  // epoch mismatch
    NX_CHECK(!resolver.canonical_from_native(7U, 5U, 20'000U).has_value()); // outside validity
    NX_CHECK(!resolver.canonical_from_native(99U, 0U, 1U).has_value());     // unknown domain

    NX_CHECK(!resolver.native_from_canonical(7U, 5U, -1).has_value());
    NX_CHECK(!resolver.native_from_canonical(nexigen::chrono::k_monotonic_raw_domain_id, 0U, -1)
                  .has_value());
    NX_CHECK(!resolver.native_from_canonical(7U, 6U, 2'000).has_value());
    NX_CHECK(!resolver.native_from_canonical(7U, 5U, 50'000).has_value());
    NX_CHECK(resolver.native_from_canonical(7U, 5U, 2'500) == std::optional<std::uint64_t>{1'500U});

    NX_CHECK(resolver.convert(7U, 5U, 1'500U, nexigen::chrono::k_monotonic_raw_domain_id) ==
             std::optional<std::uint64_t>{2'500U});
    NX_CHECK(resolver.convert(7U, 5U, 1'500U, 7U) == std::optional<std::uint64_t>{1'500U});
    NX_CHECK(!resolver.convert(7U, 6U, 1'500U, nexigen::chrono::k_realtime_domain_id).has_value());

    NX_CHECK(resolver.utc_from_canonical(2'500U) == std::optional<std::int64_t>{10'500});
    NX_CHECK(!resolver.utc_from_canonical(50'000U).has_value());

    // A snapshot with a different boot token cannot anchor a native instant.
    nexigen::chrono::TimeSnapshot snapshot{};
    snapshot.generation = 7U;
    snapshot.boot_token = 0xFFFFU;
    snapshot.monotonic_raw_ns = 5'000U;
    snapshot.domain_count = 1U;
    snapshot.domains[0].domain_id = 7U;
    snapshot.domains[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    snapshot.domains[0].lock = nexigen::chrono::LockState::Locked;
    snapshot.domains[0].epoch = 5U;
    snapshot.domains[0].value = 4'000U;
    resolver.add_snapshot(snapshot);
    NX_CHECK(!resolver.canonical_from_native(7U, 5U, 20'000U).has_value());

    // Range guards and missing rows on the reverse paths.
    NX_CHECK(!resolver.utc_from_canonical(std::numeric_limits<std::uint64_t>::max()).has_value());
    NX_CHECK(!resolver.tai_from_canonical(std::numeric_limits<std::uint64_t>::max()).has_value());
    NX_CHECK(!resolver.tai_from_canonical(2'500U).has_value()); // no Tai row recorded

    // A matching-boot snapshot whose row does not cover the snapshot instant
    // stays unresolved instead of anchoring an unrelated row.
    TimeBaseResolver uncovered{};
    NX_CHECK(uncovered.add(entry));
    nexigen::chrono::TimeSnapshot outside{};
    outside.generation = 7U;
    outside.boot_token = entry.boot_token;
    outside.monotonic_raw_ns = 50'000U;
    outside.domain_count = 1U;
    outside.domains[0].domain_id = 7U;
    outside.domains[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    outside.domains[0].lock = nexigen::chrono::LockState::Locked;
    outside.domains[0].epoch = 5U;
    outside.domains[0].value = 4'000U;
    uncovered.add_snapshot(outside);
    NX_CHECK(!uncovered.canonical_from_native(7U, 5U, 20'000U).has_value());

    // A matching snapshot whose domain value belongs to another epoch is not
    // used as an anchor.
    TimeBaseResolver epoch_mismatch{};
    NX_CHECK(epoch_mismatch.add(entry));
    nexigen::chrono::TimeSnapshot wrong_epoch = outside;
    wrong_epoch.boot_token = entry.boot_token;
    wrong_epoch.monotonic_raw_ns = 5'000U;
    wrong_epoch.domains[0].epoch = 99U;
    epoch_mismatch.add_snapshot(wrong_epoch);
    NX_CHECK(!epoch_mismatch.canonical_from_native(7U, 5U, 20'000U).has_value());

    // A gap entry never anchors a map.
    TimeBasePayload gap_entry = entry;
    gap_entry.generation = 8U;
    gap_entry.gap = 1U;
    gap_entry.domain_count = 0U;
    TimeBaseResolver with_gap{};
    NX_CHECK(with_gap.add(gap_entry));
    NX_CHECK(!with_gap.canonical_from_native(7U, 5U, 1'500U).has_value());

    TimeBaseResolver empty{};
    NX_CHECK(!empty.boot_token().has_value());
    NX_CHECK(!empty.time_base_epoch().has_value());
}

void test_declaration_validation_errors() {
    using namespace nexigen::recorder;

    StorageSettings settings{};
    NX_CHECK(settings.validate().has_value());
    settings.format =
        std::bit_cast<RecorderFormat>(static_cast<std::underlying_type_t<RecorderFormat>>(200));
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    settings.session_root = "relative";
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    settings.session_id = ".";
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    settings.session_id = "bad id";
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    // @scenario recorder/raw-storage#Traversal is rejected
    settings.session_id = "../evil";
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    settings.session_layout = "/absolute";
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    settings.session_layout = "{bogus}";
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    settings.session_layout = "{session_id";
    NX_CHECK(!settings.validate().has_value());
    settings = StorageSettings{};
    settings.write_buffer_bytes = 0;
    NX_CHECK(!settings.validate().has_value());

    SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Valid";
    schema.encoding = "jsonschema";
    schema.data = {1U, 2U, 3U};
    NX_CHECK(schema.validate().has_value());
    SchemaDeclare bad_schema = schema;
    bad_schema.id = 0;
    NX_CHECK(!bad_schema.validate().has_value());
    bad_schema = schema;
    bad_schema.encoding = "bogus";
    NX_CHECK(!bad_schema.validate().has_value());
    bad_schema = schema;
    bad_schema.data.assign(kMaxSchemaBytes + 1U, 0U);
    NX_CHECK(!bad_schema.validate().has_value());
    bad_schema = schema;
    bad_schema.name.clear();
    NX_CHECK(!bad_schema.validate().has_value());

    ChannelDeclare channel{};
    channel.id = 1;
    channel.schema_id = 1;
    channel.topic = "test/topic";
    channel.message_encoding = "raw";
    NX_CHECK(channel.validate().has_value());
    ChannelDeclare bad_channel = channel;
    bad_channel.id = 0;
    NX_CHECK(!bad_channel.validate().has_value());
    bad_channel = channel;
    bad_channel.topic.clear();
    NX_CHECK(!bad_channel.validate().has_value());
    bad_channel = channel;
    bad_channel.message_encoding.clear();
    NX_CHECK(!bad_channel.validate().has_value());
    bad_channel = channel;
    bad_channel.native_domain.clear();
    NX_CHECK(!bad_channel.validate().has_value());
    bad_channel = channel;
    bad_channel.native_domain = "quantum";
    NX_CHECK(!bad_channel.validate().has_value());

    SessionManifest manifest{};
    manifest.session_id = "sess";
    manifest.settings.session_root = "/tmp";
    manifest.settings.session_id = "sess";
    NX_CHECK(manifest.validate().has_value());
    manifest.version = 1U;
    NX_CHECK(!manifest.validate().has_value());

    manifest = SessionManifest{};
    manifest.session_id = "sess";
    manifest.settings.session_root = "/tmp";
    manifest.settings.session_id = "sess";
    manifest.schemas.assign(65U, schema);
    NX_CHECK(!manifest.validate().has_value()); // too many schemas
    manifest.schemas = {schema, schema};
    NX_CHECK(!manifest.validate().has_value()); // duplicate schema ids
    manifest.schemas = {SchemaDeclare{}};
    NX_CHECK(!manifest.validate().has_value()); // invalid schema entry
    manifest.schemas = {schema};
    manifest.schemas = {schema};
    manifest.channels = {channel};
    // @scenario recorder/raw-storage#Unknown schema is explicit
    manifest.channels[0].schema_id = 9U;
    NX_CHECK(!manifest.validate().has_value()); // missing schema
    manifest.channels[0].schema_id = 1U;
    manifest.channels.push_back(manifest.channels[0]);
    NX_CHECK(!manifest.validate().has_value()); // duplicate channel ids
    manifest.channels = std::vector<ChannelDeclare>(65U, channel);
    NX_CHECK(!manifest.validate().has_value()); // too many channels
    manifest.channels = {ChannelDeclare{}};
    NX_CHECK(!manifest.validate().has_value()); // invalid channel entry

    manifest = SessionManifest{};
    manifest.session_id = "sess";
    manifest.settings.session_root = "/tmp";
    manifest.settings.session_id = "sess";
    SegmentInfo segment{};
    segment.seq = 0U;
    segment.rec_path = "a.nxrec";
    segment.idx_path = "a.nxidx";
    segment.vid_path = "a.nxvid";
    manifest.segments = {segment, segment};
    NX_CHECK(!manifest.validate().has_value()); // duplicate segment seq
    manifest.segments = {segment};
    manifest.segments[0].rec_path.clear();
    NX_CHECK(!manifest.validate().has_value());
    manifest.segments = {segment};
    manifest.segments[0].rec_path = "a.nxrec";
    manifest.settings.session_root = "relative";
    NX_CHECK(!manifest.validate().has_value());
}

void test_payload_decoder_edges() {
    using nexigen::recorder::DatasetField;

    auto field = [](const char* name, const char* type, std::uint32_t offset, std::uint32_t size,
                    std::uint32_t count, std::uint32_t stride) {
        DatasetField out{};
        out.name = name;
        out.type = type;
        out.offset = offset;
        out.element_size = size;
        out.count = count;
        out.stride = stride;
        return out;
    };

    // A positive 64-bit value takes the no-sign-extension branch.
    std::array<std::byte, 8> positive{};
    positive[0] = std::byte{0x04};
    const auto positive_view = nexigen::recorder::decode_payload(
        "jsonschema", {}, std::vector<DatasetField>{field("p64", "i64", 0U, 8U, 1U, 8U)}, positive);
    NX_CHECK(positive_view.has_value());
    if (positive_view.has_value()) {
        const auto document = nlohmann::json::parse(positive_view->text, nullptr, false);
        NX_CHECK(document["p64"] == 4);
    }

    // An array element outside the payload and an empty field name are corrupt.
    std::array<std::byte, 8> small{};
    const auto array_overrun = nexigen::recorder::decode_payload(
        "jsonschema", {}, std::vector<DatasetField>{field("arr", "u32", 6U, 4U, 2U, 4U)}, small);
    NX_CHECK(!array_overrun.has_value());
    if (!array_overrun.has_value()) {
        NX_CHECK(array_overrun.error() == nexigen::core::ErrorCode::CorruptData);
    }
    const auto empty_name = nexigen::recorder::decode_payload(
        "jsonschema", {}, std::vector<DatasetField>{field("", "u8", 0U, 1U, 1U, 1U)}, small);
    NX_CHECK(!empty_name.has_value());
    if (!empty_name.has_value()) {
        NX_CHECK(empty_name.error() == nexigen::core::ErrorCode::CorruptData);
    }

    // Malformed FileDescriptorSet variants are rejected by the validator.
    const std::array<std::byte, 2> payload{std::byte{0x08}, std::byte{0x01}};
    const std::array<std::vector<std::uint8_t>, 6> bad_descriptors{{
        {0x0BU},             // unknown wire type 3
        {0x0CU},             // unknown wire type 4
        {0x08U},             // varint without a value
        {0x09U, 1U, 2U, 3U}, // fixed64 truncated
        {0x0DU, 1U, 2U},     // fixed32 truncated
        {0x0AU, 0x05U, 'a'}, // length-delimited truncated
    }};
    for (const auto& descriptor : bad_descriptors) {
        const auto view = nexigen::recorder::decode_payload("protobuf", descriptor, {}, payload);
        NX_CHECK(!view.has_value());
        if (!view.has_value()) {
            NX_CHECK(view.error() == nexigen::core::ErrorCode::CorruptData);
        }
    }
    // Structurally valid descriptors covering varint, fixed64 and fixed32
    // wire types.
    const std::array<std::vector<std::uint8_t>, 3> wire_descriptors{{
        {0x08U, 0x01U},
        {0x09U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U},
        {0x0DU, 1U, 2U, 3U, 4U},
    }};
    for (const auto& descriptor : wire_descriptors) {
        static_cast<void>(nexigen::recorder::decode_payload("protobuf", descriptor, {}, payload));
    }

    // Inner FileDescriptorProto wire types after the required name field.
    const std::array<std::vector<std::uint8_t>, 3> inner_wire_descriptors{{
        {0x0AU, 0x07U, 0x0AU, 0x03U, 'a', 'b', 'c', 0x10U, 0x01U}, // varint field
        {0x0AU, 0x0EU, 0x0AU, 0x03U, 'a', 'b', 'c', 0x11U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U},
        {0x0AU, 0x0AU, 0x0AU, 0x03U, 'a', 'b', 'c', 0x15U, 1U, 2U, 3U, 4U},
    }};
    for (const auto& descriptor : inner_wire_descriptors) {
        NX_CHECK(
            nexigen::recorder::decode_payload("protobuf", descriptor, {}, payload).has_value());
    }
    const std::array<std::vector<std::uint8_t>, 5> bad_inner_descriptors{{
        {0x0AU, 0x06U, 0x0AU, 0x03U, 'a', 'b', 'c', 0x1BU},             // unknown wire
        {0x0AU, 0x09U, 0x0AU, 0x03U, 'a', 'b', 'c', 0x11U, 1U, 2U, 3U}, // fixed64 cut
        {0x0AU, 0x08U, 0x0AU, 0x03U, 'a', 'b', 'c', 0x15U, 1U, 2U},     // fixed32 cut
        {0x0AU, 0x07U, 0x0AU, 0x03U, 'a', 'b', 'c', 0x10U, 0x80U},      // varint cut
        {0x0AU, 0x03U, 0x0AU, 0x05U, 'a'},                              // length overrun
    }};
    for (const auto& descriptor : bad_inner_descriptors) {
        NX_CHECK(
            !nexigen::recorder::decode_payload("protobuf", descriptor, {}, payload).has_value());
    }

    // FlatBuffers reflection schema boundaries: bad root, vtable and sizes.
    const auto flatbuffer_view = [&](std::initializer_list<std::uint8_t> bytes) {
        const std::vector<std::uint8_t> descriptor(bytes);
        return nexigen::recorder::decode_payload("flatbuffer", descriptor, {}, payload);
    };
    NX_CHECK(!flatbuffer_view({0, 0, 0, 0, 0, 0, 0, 0}).has_value());    // root < 4
    NX_CHECK(!flatbuffer_view({0x10, 0, 0, 0, 0, 0, 0, 0}).has_value()); // root past end
    // soffset at root=8 points the vtable past the buffer.
    NX_CHECK(!flatbuffer_view({0x08, 0, 0, 0, 0, 0, 0, 0, 0x9C, 0xFF, 0xFF, 0xFF}).has_value());
    // root=8, soffset=4 -> vtable at 4; vary the vtable/object sizes.
    NX_CHECK(!flatbuffer_view({0x08, 0, 0, 0, 0x02, 0, 0, 0, 0x04, 0, 0, 0, 0, 0, 0, 0})
                  .has_value()); // vtable_bytes < 4
    NX_CHECK(!flatbuffer_view({0x08, 0, 0, 0, 0x05, 0, 0x06, 0, 0x04, 0, 0, 0, 0, 0, 0, 0})
                  .has_value()); // odd vtable_bytes
    NX_CHECK(!flatbuffer_view({0x08, 0, 0, 0, 0x20, 0, 0x06, 0, 0x04, 0, 0, 0, 0, 0, 0, 0})
                  .has_value()); // vtable past end
    NX_CHECK(!flatbuffer_view({0x08, 0, 0, 0, 0x06, 0, 0x02, 0, 0x04, 0, 0, 0, 0, 0, 0, 0})
                  .has_value()); // object_bytes < 4
    NX_CHECK(
        flatbuffer_view({0x08, 0, 0, 0, 0x06, 0, 0x06, 0, 0x04, 0, 0, 0, 0, 0, 0, 0}).has_value());

    const std::array<std::uint8_t, 2> short_flatbuffer{0x00U, 0xFFU};
    const auto flat =
        nexigen::recorder::decode_payload("flatbuffer", short_flatbuffer, {}, payload);
    NX_CHECK(!flat.has_value());
    if (!flat.has_value()) {
        NX_CHECK(flat.error() == nexigen::core::ErrorCode::CorruptData);
    }
}

void test_settings_and_payload_hostile_json() {
    nexigen::recorder::StorageSettings settings{};
    const auto base = settings;
    nexigen::recorder::from_json(nlohmann::json(42), settings);
    NX_CHECK(settings.session_root == base.session_root);
    nexigen::recorder::from_json(nlohmann::json{{"format", 5},
                                                {"session_root", 7},
                                                {"session_id", true},
                                                {"session_layout", 1},
                                                {"time_domain", "bogus"},
                                                {"max_segment_bytes", "x"},
                                                {"boot_token", 5},
                                                {"boot_uuid", false},
                                                {"time_base_epoch", "y"}},
                                 settings);
    NX_CHECK(settings.session_root == base.session_root);
    NX_CHECK(settings.format == base.format);

    nexigen::recorder::TimeBasePayload payload{};
    nexigen::recorder::from_json(nlohmann::json(42), payload);
    NX_CHECK(payload.generation == 0U);
    nlohmann::json rows = nlohmann::json::array();
    for (int i = 0; i < 40; ++i) {
        rows.push_back(nlohmann::json{{"domain_id", i}});
    }
    nexigen::recorder::from_json(nlohmann::json{{"rows", rows}, {"domain_count", 40U}}, payload);
    NX_CHECK(payload.domain_count <= 32U);
    nexigen::recorder::from_json(nlohmann::json{{"rows", 5}}, payload);
    nexigen::recorder::DatasetInfo hostile_dataset{};
    nexigen::recorder::from_json(nlohmann::json{{"fields", 5}, {"segments", "x"}}, hostile_dataset);
    NX_CHECK(hostile_dataset.fields.empty() && hostile_dataset.segments.empty());
}

void test_open_segment_declaration_errors() {
    using nexigen::recorder::RecordHeader;
    using nexigen::recorder::SessionReader;
    using nexigen::recorder::SessionWriter;

    std::error_code error;
    const std::string root = temp_root() + "-decl";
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
    schema.name = "test.Decl";
    schema.encoding = "jsonschema";
    schema.data = {1U, 2U, 3U};
    NX_CHECK(writer->declare_schema(schema).has_value());
    NX_CHECK(writer->close().has_value());
    const std::string rec = root + "/sess/" + writer->manifest().segments.front().rec_path;

    std::vector<char> original;
    {
        std::ifstream in(rec, std::ios::binary);
        original.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    NX_CHECK(original.size() > sizeof(RecordHeader));

    const auto write_case = [&](const std::string& name, const std::vector<char>& bytes) {
        const std::string path = root + "/" + name + "_000000.nxrec";
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        return path;
    };
    // Corrupt declaration payload CRC.
    auto bad_crc = original;
    bad_crc[sizeof(RecordHeader)] = static_cast<char>(bad_crc[sizeof(RecordHeader)] ^ 0x5A);
    const auto bad_crc_path = write_case("badcrc", bad_crc);
    const auto bad_crc_open = SessionReader::open_segment(bad_crc_path);
    NX_CHECK(!bad_crc_open.has_value());
    if (!bad_crc_open.has_value()) {
        NX_CHECK(bad_crc_open.error() == nexigen::core::ErrorCode::SecurityError);
    }

    // A valid header and CRC over an invalid declaration document.
    {
        RecordHeader header{};
        header.type = static_cast<std::uint16_t>(nexigen::recorder::RecordType::SchemaDeclare);
        header.payload_size = 1U;
        std::vector<char> bytes(sizeof(RecordHeader) + 1U, '{');
        header.payload_crc32c = nexigen::core::integrity::crc32c(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(bytes.data()) + sizeof(RecordHeader), 1U));
        header.header_crc32c = nexigen::core::integrity::crc32c(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(&header), offsetof(RecordHeader, header_crc32c)));
        std::memcpy(bytes.data(), &header, sizeof(header));
        const auto bad_json_path = write_case("badjson", bytes);
        const auto bad_json_open = SessionReader::open_segment(bad_json_path);
        NX_CHECK(!bad_json_open.has_value());
        if (!bad_json_open.has_value()) {
            NX_CHECK(bad_json_open.error() == nexigen::core::ErrorCode::CorruptData);
        }
    }

    // A declaration larger than the reader cap.
    auto oversized = original;
    {
        RecordHeader header{};
        std::memcpy(&header, oversized.data(), sizeof(header));
        header.payload_size = 64U * 1024U * 1024U + 1U;
        header.header_crc32c = nexigen::core::integrity::crc32c(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(&header), offsetof(RecordHeader, header_crc32c)));
        std::memcpy(oversized.data(), &header, sizeof(header));
    }
    const auto oversized_path = write_case("oversized", oversized);
    const auto oversized_open = SessionReader::open_segment(oversized_path);
    NX_CHECK(!oversized_open.has_value());
    if (!oversized_open.has_value()) {
        NX_CHECK(oversized_open.error() == nexigen::core::ErrorCode::CorruptData);
    }

    // Truncated declaration payload.
    auto truncated = original;
    truncated.resize(sizeof(RecordHeader) + 2U);
    const auto truncated_path = write_case("truncated", truncated);
    const auto truncated_open = SessionReader::open_segment(truncated_path);
    NX_CHECK(!truncated_open.has_value());
    if (!truncated_open.has_value()) {
        NX_CHECK(truncated_open.error() == nexigen::core::ErrorCode::CorruptData);
    }

    std::filesystem::remove_all(root, error);
}

void test_reader_video_and_manifest_errors() {
    using nexigen::recorder::SessionReader;
    using nexigen::recorder::SessionWriter;

    std::error_code error;
    const std::string root = temp_root() + "-video-errors";
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.min_free_bytes = 0;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 4096;
    settings.video_frame_buffer_bytes = 4096;
    settings.video_crc = nexigen::recorder::VideoCrcMode::PerFrame;
    auto writer = SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1U;
    schema.name = "test.Video";
    schema.encoding = "jsonschema";
    schema.data = {1U, 2U, 3U};
    NX_CHECK(writer->declare_schema(schema).has_value());
    nexigen::recorder::ChannelDeclare channel{};
    channel.id = 1U;
    channel.schema_id = 1U;
    channel.topic = "test/video";
    channel.kind = nexigen::recorder::DatasetKind::Video;
    channel.message_encoding = "raw";
    NX_CHECK(writer->declare_channel(channel).has_value());

    nexigen::recorder::VideoStreamConfig stream{};
    stream.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H264);
    stream.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    stream.width = 16U;
    stream.height = 16U;
    stream.timebase_num = 1U;
    stream.timebase_den = 30U;
    const std::array<std::byte, 4> frame{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    nexigen::recorder::VideoFrameRef first{};
    first.capture_mono_ns = 1U;
    first.source_sequence = 0U;
    NX_CHECK(writer->append_video(1U, stream, first, frame).has_value());
    nexigen::recorder::VideoFrameRef second = first;
    second.capture_mono_ns = 2U;
    second.source_sequence = 5U; // a gap marker is emitted between the frames
    NX_CHECK(writer->append_video(1U, stream, second, frame).has_value());
    NX_CHECK(writer->close().has_value());

    const std::string directory = root + "/sess";
    const auto segment = writer->manifest().segments.front();
    const std::string rec = directory + "/" + segment.rec_path;
    const std::string vid = directory + "/" + segment.vid_path;

    auto reader = SessionReader::open(directory);
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    const auto inventory = reader->datasets();
    NX_CHECK(inventory.has_value() && !inventory->empty());

    // Rebuilding the index scans the video reference payloads.
    std::filesystem::remove(directory + "/" + segment.idx_path, error);
    const auto rebuilt = reader->recover_index(segment.seq);
    NX_CHECK(rebuilt.has_value());

    std::uint64_t records = 0;
    std::uint64_t gaps = 0;
    nexigen::recorder::VerifyFailure failure{};
    NX_CHECK(reader->verify(records, gaps, &failure).has_value());

    // A corrupted frame blob makes verification report a security failure.
    {
        std::fstream vid_stream(vid, std::ios::binary | std::ios::in | std::ios::out);
        vid_stream.seekp(0, std::ios::beg);
        vid_stream.put(static_cast<char>(0x7F));
    }
    // @scenario recorder/video-storage#CRC on is verified
    NX_CHECK(!reader->verify(records, gaps, &failure).has_value());
    if (!reader->verify(records, gaps, &failure).has_value()) {
        NX_CHECK(reader->verify(records, gaps, &failure).error() ==
                 nexigen::core::ErrorCode::SecurityError);
    }
    {
        std::ofstream vid_out(vid, std::ios::binary | std::ios::trunc);
        vid_out.write(reinterpret_cast<const char*>(frame.data()),
                      static_cast<std::streamsize>(frame.size()));
    }

    // A manifest whose record count disagrees with the stream is corrupt.
    const std::string manifest_path = directory + "/session.json";
    nlohmann::json document;
    {
        std::ifstream in(manifest_path);
        document = nlohmann::json::parse(in, nullptr, false);
    }
    NX_CHECK(document.is_object());
    if (document.is_object() && document.contains("segments") && document["segments"].is_array() &&
        !document["segments"].empty()) {
        document["segments"][0]["records"] =
            document["segments"][0]["records"].get<std::uint64_t>() + 1U;
        std::ofstream out(manifest_path, std::ios::trunc);
        out << document.dump();
    }
    auto mismatch = SessionReader::open(directory);
    NX_CHECK(mismatch.has_value());
    if (mismatch.has_value()) {
        NX_CHECK(!mismatch->verify(records, gaps, &failure).has_value());
    }
    std::filesystem::remove_all(root, error);
}
