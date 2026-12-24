// nexigen::recorder — format version 4, labelled metric frames and legacy
// rejection (spec recorder/raw-storage).
#include "recorder_test_support.hpp"

#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/recorder/session_tail.hpp>

namespace {

using namespace nexigen;

void test_old_manifest_versions_rejected() {
    // @scenario recorder/raw-storage#Old session version is rejected
    static_assert(recorder::kFormatVersion == 4U);
    for (std::uint16_t old_version : {std::uint16_t{1}, std::uint16_t{2}, std::uint16_t{3}}) {
        recorder::SessionManifest old{};
        old.session_id = "legacy";
        old.version = old_version;
        const auto status = old.validate();
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::UnsupportedFormat);
        }
    }
}

recorder::SchemaDeclare metric_schema() {
    for (const auto& schema : recorder::builtin_schemas()) {
        if (schema.id == 2U) {
            return schema;
        }
    }
    return {};
}

metrics::MetricFrame make_labelled_frame() {
    metrics::MetricFrame frame{};
    std::memcpy(frame.app_id, "CN_LOOP_1", 9U);
    frame.pid = 42U;
    frame.timestamp_ns = 100U;
    std::snprintf(frame.record.identity.meter_name, sizeof(frame.record.identity.meter_name),
                  "engine");
    std::snprintf(frame.record.identity.meter_version, sizeof(frame.record.identity.meter_version),
                  "1.0");
    std::snprintf(frame.record.identity.metric_name, sizeof(frame.record.identity.metric_name),
                  "latency");
    frame.record.identity.labels.count = 1U;
    std::snprintf(frame.record.identity.labels.keys[0],
                  sizeof(frame.record.identity.labels.keys[0]), "cpu");
    std::snprintf(frame.record.identity.labels.values[0],
                  sizeof(frame.record.identity.labels.values[0]), "0");
    frame.record.kind = metrics::MetricKind::DescriptiveStatistics;
    frame.record.validity = metrics::MetricValidity::Gap;
    frame.record.gap_reason = metrics::MetricGapReason::Resync;
    frame.record.gap_start_ns = 1000U;
    frame.record.gap_end_ns = 2000U;
    frame.record.lost_count = 7U;
    frame.record.statistics.count = 3U;
    frame.record.statistics.min = 1.0;
    frame.record.statistics.max = 9.0;
    frame.record.statistics.mean = 5.0;
    frame.record.statistics.last_value = 4.5;
    return frame;
}

void write_v4_session(const std::string& root, const metrics::MetricFrame& frame) {
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096U;
    settings.index_buffer_bytes = 4096U;
    settings.index_stride_bytes = 4096U;
    settings.index_interval_ns = 1U;
    settings.max_record_bytes = 16384U;
    settings.min_free_bytes = 0U;
    auto writer = recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    const recorder::SchemaDeclare schema = metric_schema();
    NX_CHECK(schema.id == 2U);
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel =
        writer->declare_channel("metrics", 2U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    const auto frame_bytes =
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&frame), sizeof(frame));
    NX_CHECK(writer->append(recorder::RecordType::MetricFrame, *channel, frame_bytes, 100U, 1U, 1U)
                 .has_value());
    NX_CHECK(writer->close().has_value());
}

void test_v4_metric_frame_and_legacy_rejection(const std::string& root,
                                               const metrics::MetricFrame& frame) {
    const auto frame_bytes =
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&frame), sizeof(frame));
    auto reader = recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    const auto datasets = reader->datasets();
    NX_CHECK(datasets.has_value() && datasets->size() == 1U);
    if (!datasets.has_value() || datasets->empty()) {
        return;
    }
    const auto& dataset = datasets->front();
    bool has_labels = false;
    bool has_gap = false;
    bool has_last = false;
    for (const auto& field : dataset.fields) {
        has_labels = has_labels || field.name == "labels_count";
        has_gap = has_gap || field.name == "gap_start_ns";
        has_last = has_last || field.name == "statistics_last_value";
    }
    NX_CHECK(has_labels && has_gap && has_last);

    // @scenario recorder/raw-storage#Export reads only the new layout
    const auto decoded =
        recorder::decode_payload(dataset.schema_encoding, {}, dataset.fields, frame_bytes);
    NX_CHECK(decoded.has_value());
    if (decoded.has_value()) {
        const auto document = nlohmann::json::parse(decoded->text, nullptr, false);
        NX_CHECK(!document.is_discarded());
        NX_CHECK(document["labels_count"] == 1U);
        NX_CHECK(document["labels_keys"] == "cpu");
        NX_CHECK(document["labels_values"] == "0");
        NX_CHECK(document["validity"] == 1U);
        NX_CHECK(document["gap_reason"] == 5U);
        NX_CHECK(document["gap_start_ns"] == 1000U);
        NX_CHECK(document["gap_end_ns"] == 2000U);
        NX_CHECK(document["lost_count"] == 7U);
        NX_CHECK(document["statistics_last_value"] == 4.5);
    }
    std::array<std::byte, 4488U> legacy_frame{};
    const auto rejected =
        recorder::decode_payload(dataset.schema_encoding, {}, dataset.fields, legacy_frame);
    NX_CHECK(!rejected.has_value());
}

void test_v4_tail_decode(const std::string& root) {
    recorder::SessionTailConfig tail_config{};
    tail_config.decode_payloads = true;
    auto tail = recorder::SessionTail::open(root + "/sess", tail_config);
    NX_CHECK(tail.has_value());
    if (!tail.has_value()) {
        return;
    }
    std::string decoded_text{};
    for (int attempt = 0; attempt < 20 && decoded_text.empty(); ++attempt) {
        const auto batch = tail->poll();
        NX_CHECK(batch.has_value());
        if (!batch.has_value()) {
            break;
        }
        for (const auto& record : batch->records) {
            if (record.header.type ==
                static_cast<std::uint16_t>(recorder::RecordType::MetricFrame)) {
                NX_CHECK(record.has_decoded);
                if (record.has_decoded) {
                    decoded_text = record.decoded.text;
                }
            }
        }
    }
    NX_CHECK(decoded_text.find("labels_count") != std::string::npos);
    NX_CHECK(decoded_text.find("gap_start_ns") != std::string::npos);
    NX_CHECK(decoded_text.find("statistics_last_value") != std::string::npos);
}

void test_old_session_rejected_after_patch(const std::string& root) {
    const std::string manifest_path = root + "/sess/session.json";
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
    const auto old_reader = recorder::SessionReader::open(root + "/sess");
    NX_CHECK(!old_reader.has_value());
    if (!old_reader.has_value()) {
        NX_CHECK(old_reader.error() == core::ErrorCode::UnsupportedFormat);
    }
    const auto old_tail = recorder::SessionTail::open(root + "/sess");
    NX_CHECK(!old_tail.has_value());
    if (!old_tail.has_value()) {
        NX_CHECK(old_tail.error() == core::ErrorCode::UnsupportedFormat);
    }
}

void test_format_version_four_contract() {
    test_old_manifest_versions_rejected();
    const std::string root = temp_root() + "-v4";
    const metrics::MetricFrame frame = make_labelled_frame();
    write_v4_session(root, frame);
    test_v4_metric_frame_and_legacy_rejection(root, frame);
    test_v4_tail_decode(root);
    test_old_session_rejected_after_patch(root);
    std::error_code error;
    std::filesystem::remove_all(root, error);
}

} // namespace

void test_recorder_v4_contract() {
    test_format_version_four_contract();
}
