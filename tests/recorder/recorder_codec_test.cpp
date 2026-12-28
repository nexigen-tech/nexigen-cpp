// nexigen::recorder — split test translation unit.
#include "recorder_test_support.hpp"

// @scenario wire/schema-layout#Recorder built-in schemas still build and match
void test_builtin_frame_descriptors() {
    using namespace nexigen;
    // @scenario recorder/raw-storage#Layout drift fails the build
    static_assert(sizeof(logging::LogFrame) == 256U);
    static_assert(offsetof(logging::LogFrame, payload) == 45U);
    static_assert(sizeof(contracts::MetricLabels) == 1153U);
    static_assert(sizeof(metrics::MetricIdentity) == 1409U);
    static_assert(sizeof(metrics::MetricFrame) == 5664U);
    static_assert(offsetof(metrics::MetricFrame, record) == 32U);
    static_assert(offsetof(metrics::MetricRecord, kind) == 1409U);
    static_assert(offsetof(metrics::MetricRecord, validity) == 1413U);
    static_assert(offsetof(metrics::MetricRecord, gap_start_ns) == 1416U);
    static_assert(offsetof(metrics::MetricRecord, scalar) == 1440U);
    static_assert(sizeof(metrics::MetricRecord) == 5632U);
    static_assert(sizeof(tracing::SpanFrame) == 384U);
    static_assert(offsetof(tracing::SpanFrame, name) == 72U);

    const auto schemas = recorder::builtin_schemas();
    // @scenario recorder/raw-storage#Descriptor remains self-contained
    for (const auto& schema : schemas) {
        NX_CHECK(!schema.data.empty());
        const std::string descriptor_text(schema.data.begin(), schema.data.end());
        NX_CHECK(descriptor_text.find("\"fields\"") != std::string::npos);
        NX_CHECK(descriptor_text.find("http") == std::string::npos);
        NX_CHECK(schema.data_crc32c == nexigen::core::integrity::crc32c(schema.data));
    }
    auto find = [&schemas](std::string_view name) -> const recorder::SchemaDeclare* {
        for (const auto& schema : schemas) {
            if (schema.name == name) {
                return &schema;
            }
        }
        return nullptr;
    };
    auto fields_of = [](const recorder::SchemaDeclare& schema) {
        return nlohmann::json::parse(schema.data.begin(), schema.data.end()).at("fields");
    };
    auto has_field = [](const nlohmann::json& fields, std::string_view name, std::size_t offset,
                        std::size_t count) {
        for (const auto& field : fields) {
            if (field.at("name") == name) {
                return field.at("offset").get<std::size_t>() == offset &&
                       field.at("count").get<std::size_t>() == count;
            }
        }
        return false;
    };

    // @scenario recorder/raw-storage#Log and span descriptors match their frames
    const recorder::SchemaDeclare* log = find("nexigen.log.LogFrame");
    NX_CHECK(log != nullptr);
    const auto log_fields = fields_of(*log);
    NX_CHECK(has_field(log_fields, "app_id", 8U, 16U));
    NX_CHECK(has_field(log_fields, "payload", 45U, 211U));

    // @scenario recorder/raw-storage#Metrics descriptor is complete
    // @scenario recorder/raw-storage#Metric descriptor covers the new fields
    const recorder::SchemaDeclare* metric = find("nexigen.metrics.MetricFrame");
    NX_CHECK(metric != nullptr);
    NX_CHECK(metric != nullptr && metric->version == 2U);
    const auto metric_fields = fields_of(*metric);
    NX_CHECK(has_field(metric_fields, "app_id", 0U, 16U));
    NX_CHECK(has_field(metric_fields, "pid", 16U, 1U));
    NX_CHECK(has_field(metric_fields, "timestamp_ns", 24U, 1U));
    NX_CHECK(has_field(metric_fields, "meter_name", 32U, 64U));
    NX_CHECK(has_field(metric_fields, "labels_count", 288U, 1U));
    NX_CHECK(has_field(metric_fields, "labels_keys", 289U, 128U));
    NX_CHECK(has_field(metric_fields, "labels_values", 417U, 1024U));
    NX_CHECK(has_field(metric_fields, "kind", 1441U, 1U));
    NX_CHECK(has_field(metric_fields, "validity", 1445U, 1U));
    NX_CHECK(has_field(metric_fields, "gap_reason", 1446U, 1U));
    NX_CHECK(has_field(metric_fields, "gap_start_ns", 1448U, 1U));
    NX_CHECK(has_field(metric_fields, "gap_end_ns", 1456U, 1U));
    NX_CHECK(has_field(metric_fields, "lost_count", 1464U, 1U));
    NX_CHECK(has_field(metric_fields, "scalar_counter", 1472U, 1U));
    NX_CHECK(has_field(metric_fields, "statistics_mean", 1496U, 1U));
    NX_CHECK(has_field(metric_fields, "statistics_last_value", 1528U, 1U));
    NX_CHECK(has_field(metric_fields, "histogram_buckets_count", 3616U, 256U));
    NX_CHECK(has_field(metric_fields, "state_value", 1472U, 64U));

    const recorder::SchemaDeclare* span = find("nexigen.tracing.SpanFrame");
    NX_CHECK(span != nullptr);
    const auto span_fields = fields_of(*span);
    NX_CHECK(has_field(span_fields, "name", 72U, 48U));
    NX_CHECK(has_field(span_fields, "app_id", 312U, 16U));
}

void test_builtins_and_config() {
    const auto schemas = nexigen::recorder::builtin_schemas();
    NX_CHECK(schemas.size() == 9);
    bool log_found = false;
    bool time_base_found = false;
    bool time_snapshot_found = false;
    for (const auto& schema : schemas) {
        if (schema.name == "nexigen.log.LogFrame") {
            log_found = true;
            NX_CHECK(!schema.data.empty());
            NX_CHECK(schema.data_crc32c != 0U);
        }
        if (schema.name == "nexigen.recorder.TimeBase") {
            time_base_found = true;
            NX_CHECK(!schema.data.empty());
            NX_CHECK(schema.data_crc32c == nexigen::core::integrity::crc32c(schema.data));
        }
        // @scenario recorder/raw-storage#Snapshot schema is self-contained
        if (schema.name == "nexigen.recorder.TimeSnapshot") {
            time_snapshot_found = true;
            NX_CHECK(!schema.data.empty());
            const std::string snapshot_schema(schema.data.begin(), schema.data.end());
            NX_CHECK(snapshot_schema.find("generation") != std::string::npos);
            NX_CHECK(schema.data_crc32c == nexigen::core::integrity::crc32c(schema.data));
        }
    }
    NX_CHECK(log_found);
    NX_CHECK(time_base_found);
    NX_CHECK(time_snapshot_found);

    const std::string root = temp_root() + "-config";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    const std::string schema_path = root + "/schema.json";
    {
        std::ofstream output(schema_path);
        output << R"({"type":"object","fields":[]})";
    }
    const std::string digest = nexigen::core::integrity::sha256_file(schema_path).value_or("");
    NX_CHECK(!digest.empty());
    const std::string config_path = root + "/recorder.json";
    {
        std::ofstream output(config_path);
        output << R"({"storage":{"session_root":")" << root
               << R"(","session_id":"cfg","format":"Raw","time_domain":"MonotonicRaw",)"
               << R"("max_segment_bytes":1048576,"max_segment_duration_ns":1000000000,)"
               << R"("index_stride_bytes":65536,"index_interval_ns":1000000,)"
               << R"("write_buffer_bytes":65536,"index_buffer_bytes":4096,)"
               << R"("video_frame_buffer_bytes":65536,"max_record_bytes":4096},)"
               << R"("schemas":[{"id":1,"name":"test","version":1,"encoding":"jsonschema",)"
               << R"("path":")" << schema_path << R"(","sha256":")" << digest << R"("}],)"
               << R"("channels":[{"id":1,"schema_id":1,"topic":"test/log",)"
               << R"("kind":"Telemetry","message_encoding":"nexigen.pod"}]})";
    }
    const auto config = nexigen::recorder::load_recorder_config(config_path);
    NX_CHECK(config.has_value());
    if (config.has_value()) {
        NX_CHECK(config->schemas.size() == 1);
        NX_CHECK(config->channels.size() == 1);
        NX_CHECK(config->schemas[0].data.size() > 0);
    }
    std::filesystem::remove_all(root, error);
}

void test_torn_every_byte() {
    const std::string root = temp_root() + "-torn";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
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
    schema.name = "test.Torn";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    nexigen::recorder::ChannelDeclare channel{};
    channel.id = 1;
    channel.schema_id = 1;
    channel.topic = "test/torn";
    channel.kind = nexigen::recorder::DatasetKind::Telemetry;
    channel.message_encoding = "nexigen.pod";
    NX_CHECK(writer->declare_channel(channel).has_value());
    std::vector<std::byte> payload(64);
    for (std::uint64_t i = 0; i < 3; ++i) {
        NX_CHECK(writer->append(nexigen::recorder::RecordType::LogFrame, 1, payload, i, i, 1)
                     .has_value());
    }
    NX_CHECK(writer->close().has_value());
    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    const std::string path = reader->rec_path(0);
    std::ifstream input(path, std::ios::binary);
    const std::vector<char> original((std::istreambuf_iterator<char>(input)),
                                     std::istreambuf_iterator<char>());
    bool ok = true;
    bool saw_partial_prefix = false;
    // @scenario recorder/raw-storage#Torn record is rejected
    for (std::size_t length = 0; length <= original.size(); ++length) {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(original.data(), static_cast<std::streamsize>(length));
        output.close();
        std::uint64_t visited = 0;
        const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& /*header*/,
                                std::span<const std::byte> /*payload*/, std::uint64_t /*offset*/) {
            ++static_cast<std::uint64_t*>(context)[0];
            return true;
        };
        const auto status = reader->for_each(1, true, 0, 0, false, visitor, &visited);
        if (!status.has_value() || visited > 3U) {
            ok = false;
            break;
        }
        if (visited == 2U) {
            saw_partial_prefix = true;
        }
    }
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(original.data(), static_cast<std::streamsize>(original.size()));
    }
    NX_CHECK(ok);
    // @scenario recorder/raw-storage#Truncated tail yields a prefix
    NX_CHECK(saw_partial_prefix);

    bool hostile_ok = false;
    for (std::size_t i = 0; i + sizeof(nexigen::recorder::RecordHeader) <= original.size(); ++i) {
        if (static_cast<std::uint8_t>(original[i]) == 0x31U &&
            static_cast<std::uint8_t>(original[i + 1]) == 0x44U &&
            static_cast<std::uint8_t>(original[i + 2]) == 0x43U &&
            static_cast<std::uint8_t>(original[i + 3]) == 0x52U) {
            std::vector<char> mutated = original;
            nexigen::recorder::RecordHeader header{};
            std::memcpy(&header, mutated.data() + i, sizeof(header));
            header.payload_size = 0xFFFFFFFFU;
            header.header_crc32c = nexigen::core::integrity::crc32c(
                std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(&header), 40U));
            std::memcpy(mutated.data() + i, &header, sizeof(header));
            std::ofstream output(path, std::ios::binary | std::ios::trunc);
            output.write(mutated.data(), static_cast<std::streamsize>(mutated.size()));
            output.close();
            std::uint64_t visited = 0;
            const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& /*h*/,
                                    std::span<const std::byte> /*p*/, std::uint64_t /*o*/) {
                ++static_cast<std::uint64_t*>(context)[0];
                return true;
            };
            const auto status = reader->for_each(1, true, 0, 0, false, visitor, &visited);
            hostile_ok = !status.has_value();
            break;
        }
    }
    NX_CHECK(hostile_ok);
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(original.data(), static_cast<std::streamsize>(original.size()));
    }
    std::filesystem::remove_all(root, error);
}

void test_shard() {
    const std::string root = temp_root() + "-shard";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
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
    schema.name = "test.Shard";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    NX_CHECK(writer
                 ->declare_channel("test/shard", 1, nexigen::recorder::DatasetKind::Telemetry,
                                   "nexigen.pod")
                 .has_value());
    nexigen::recorder::RecordShard shard{};
    for (std::uint64_t i = 0; i < 3; ++i) {
        nexigen::recorder::RecordEnvelope envelope{};
        envelope.type = nexigen::recorder::RecordType::LogFrame;
        envelope.channel_id = 1;
        envelope.payload_size = 16;
        envelope.event_ns = i;
        envelope.sequence = i;
        NX_CHECK(shard.try_push(envelope).has_value());
    }
    NX_CHECK(writer->append_from_shard(shard).has_value());
    NX_CHECK(writer->close().has_value());
    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        std::uint64_t records = 0;
        std::uint64_t gaps = 0;
        // @scenario recorder/raw-storage#Single writer owns the stream
        NX_CHECK(reader->verify(records, gaps).has_value());
        NX_CHECK(records >= 3);
    }
    std::filesystem::remove_all(root, error);
}

void test_payload_decoder() {
    using nexigen::recorder::DatasetField;
    using nexigen::recorder::PayloadKind;

    // JSON payloads decode directly.
    const std::string json_text = R"({"speed":12.5})";
    const auto json_bytes_span = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(json_text.data()), json_text.size());
    const auto json_view = nexigen::recorder::decode_payload("json", {}, {}, json_bytes_span);
    NX_CHECK(json_view.has_value());
    if (json_view.has_value()) {
        NX_CHECK(json_view->kind == PayloadKind::Json);
        NX_CHECK(json_view->text.find("speed") != std::string::npos);
    }

    // A field layout decodes fixed-offset POD values.
    DatasetField value{};
    value.name = "value";
    value.type = "u16";
    value.offset = 0;
    value.element_size = 2;
    value.count = 1;
    value.stride = 2;
    DatasetField label{};
    label.name = "label";
    label.type = "char[4]";
    label.offset = 2;
    label.element_size = 1;
    label.count = 4;
    label.stride = 1;
    std::array<std::byte, 6> pod{std::byte{0x34}, std::byte{0x12}, std::byte{'o'},
                                 std::byte{'k'},  std::byte{0},    std::byte{0}};
    const auto pod_view = nexigen::recorder::decode_payload(
        "jsonschema", {}, std::vector<DatasetField>{value, label}, pod);
    NX_CHECK(pod_view.has_value());
    if (pod_view.has_value()) {
        NX_CHECK(pod_view->kind == PayloadKind::Json);
        const auto document = nlohmann::json::parse(pod_view->text, nullptr, false);
        NX_CHECK(!document.is_discarded());
        NX_CHECK(document["value"] == 0x1234);
        NX_CHECK(document["label"] == "ok");
    }

    // Truncated POD payloads are rejected rather than guessed.
    const auto short_pod =
        nexigen::recorder::decode_payload("jsonschema", {}, std::vector<DatasetField>{value},
                                          std::span<const std::byte>(pod).first(1));
    NX_CHECK(!short_pod.has_value());

    // A minimal FileDescriptorSet passes descriptor validation and stays opaque.
    const std::array<std::uint8_t, 14> descriptor{0x0AU, 0x0CU, 0x0AU, 0x0AU, 't', 'e', 's',
                                                  't',   '.',   'p',   'r',   'o', 't', 'o'};
    std::array<std::byte, 3> message{std::byte{0x08}, std::byte{0x2A}, std::byte{0x00}};
    const auto proto_view = nexigen::recorder::decode_payload("protobuf", descriptor, {}, message);
    NX_CHECK(proto_view.has_value());
    if (proto_view.has_value()) {
        NX_CHECK(proto_view->kind == PayloadKind::Opaque);
        NX_CHECK(!proto_view->text.empty());
    }
    const std::array<std::uint8_t, 4> bad_descriptor{0xFFU, 0xFFU, 0xFFU, 0xFFU};
    NX_CHECK(
        !nexigen::recorder::decode_payload("protobuf", bad_descriptor, {}, message).has_value());

    // A structurally valid .bfbs schema also passes through opaque.
    const std::array<std::uint8_t, 20> bfbs{0x0CU, 0x00U, 0x00U, 0x00U, 0x04U, 0x00U, 0x08U,
                                            0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x08U, 0x00U,
                                            0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U};
    const auto bfbs_view = nexigen::recorder::decode_payload("flatbuffer", bfbs, {}, message);
    NX_CHECK(bfbs_view.has_value());
    if (bfbs_view.has_value()) {
        NX_CHECK(bfbs_view->kind == PayloadKind::Opaque);
    }
    NX_CHECK(
        !nexigen::recorder::decode_payload("flatbuffer", bad_descriptor, {}, message).has_value());

    // Unknown encodings report a named error.
    const auto unknown = nexigen::recorder::decode_payload("capnproto", {}, {}, message);
    NX_CHECK(!unknown.has_value());
    if (!unknown.has_value()) {
        NX_CHECK(unknown.error() == nexigen::core::ErrorCode::UnsupportedFormat);
    }
    NX_CHECK(nexigen::recorder::encoding_supported("protobuf"));
    NX_CHECK(!nexigen::recorder::encoding_supported("capnproto"));
}

void test_payload_decoder_extended() {
    using nexigen::recorder::DatasetField;
    using nexigen::recorder::PayloadKind;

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

    // Signed, float, and array fields exercise every scalar branch.
    std::array<std::byte, 40> pod{};
    auto put = [&pod](std::size_t offset, std::uint64_t value, std::size_t size) {
        for (std::size_t i = 0; i < size; ++i) {
            pod[offset + i] = static_cast<std::byte>((value >> (8U * i)) & 0xFFU);
        }
    };
    put(0U, 0xFFU, 1U);
    put(1U, 0xFFFEU, 2U);
    put(3U, 0xFFFFFFFDU, 4U);
    put(7U, 0xFFFFFFFFFFFFFFFCULL, 8U);
    const float f32 = 1.5F;
    std::memcpy(&pod[15], &f32, sizeof(f32));
    const double f64 = 2.5;
    std::memcpy(&pod[19], &f64, sizeof(f64));
    put(27U, 1U, 2U);
    put(29U, 2U, 2U);
    put(31U, 3U, 2U);
    const std::vector<DatasetField> fields{
        field("i8", "i8", 0U, 1U, 1U, 1U),    field("i16", "i16", 1U, 2U, 1U, 2U),
        field("i32", "i32", 3U, 4U, 1U, 4U),  field("i64", "i64", 7U, 8U, 1U, 8U),
        field("f32", "f32", 15U, 4U, 1U, 4U), field("f64", "f64", 19U, 8U, 1U, 8U),
        field("arr", "u16", 27U, 2U, 3U, 2U)};
    const auto decoded = nexigen::recorder::decode_payload("jsonschema", {}, fields, pod);
    NX_CHECK(decoded.has_value());
    if (decoded.has_value()) {
        const auto document = nlohmann::json::parse(decoded->text, nullptr, false);
        NX_CHECK(!document.is_discarded());
        NX_CHECK(document["i8"] == -1);
        NX_CHECK(document["i16"] == -2);
        NX_CHECK(document["i32"] == -3);
        NX_CHECK(document["i64"] == -4);
        NX_CHECK(document["f32"] == 1.5);
        NX_CHECK(document["f64"] == 2.5);
        NX_CHECK(document["arr"].size() == 3U);
        NX_CHECK(document["arr"][2] == 3);
    }

    // An unsupported scalar type and a truncated payload are rejected.
    const auto unknown_type = nexigen::recorder::decode_payload(
        "jsonschema", {}, std::vector<DatasetField>{field("v", "u128", 0U, 16U, 1U, 16U)}, pod);
    NX_CHECK(!unknown_type.has_value());
    if (!unknown_type.has_value()) {
        NX_CHECK(unknown_type.error() == nexigen::core::ErrorCode::UnsupportedFormat);
    }
    const auto truncated = nexigen::recorder::decode_payload(
        "jsonschema", {}, std::vector<DatasetField>{field("v", "u32", 8U, 4U, 1U, 4U)},
        std::span<const std::byte>(pod).first(4));
    NX_CHECK(!truncated.has_value());
    if (!truncated.has_value()) {
        NX_CHECK(truncated.error() == nexigen::core::ErrorCode::CorruptData);
    }

    // JSON documents that do not parse are corrupt.
    const std::string bad_json = "not-json";
    const auto bad_json_span = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(bad_json.data()), bad_json.size());
    const auto bad_json_view = nexigen::recorder::decode_payload("json", {}, {}, bad_json_span);
    NX_CHECK(!bad_json_view.has_value());
    if (!bad_json_view.has_value()) {
        NX_CHECK(bad_json_view.error() == nexigen::core::ErrorCode::CorruptData);
    }

    // Opaque payloads cover every base64 padding branch.
    const std::array<std::uint8_t, 1> ros_descriptor{0x01U};
    for (std::size_t size = 1U; size <= 3U; ++size) {
        std::array<std::byte, 3> bytes{};
        for (std::size_t i = 0; i < size; ++i) {
            bytes[i] = static_cast<std::byte>(0x40U + i);
        }
        const auto view = nexigen::recorder::decode_payload(
            "ros2msg", ros_descriptor, {}, std::span<const std::byte>(bytes).first(size));
        NX_CHECK(view.has_value());
        if (view.has_value()) {
            NX_CHECK(view->kind == PayloadKind::Opaque);
            NX_CHECK(view->text.size() == 4U);
            if (size == 1U) {
                NX_CHECK(view->text.ends_with("=="));
            } else if (size == 2U) {
                NX_CHECK(view->text.ends_with("="));
            } else {
                NX_CHECK(!view->text.ends_with("="));
            }
        }
    }

    // Protobuf wire types 0, 1, 2 and 5, including a nested message.
    const std::array<std::uint8_t, 14> descriptor{0x0AU, 0x0CU, 0x0AU, 0x0AU, 't', 'e', 's',
                                                  't',   '.',   'p',   'r',   'o', 't', 'o'};
    std::vector<std::byte> proto{std::byte{0x08}, std::byte{0x2A}, // varint
                                 std::byte{0x11}, std::byte{1},    std::byte{2},
                                 std::byte{3}, // fixed64
                                 std::byte{4},    std::byte{5},    std::byte{6},
                                 std::byte{7},    std::byte{8},    std::byte{0x1D},
                                 std::byte{9},    std::byte{10},   std::byte{11}, // fixed32
                                 std::byte{12},   std::byte{0x22}, std::byte{0x02},
                                 std::byte{0x08}, std::byte{0x01},  // nested
                                 std::byte{0x2A}, std::byte{0x00}}; // empty nested
    const auto proto_view = nexigen::recorder::decode_payload("protobuf", descriptor, {}, proto);
    NX_CHECK(proto_view.has_value());
    if (proto_view.has_value()) {
        NX_CHECK(proto_view->kind == PayloadKind::Opaque);
    }

    // Missing descriptors are named errors per encoding.
    // @scenario recorder/raw-storage#Missing decoding metadata is an error
    const auto proto_empty = nexigen::recorder::decode_payload("protobuf", {}, {}, proto);
    NX_CHECK(!proto_empty.has_value());
    if (!proto_empty.has_value()) {
        NX_CHECK(proto_empty.error() == nexigen::core::ErrorCode::CorruptData);
    }
    const auto flat_empty = nexigen::recorder::decode_payload("flatbuffer", {}, {}, proto);
    NX_CHECK(!flat_empty.has_value());
    if (!flat_empty.has_value()) {
        NX_CHECK(flat_empty.error() == nexigen::core::ErrorCode::CorruptData);
    }
    const auto ros_empty = nexigen::recorder::decode_payload("ros2msg", {}, {}, proto);
    NX_CHECK(!ros_empty.has_value());
    if (!ros_empty.has_value()) {
        NX_CHECK(ros_empty.error() == nexigen::core::ErrorCode::NotFound);
    }
}

void test_opaque_channel_decode() {
    const std::string root = temp_root() + "-opaque";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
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
    schema.name = "sensor.Opaque";
    schema.version = 1;
    schema.encoding = "protobuf";
    const std::array<std::uint8_t, 14> descriptor{0x0AU, 0x0CU, 0x0AU, 0x0AU, 't', 'e', 's',
                                                  't',   '.',   'p',   'r',   'o', 't', 'o'};
    schema.data.assign(descriptor.begin(), descriptor.end());
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "sensor/opaque", 1, nexigen::recorder::DatasetKind::Opaque, "protobuf");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::array<std::byte, 3> payload{std::byte{0x08}, std::byte{0x2A}, std::byte{0x00}};
    NX_CHECK(writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, 1, 1, 1)
                 .has_value());
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    const auto datasets = reader->datasets();
    NX_CHECK(datasets.has_value() && datasets->size() == 1);
    if (!datasets.has_value() || datasets->empty()) {
        return;
    }
    const auto& dataset = datasets->front();
    NX_CHECK(dataset.schema_encoding == "protobuf");
    NX_CHECK(dataset.message_encoding == "protobuf");
    NX_CHECK(dataset.fields.empty());

    struct DecodeState {
        const nexigen::recorder::SessionReader* reader{nullptr};
        std::span<const std::uint8_t> descriptor{};
        bool ok{false};
    };
    DecodeState state{};
    state.reader = &*reader;
    if (!reader->manifest().schemas.empty()) {
        state.descriptor = reader->manifest().schemas.front().data;
    }
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& /*header*/,
                            std::span<const std::byte> record_payload, std::uint64_t /*offset*/) {
        auto& local = *static_cast<DecodeState*>(context);
        const auto view =
            nexigen::recorder::decode_payload("protobuf", local.descriptor, {}, record_payload);
        local.ok = view.has_value() && view->kind == nexigen::recorder::PayloadKind::Opaque &&
                   !view->text.empty();
        return local.ok;
    };
    NX_CHECK(reader->for_each(dataset.channel_id, true, 0, 0, false, visitor, &state).has_value());
    NX_CHECK(state.ok);
    if (std::getenv("NEXIGEN_RECORDER_KEEP") == nullptr) {
        std::filesystem::remove_all(root, error);
    }
}

void test_time_sync_record() {
    const std::string root = temp_root() + "-timesync";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 4096;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    const std::int64_t offset = 1'700'000'000'000'000'000LL;
    NX_CHECK(writer->append_time_sync(offset).has_value());
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        struct SyncState {
            bool found{false};
            std::int64_t offset{0};
        };
        SyncState state{};
        const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                std::span<const std::byte> payload, std::uint64_t /*offset*/) {
            if (header.type !=
                    static_cast<std::uint16_t>(nexigen::recorder::RecordType::TimeSync) ||
                payload.size() != sizeof(nexigen::recorder::TimeSyncPayload)) {
                return true;
            }
            auto& local = *static_cast<SyncState*>(context);
            nexigen::recorder::TimeSyncPayload sync{};
            std::memcpy(&sync, payload.data(), sizeof(sync));
            local.offset = sync.utc_offset_ns;
            local.found = true;
            return true;
        };
        NX_CHECK(reader->for_each(0, false, 0, 0, false, visitor, &state).has_value());
        // @scenario recorder/raw-storage#Time calibration travels with the session
        // @scenario recorder/telemetry-capture#Rotation keeps UTC resolvable
        NX_CHECK(state.found);
        NX_CHECK(state.offset == offset);
    }
    if (std::getenv("NEXIGEN_RECORDER_KEEP") == nullptr) {
        std::filesystem::remove_all(root, error);
    }
}

void test_publisher_epochs() {
    const std::string root = temp_root() + "-epochs";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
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
    schema.name = "test.Epoch";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/epoch", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::vector<std::byte> payload(16);
    for (std::uint64_t sequence = 0; sequence < 3; ++sequence) {
        NX_CHECK(writer
                     ->append(nexigen::recorder::RecordType::ComPayload, *channel, payload,
                              sequence, sequence, 7)
                     .has_value());
    }
    for (std::uint64_t sequence = 0; sequence < 2; ++sequence) {
        NX_CHECK(writer
                     ->append(nexigen::recorder::RecordType::ComPayload, *channel, payload,
                              sequence + 3, sequence, 8)
                     .has_value());
    }
    // A backwards sequence on the same publisher id also starts a new epoch.
    NX_CHECK(
        writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, 10U, 0U, 8U)
            .has_value());
    NX_CHECK(writer->close().has_value());
    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        const auto epochs = reader->publisher_epochs();
        // @scenario recorder/raw-storage#Publisher restart is an epoch
        NX_CHECK(epochs.has_value() && epochs->size() == 3);
        if (epochs.has_value() && epochs->size() == 3) {
            NX_CHECK((*epochs)[0].publisher_id == 7);
            NX_CHECK((*epochs)[0].first_sequence == 0);
            NX_CHECK((*epochs)[0].last_sequence == 2);
            NX_CHECK((*epochs)[0].records == 3);
            NX_CHECK((*epochs)[1].publisher_id == 8);
            NX_CHECK((*epochs)[1].records == 2);
            // Backwards sequence: same publisher, new epoch.
            NX_CHECK((*epochs)[2].publisher_id == 8);
            NX_CHECK((*epochs)[2].records == 1);
        }
    }
    std::filesystem::remove_all(root, error);
}

void test_segment_only_open() {
    const std::string root = temp_root() + "-segment";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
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
    schema.name = "test.Segment";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/segment", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const std::vector<std::byte> payload(32);
    for (std::uint64_t i = 0; i < 3; ++i) {
        NX_CHECK(
            writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, i, i, 1)
                .has_value());
    }
    NX_CHECK(writer->close().has_value());
    NX_CHECK(!writer->manifest().segments.empty());
    const std::string source = root + "/sess/" + writer->manifest().segments.front().rec_path;
    NX_CHECK(!source.empty());

    const std::string isolated = temp_root() + "-segment-only";
    std::filesystem::remove_all(isolated, error);
    std::filesystem::create_directories(isolated, error);
    const std::string copied = isolated + "/segment_000000.nxrec";
    std::filesystem::copy_file(source, copied, std::filesystem::copy_options::overwrite_existing,
                               error);
    NX_CHECK(!error);

    auto reader = nexigen::recorder::SessionReader::open_segment(copied);
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        const auto datasets = reader->datasets();
        // @scenario recorder/raw-storage#A segment is self-describing
        NX_CHECK(datasets.has_value() && datasets->size() == 1);
        std::uint64_t visited = 0;
        const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& /*header*/,
                                std::span<const std::byte> /*payload*/, std::uint64_t /*offset*/) {
            ++static_cast<std::uint64_t*>(context)[0];
            return true;
        };
        NX_CHECK(reader->for_each(*channel, true, 0, 0, false, visitor, &visited).has_value());
        NX_CHECK(visited == 3);
        // No `.nxidx` exists next to the copied segment; a ranged query rebuilds it.
        std::uint64_t ranged = 0;
        // Recovered bounds use the commit time for records without a documented
        // event field, so a full widening window is the portable check.
        NX_CHECK(
            reader->for_each(*channel, true, 0, UINT64_MAX, true, visitor, &ranged).has_value());
        NX_CHECK(ranged == 3);
    }
    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(isolated, error);
}

void test_shard_overflow_gap() {
    const std::string root = temp_root() + "-shard-gap";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 24U;
    settings.write_buffer_bytes = 1U << 20U;
    settings.index_buffer_bytes = 64U * 1024U;
    settings.max_record_bytes = 4096;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.ShardGap";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/shard-gap", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    nexigen::recorder::RecordShard shard{};
    for (std::uint64_t i = 0; i < nexigen::recorder::RecordShard::capacity(); ++i) {
        nexigen::recorder::RecordEnvelope envelope{};
        envelope.type = nexigen::recorder::RecordType::ComPayload;
        envelope.channel_id = *channel;
        envelope.payload_size = 32;
        envelope.event_ns = i;
        envelope.sequence = i;
        envelope.publisher_id = 1;
        NX_CHECK(shard.try_push(envelope).has_value());
    }
    nexigen::recorder::RecordEnvelope overflow{};
    overflow.type = nexigen::recorder::RecordType::ComPayload;
    overflow.channel_id = *channel;
    overflow.payload_size = 32;
    overflow.event_ns = nexigen::recorder::RecordShard::capacity();
    overflow.sequence = nexigen::recorder::RecordShard::capacity();
    overflow.publisher_id = 1;
    NX_CHECK(!shard.try_push(overflow).has_value());
    NX_CHECK(writer->append_from_shard(shard).has_value());
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        std::uint64_t records = 0;
        std::uint64_t gaps = 0;
        NX_CHECK(reader->verify(records, gaps).has_value());
        NX_CHECK(gaps == 1);
        struct GapState {
            std::uint64_t first{0};
            std::uint64_t lost{0};
            std::uint16_t reason{0};
            bool found{false};
        };
        GapState state{};
        const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                std::span<const std::byte> payload, std::uint64_t /*offset*/) {
            if (header.type !=
                static_cast<std::uint16_t>(nexigen::recorder::RecordType::GapMarker)) {
                return true;
            }
            auto& local = *static_cast<GapState*>(context);
            nexigen::recorder::GapMarkerPayload gap{};
            std::memcpy(&gap, payload.data(), sizeof(gap));
            local.first = gap.first_lost_sequence;
            local.lost = gap.lost_count;
            local.reason = gap.reason;
            local.found = true;
            return true;
        };
        NX_CHECK(reader->for_each(0, false, 0, 0, false, visitor, &state).has_value());
        NX_CHECK(state.found);
        NX_CHECK(state.first == nexigen::recorder::RecordShard::capacity());
        NX_CHECK(state.lost == 1);
        NX_CHECK(state.reason ==
                 static_cast<std::uint16_t>(nexigen::recorder::GapReason::IoBackpressure));
    }
    std::filesystem::remove_all(root, error);
}

void test_time_base_history() {
    using nexigen::recorder::ChannelDeclare;
    using nexigen::recorder::TimeBasePayload;
    using nexigen::recorder::TimeBaseResolver;

    // Layout and serialization round-trip.
    static_assert(sizeof(TimeBasePayload) == 4224U);
    static_assert(alignof(TimeBasePayload) == 64U);
    static_assert(offsetof(TimeBasePayload, rows) == 128U);
    static_assert(sizeof(nexigen::chrono::TimeSnapshot) == 896U);

    constexpr std::uint64_t kRealtimeBase = 1'700'000'000'000'000'000ULL;
    constexpr std::uint64_t kTaiOffset = 37'000'000'000ULL;

    TimeBasePayload entry{};
    entry.generation = 7;
    entry.time_base_epoch = 42;
    entry.boot_token = 0x0123456789abcdefULL;
    entry.status = nexigen::chrono::TimeBaseStatus::Ready;
    entry.sync_mode = nexigen::chrono::SyncMode::PtpSynced;
    entry.service_flags = nexigen::chrono::ServiceFlag::PhcPresent |
                          nexigen::chrono::ServiceFlag::TaiSynchronized |
                          nexigen::chrono::ServiceFlag::DeclaredDomainsComplete;
    entry.tai_offset_ns = static_cast<std::int64_t>(kTaiOffset);
    entry.utc_offset_ns = 0;
    entry.utc_unc_ns = 250;
    entry.domain_count = 3;
    NX_CHECK(entry.has_current_layout());
    std::memcpy(entry.boot_uuid.data(), "01234567-89ab-cdef-0123-456789abcdef", 36);

    entry.rows[0].domain_id = 7;
    entry.rows[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    entry.rows[0].lock = nexigen::chrono::LockState::Locked;
    entry.rows[0].epoch = 5;
    entry.rows[0].native_anchor = 1'000U;
    entry.rows[0].canonical_anchor_ns = 2'000;
    entry.rows[0].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[0].scale_rev_q32 = 1ULL << 32U;
    entry.rows[0].unc_ns = 40;
    entry.rows[0].valid_from_native = 0U;
    entry.rows[0].valid_to_native = 10'000U;
    entry.rows[0].valid_from_canonical = 1'000U;
    entry.rows[0].valid_to_canonical = 11'000U;
    entry.rows[0].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;

    entry.rows[1].domain_id = nexigen::chrono::k_realtime_domain_id;
    entry.rows[1].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    entry.rows[1].lock = nexigen::chrono::LockState::Locked;
    entry.rows[1].epoch = 1;
    entry.rows[1].native_anchor = kRealtimeBase;
    entry.rows[1].canonical_anchor_ns = 2'000;
    entry.rows[1].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[1].scale_rev_q32 = 1ULL << 32U;
    entry.rows[1].valid_from_canonical = 1'000U;
    entry.rows[1].valid_to_canonical = 11'000U;
    entry.rows[1].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;

    entry.rows[2].domain_id = nexigen::chrono::k_tai_domain_id;
    entry.rows[2].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    entry.rows[2].lock = nexigen::chrono::LockState::Locked;
    entry.rows[2].epoch = 1;
    entry.rows[2].native_anchor = kRealtimeBase + kTaiOffset;
    entry.rows[2].canonical_anchor_ns = 2'000;
    entry.rows[2].scale_fwd_q32 = 1ULL << 32U;
    entry.rows[2].scale_rev_q32 = 1ULL << 32U;
    entry.rows[2].valid_from_canonical = 1'000U;
    entry.rows[2].valid_to_canonical = 11'000U;
    entry.rows[2].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;

    nlohmann::json document = entry;
    TimeBasePayload decoded{};
    nexigen::recorder::from_json(document, decoded);
    NX_CHECK(decoded.generation == entry.generation);
    NX_CHECK(decoded.time_base_epoch == entry.time_base_epoch);
    NX_CHECK(decoded.boot_token == entry.boot_token);
    NX_CHECK(decoded.boot_uuid_view() == "01234567-89ab-cdef-0123-456789abcdef");
    NX_CHECK(decoded.domain_count == 3U);
    NX_CHECK(decoded.status == nexigen::chrono::TimeBaseStatus::Ready);
    NX_CHECK(decoded.sync_mode == nexigen::chrono::SyncMode::PtpSynced);
    NX_CHECK(decoded.service_flags.has(nexigen::chrono::ServiceFlag::PhcPresent));
    NX_CHECK(decoded.service_flags.has(nexigen::chrono::ServiceFlag::TaiSynchronized));
    NX_CHECK(decoded.service_flags.has(nexigen::chrono::ServiceFlag::DeclaredDomainsComplete));
    NX_CHECK(!decoded.service_flags.has(nexigen::chrono::ServiceFlag::StepDetected));
    NX_CHECK(decoded.tai_offset_ns == entry.tai_offset_ns);
    NX_CHECK(decoded.utc_unc_ns == entry.utc_unc_ns);
    NX_CHECK(decoded.rows[0].domain_id == 7U);
    NX_CHECK(decoded.rows[0].epoch == 5U);
    NX_CHECK(decoded.rows[2].domain_id == nexigen::chrono::k_tai_domain_id);
    NX_CHECK(decoded.has_current_layout());
    NX_CHECK(!entry.to_string().empty());

    // Resolution: native -> hub -> any domain, and explicit gaps.
    TimeBaseResolver resolver{};
    NX_CHECK(resolver.empty());
    NX_CHECK(!resolver.canonical_from_native(7, 5, 1'500U).has_value());
    NX_CHECK(resolver.add(entry));
    NX_CHECK(resolver.boot_token() == std::optional<std::uint64_t>{0x0123456789abcdefULL});
    NX_CHECK(resolver.time_base_epoch() == std::optional<std::uint64_t>{42U});
    const auto canonical = resolver.canonical_from_native(7, 5, 1'500U);
    NX_CHECK(canonical == std::optional<std::int64_t>{2'500});
    NX_CHECK(!resolver.canonical_from_native(7, 6, 1'500U).has_value());  // wrong epoch
    NX_CHECK(!resolver.canonical_from_native(8, 5, 1'500U).has_value());  // unknown domain
    NX_CHECK(!resolver.canonical_from_native(7, 5, 20'000U).has_value()); // outside validity
    NX_CHECK(
        resolver.canonical_from_native(nexigen::chrono::k_monotonic_raw_domain_id, 0, 1'234U) ==
        std::optional<std::int64_t>{1'234}); // hub resolves to itself
    NX_CHECK(resolver.native_from_canonical(7, 5, 2'500) == std::optional<std::uint64_t>{1'500U});
    NX_CHECK(resolver.convert(7, 5, 1'500U, nexigen::chrono::k_realtime_domain_id) ==
             std::optional<std::uint64_t>{kRealtimeBase + 500U});
    NX_CHECK(resolver.convert(7, 5, 1'500U, nexigen::chrono::k_tai_domain_id) ==
             std::optional<std::uint64_t>{kRealtimeBase + kTaiOffset + 500U});
    NX_CHECK(resolver.convert(nexigen::chrono::k_realtime_domain_id, 0, kRealtimeBase + 500U, 7) ==
             std::optional<std::uint64_t>{1'500U});
    NX_CHECK(!resolver.convert(7, 6, 1'500U, nexigen::chrono::k_realtime_domain_id).has_value());

    // @scenario recorder/raw-storage#UTC is derived, not invented
    const auto utc = resolver.utc_from_canonical(2'500U);
    NX_CHECK(utc == std::optional<std::int64_t>{static_cast<std::int64_t>(kRealtimeBase + 500U)});
    NX_CHECK(
        resolver.tai_from_canonical(2'500U) ==
        std::optional<std::int64_t>{static_cast<std::int64_t>(kRealtimeBase + kTaiOffset + 500U)});
    NX_CHECK(!resolver.utc_from_canonical(500U).has_value());    // before the window
    NX_CHECK(!resolver.utc_from_canonical(12'000U).has_value()); // after the window

    // A gap entry is never substituted for a map, even when it carries rows.
    TimeBasePayload gap{};
    gap.generation = 8;
    gap.time_base_epoch = 42;
    gap.boot_token = entry.boot_token;
    gap.gap = 1U;
    gap.domain_count = 1U;
    gap.rows[0] = entry.rows[1];
    gap.rows[0].native_anchor = 999U;
    NX_CHECK(resolver.add(gap));
    NX_CHECK(utc == resolver.utc_from_canonical(2'500U)); // gap does not override
    NX_CHECK(resolver.utc_from_canonical(7'000U) ==
             std::optional<std::int64_t>{static_cast<std::int64_t>(kRealtimeBase + 5'000U)});
    TimeBaseResolver gap_only{};
    NX_CHECK(gap_only.add(gap));
    // @scenario recorder/raw-storage#Unresolvable instant is reported
    NX_CHECK(!gap_only.utc_from_canonical(7'000U).has_value()); // only the gap covers it

    // A recorded snapshot anchors the row active at its generation.
    TimeBasePayload narrow = entry;
    narrow.generation = 7U;
    narrow.domain_count = 1U;
    narrow.rows[0].valid_to_native = 3'000U;
    nexigen::chrono::TimeSnapshot snapshot{};
    snapshot.generation = 7U;
    snapshot.boot_token = entry.boot_token;
    snapshot.status = nexigen::chrono::TimeBaseStatus::Ready;
    snapshot.sync_mode = nexigen::chrono::SyncMode::PtpSynced;
    snapshot.monotonic_raw_ns = 5'000U;
    snapshot.domain_count = 1U;
    snapshot.domains[0].domain_id = 7U;
    snapshot.domains[0].domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    snapshot.domains[0].lock = nexigen::chrono::LockState::Locked;
    snapshot.domains[0].epoch = 5U;
    snapshot.domains[0].value = 4'000U;
    NX_CHECK(narrow.has_current_layout());

    TimeBaseResolver snapshots{};
    NX_CHECK(snapshots.add(narrow));
    NX_CHECK(!snapshots.canonical_from_native(7, 5, 4'400U).has_value()); // row is too narrow
    snapshots.add_snapshot(snapshot);
    NX_CHECK(snapshots.snapshot_count() == 1U);
    // @scenario recorder/raw-storage#Snapshot resolves a stored event
    NX_CHECK(snapshots.canonical_from_native(7, 5, 4'400U) ==
             std::optional<std::int64_t>{5'400});                         // 5000 + (4400 - 4000)
    NX_CHECK(!snapshots.canonical_from_native(7, 9, 4'400U).has_value()); // snapshot epoch differs
    nexigen::chrono::TimeSnapshot other_boot = snapshot;
    other_boot.boot_token = 0xfeedfacecafebeefULL;
    TimeBaseResolver wrong_boot{};
    NX_CHECK(wrong_boot.add(narrow));
    wrong_boot.add_snapshot(other_boot);
    NX_CHECK(!wrong_boot.canonical_from_native(7, 5, 4'400U).has_value());

    // The retired payload layout is rejected, not reinterpreted.
    TimeBasePayload legacy = entry;
    legacy.layout = 0U;
    TimeBaseResolver reject{};
    NX_CHECK(!reject.add(legacy));
    NX_CHECK(reject.saw_legacy_payload());
    NX_CHECK(reject.size() == 0U);
    reject.clear();
    NX_CHECK(!reject.saw_legacy_payload());
    NX_CHECK(reject.empty());

    // Channel native-domain declaration round-trips and validates.
    ChannelDeclare channel{};
    channel.id = 3;
    channel.schema_id = 8;
    channel.topic = "fpga/events";
    channel.message_encoding = "nexigen.pod";
    // @scenario recorder/raw-storage#Channel declares its native domain
    NX_CHECK(channel.native_domain == "monotonic_raw"); // hub default
    channel.native_domain = "device";
    channel.domain_id = 7;
    channel.domain_epoch = 5;
    channel.domain_class = nexigen::chrono::TimeDomainClass::DeviceClock;
    channel.access_mode = nexigen::chrono::DeviceAccessMode::PhcCrossTimestamp;
    NX_CHECK(channel.validate().has_value());
    const nlohmann::json channel_json = channel;
    ChannelDeclare channel_back{};
    nexigen::recorder::from_json(channel_json, channel_back);
    NX_CHECK(channel_back.native_domain == "device");
    NX_CHECK(channel_back.domain_id == 7U);
    NX_CHECK(channel_back.domain_epoch == 5U);
    NX_CHECK(channel_back.domain_class == nexigen::chrono::TimeDomainClass::DeviceClock);
    NX_CHECK(channel_back.access_mode == nexigen::chrono::DeviceAccessMode::PhcCrossTimestamp);
    ChannelDeclare host{};
    host.id = 4;
    host.schema_id = 8;
    host.topic = "host/counter";
    host.message_encoding = "nexigen.pod";
    host.native_domain = "host_counter";
    host.domain_id = nexigen::chrono::k_host_counter_domain_id;
    NX_CHECK(host.validate().has_value());
    ChannelDeclare unknown = channel;
    unknown.native_domain = "quantum";
    NX_CHECK(!unknown.validate().has_value());

    // A session from the retired payload contract is rejected wholesale.
    nexigen::recorder::SessionManifest legacy_manifest{};
    legacy_manifest.session_id = "legacy";
    legacy_manifest.version = 1;
    const auto legacy_status = legacy_manifest.validate();
    NX_CHECK(!legacy_status.has_value());
    NX_CHECK(legacy_status.error() == nexigen::core::ErrorCode::UnsupportedFormat);
    NX_CHECK(nexigen::recorder::SessionManifest{}.validate().has_value() ||
             nexigen::recorder::SessionManifest{}.version == nexigen::recorder::kFormatVersion);

    // Manifest binding: boot token, UUID and time-base epoch survive.
    const std::string root = temp_root() + "-timebase";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.write_buffer_bytes = 8192;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 8192;
    settings.boot_token = "0123456789abcdef";
    settings.boot_uuid = "01234567-89ab-cdef-0123-456789abcdef";
    settings.time_base_epoch = 42;
    settings.run_id = "run-42";
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (writer.has_value()) {
        NX_CHECK(writer->append_time_base(entry).has_value());
        NX_CHECK(writer->append_time_snapshot(snapshot).has_value());
        NX_CHECK(writer->declare_schema(nexigen::recorder::SchemaDeclare{}).has_value() ==
                 false); // empty schema is rejected
        NX_CHECK(writer->close().has_value());
        auto reader = nexigen::recorder::SessionReader::open(root + "/sess");
        NX_CHECK(reader.has_value());
        if (reader.has_value()) {
            const auto& manifest = reader->manifest();
            // @scenario recorder/raw-storage#Session is bound to a boot epoch
            NX_CHECK(manifest.boot_token == "0123456789abcdef");
            NX_CHECK(manifest.boot_uuid == "01234567-89ab-cdef-0123-456789abcdef");
            NX_CHECK(manifest.time_base_epoch == 42U);
            // @scenario recorder/raw-storage#session names its run
            NX_CHECK(manifest.run_id == "run-42");
            struct State {
                bool base_found{false};
                bool snapshot_found{false};
                TimeBasePayload entry{};
                nexigen::chrono::TimeSnapshot snapshot{};
                std::uint32_t base_crc{0};
                std::uint32_t snapshot_crc{0};
            };
            State state{};
            const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                    std::span<const std::byte> payload, std::uint64_t) {
                auto& local = *static_cast<State*>(context);
                const auto bytes = std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(payload.data()), payload.size());
                if (header.type ==
                        static_cast<std::uint16_t>(nexigen::recorder::RecordType::TimeBase) &&
                    payload.size() == sizeof(TimeBasePayload)) {
                    std::memcpy(&local.entry, payload.data(), sizeof(local.entry));
                    local.base_found = true;
                    local.base_crc = header.payload_crc32c;
                    NX_CHECK(nexigen::core::integrity::crc32c(bytes) == header.payload_crc32c);
                }
                if (header.type ==
                        static_cast<std::uint16_t>(nexigen::recorder::RecordType::TimeSnapshot) &&
                    payload.size() == sizeof(nexigen::chrono::TimeSnapshot)) {
                    std::memcpy(&local.snapshot, payload.data(), sizeof(local.snapshot));
                    local.snapshot_found = true;
                    local.snapshot_crc = header.payload_crc32c;
                    NX_CHECK(nexigen::core::integrity::crc32c(bytes) == header.payload_crc32c);
                }
                return true;
            };
            NX_CHECK(reader->for_each(0, false, 0, 0, false, visitor, &state).has_value());
            NX_CHECK(state.base_found);
            // @scenario recorder/raw-storage#Snapshot is a first-class record
            NX_CHECK(state.snapshot_found);
            NX_CHECK(state.base_crc != 0U);
            NX_CHECK(state.snapshot_crc != 0U);
            NX_CHECK(state.entry.generation == 7U);
            NX_CHECK(state.entry.has_current_layout());
            NX_CHECK(state.entry.status == nexigen::chrono::TimeBaseStatus::Ready);
            NX_CHECK(state.entry.sync_mode == nexigen::chrono::SyncMode::PtpSynced);
            NX_CHECK(state.entry.rows[0].domain_id == 7U);
            NX_CHECK(state.snapshot.generation == 7U);
            NX_CHECK(state.snapshot.monotonic_raw_ns == 5'000U);
            NX_CHECK(state.snapshot.domain_count == 1U);
            NX_CHECK(state.snapshot.domains[0].value == 4'000U);
            // @scenario recorder/raw-storage#History travels with the session
            TimeBaseResolver stored{};
            NX_CHECK(stored.add(state.entry));
            stored.add_snapshot(state.snapshot);
            NX_CHECK(stored.canonical_from_native(7U, 5U, 4'400U) ==
                     std::optional<std::int64_t>{5'400});
        }
    }
    std::filesystem::remove_all(root, error);
}

void test_time_base_session_bridge() {
    const std::string root = temp_root() + "-bridge";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "bridge";
    settings.write_buffer_bytes = 8192;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 8192;
    settings.boot_uuid = "01234567-89ab-cdef-0123-456789abcdef";
    settings.boot_token = "0123456789abcdef";
    settings.time_base_epoch = 9;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::TimeBaseSessionBridge bridge{*writer, "01234567-89ab-cdef-0123-456789abcdef",
                                                    9U};

    nexigen::chrono::TimeBaseBlock block{};
    block.generation = 2U;
    block.boot_token = 9U;
    block.status = nexigen::chrono::TimeBaseStatus::Ready;
    block.sync_mode = nexigen::chrono::SyncMode::PtpSynced;
    block.domain_count = 1U;
    block.rows[0].domain_id = nexigen::chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = nexigen::chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].scale_rev_q32 = 1ULL << 32U;
    block.rows[0].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    block.last_snapshot.generation = 1U;
    block.last_snapshot.sync_mode = nexigen::chrono::SyncMode::PtpSynced;

    // @scenario recorder/raw-storage#Every change is recorded
    NX_CHECK(bridge.record(block));
    NX_CHECK(bridge.recorded_entries() == 1U);
    // @scenario recorder/raw-storage#Every second is snapshotted
    NX_CHECK(bridge.recorded_snapshots() == 1U);
    // The same generation is recorded once.
    NX_CHECK(bridge.record(block));
    NX_CHECK(bridge.recorded_entries() == 1U);
    NX_CHECK(bridge.recorded_snapshots() == 1U);

    block.generation = 4U;
    block.last_snapshot.generation = 2U;
    NX_CHECK(bridge.record(block));
    NX_CHECK(bridge.recorded_entries() == 2U);
    NX_CHECK(bridge.recorded_snapshots() == 2U);

    // A lost base becomes an explicit gap entry with no rows.
    block.generation = 6U;
    block.status = nexigen::chrono::TimeBaseStatus::Lost;
    // @scenario recorder/raw-storage#Daemon downtime is a gap
    NX_CHECK(bridge.record(block));
    NX_CHECK(bridge.recorded_entries() == 3U);

    NX_CHECK(writer->close().has_value());
    // A closed writer makes the bridge report failure instead of throwing.
    block.generation = 8U;
    NX_CHECK(!bridge.record(block));

    auto reader = nexigen::recorder::SessionReader::open(root + "/bridge");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        struct Counts {
            std::uint32_t time_base{0};
            std::uint32_t snapshots{0};
            std::uint32_t gaps{0};
        } counts{};
        const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                std::span<const std::byte> payload, std::uint64_t /*offset*/) {
            auto& state = *static_cast<Counts*>(context);
            if (header.type ==
                static_cast<std::uint16_t>(nexigen::recorder::RecordType::TimeBase)) {
                ++state.time_base;
                if (payload.size() == sizeof(nexigen::recorder::TimeBasePayload)) {
                    nexigen::recorder::TimeBasePayload entry{};
                    std::memcpy(&entry, payload.data(), sizeof(entry));
                    state.gaps += entry.gap;
                }
            } else if (header.type ==
                       static_cast<std::uint16_t>(nexigen::recorder::RecordType::TimeSnapshot)) {
                ++state.snapshots;
            }
            return true;
        };
        NX_CHECK(reader->for_each(0U, false, 0U, 0U, false, visitor, &counts).has_value());
        NX_CHECK(counts.time_base == 3U);
        NX_CHECK(counts.snapshots == 2U);
        NX_CHECK(counts.gaps == 1U);
    }
    std::filesystem::remove_all(root, error);
}
