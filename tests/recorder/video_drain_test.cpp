// nexigen-recd video drain path — integration test (change video-as-com-stream;
// spec recorder/video-storage "Run-scoped video capture").
//
// Publishes one frame over a variable-size com topic, drains it through the
// recorder's video path, and re-reads the exact bytes from `.nxvid`.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/variable_publisher.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_stream_config.hpp>
#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/storage_settings.hpp>
#include <nexigen/recorder/wire_types.hpp>

#include <nexigen/recorder/video_drain.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

[[nodiscard]] std::string temp_root() {
    return "/tmp/nexigen-video-drain-tests";
}

void verify_video_session(const std::string& session, const nexigen::com::VideoFrameHeader& header,
                          const std::vector<std::byte>& bitstream,
                          std::uint32_t expected_extradata_size) {
    auto reader = nexigen::recorder::SessionReader::open(session);
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }

    struct RefState {
        std::optional<nexigen::recorder::VideoFrameRef> reference{};
        std::size_t references{0};
    } state{};
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader& record_header,
                            std::span<const std::byte> record, std::uint64_t /*offset*/) {
        auto& refs = *static_cast<RefState*>(context);
        if (record_header.type !=
                static_cast<std::uint16_t>(nexigen::recorder::RecordType::VideoFrameRef) ||
            record.size() != sizeof(nexigen::recorder::VideoFrameRef)) {
            return true;
        }
        nexigen::recorder::VideoFrameRef reference{};
        std::memcpy(&reference, record.data(), sizeof(reference));
        ++refs.references;
        refs.reference = reference;
        return true;
    };
    NX_CHECK(reader->for_each(0U, false, 0U, 0U, false, visitor, &state).has_value());
    NX_CHECK(state.references == 1U);
    NX_CHECK(state.reference.has_value());
    if (!state.reference.has_value()) {
        return;
    }
    // @scenario recorder/video-storage#Reference preserves capture time
    NX_CHECK(state.reference->capture_mono_ns == header.capture_mono_ns);
    NX_CHECK(state.reference->source_sequence == header.source_sequence);
    NX_CHECK(state.reference->config_epoch == header.config_epoch);
    NX_CHECK(state.reference->width == header.width);
    NX_CHECK(state.reference->height == header.height);
    NX_CHECK(state.reference->codec == header.codec);
    NX_CHECK(state.reference->bitstream == header.bitstream);
    NX_CHECK(state.reference->stream_name_view() == "RecdVideo");
    // @scenario recorder/video-storage#video transport is unchanged
    NX_CHECK(state.reference->vid_offset % nexigen::recorder::kVideoAlignment == 0U);

    const auto bytes = reader->read_video(*state.reference);
    NX_CHECK(bytes.has_value());
    if (bytes.has_value()) {
        // @scenario recorder/video-storage#Frame bytes are preserved
        NX_CHECK(*bytes == bitstream);
    }

    const auto datasets = reader->datasets();
    NX_CHECK(datasets.has_value());
    if (datasets.has_value() && !datasets->empty()) {
        NX_CHECK((*datasets)[0].kind == nexigen::recorder::DatasetKind::Video);
        NX_CHECK((*datasets)[0].codec == nexigen::recorder::VideoCodec::H265);
        NX_CHECK((*datasets)[0].bitstream == nexigen::recorder::BitstreamFormat::AnnexB);
        NX_CHECK((*datasets)[0].width == 320U);
        NX_CHECK((*datasets)[0].height == 240U);
        NX_CHECK((*datasets)[0].extradata_size == expected_extradata_size);
        NX_CHECK((*datasets)[0].stream_name == "RecdVideo");
    }
}

void test_video_drain_roundtrip() {
    const std::string root = temp_root();
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "video-drain";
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

    auto node = nexigen::com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    constexpr std::string_view service = "Nexigen/Test/RecdVideo";
    nexigen::recorder::VideoSubscription subscription{};
    subscription.service = std::string(service);
    auto drain = nexigen::recorder::VideoDrain::create(*node, *writer, {subscription}, 8192U);
    NX_CHECK(drain.has_value());
    if (!drain.has_value()) {
        return;
    }
    NX_CHECK(drain->stream_count() == 1U);
    NX_CHECK(!drain->schema_announced());
    NX_CHECK(drain->adopt_schema(nexigen::com::make_video_frame_schema_descriptor()));
    NX_CHECK(drain->schema_announced());
    NX_CHECK(drain->adopt_schema(nexigen::com::make_video_frame_schema_descriptor()));

    nexigen::com::VideoStreamConfigDescriptor announced{};
    NX_CHECK(announced.set_stream_name("RecdVideo").has_value());
    announced.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    announced.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    announced.width = 320U;
    announced.height = 240U;
    announced.config_epoch = 1U;
    const std::array<std::uint8_t, 4> extradata{0x00U, 0x00U, 0x00U, 0x01U};
    announced.extradata_size = static_cast<std::uint16_t>(extradata.size());
    std::copy(extradata.begin(), extradata.end(), announced.extradata.begin());
    NX_CHECK(!drain->config_announced());
    NX_CHECK(drain->adopt_schema(nexigen::com::make_video_stream_config_descriptor(announced)));
    NX_CHECK(drain->config_announced());

    const auto name = nexigen::com::ServiceName::create("Nexigen/Test/RecdVideo");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    nexigen::com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 8192U;
    payload.type_name = nexigen::com::kVideoFrameTypeName;
    nexigen::com::PublishSubscribeOptions service_options{};
    service_options.subscriber_max_buffer_size = 8U;
    service_options.subscriber_buffer_size = 8U;
    auto publisher =
        nexigen::com::VariablePublisher<>::create(*node, *name, payload, service_options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }

    nexigen::com::VideoFrameHeader header{};
    header.capture_mono_ns = 1'000'000U;
    header.source_sequence = 1U;
    header.config_epoch = 1U;
    header.width = 320U;
    header.height = 240U;
    header.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    header.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    std::vector<std::byte> bitstream(777U);
    for (std::size_t i = 0; i < bitstream.size(); ++i) {
        bitstream[i] = static_cast<std::byte>(i & 0xFFU);
    }
    std::vector<std::byte> sample(nexigen::com::kVideoFrameHeaderBytes + bitstream.size());
    NX_CHECK(nexigen::com::write_video_frame(sample, header, bitstream).has_value());
    NX_CHECK(publisher->send_copy(sample).has_value());

    // Connection setup can lag the first send; poll the drain until the frame
    // reaches the writer or the budget expires.
    for (int attempt = 0; attempt < 200; ++attempt) {
        NX_CHECK(drain->drain());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!writer->manifest().segments.empty() &&
            writer->manifest().segments.back().vid_bytes > 0U) {
            break;
        }
    }

    NX_CHECK(writer->close().has_value());
    verify_video_session(root + "/video-drain", header, bitstream,
                         static_cast<std::uint32_t>(extradata.size()));

    const auto& stats = drain->stats();
    NX_CHECK(stats.samples_received >= 1U);
    NX_CHECK(stats.malformed_samples == 0U);
    NX_CHECK(stats.unannounced_frames == 0U);
    NX_CHECK(stats.config_fallbacks == 0U);
    NX_CHECK(stats.write_failures == 0U);
    NX_CHECK(!nexigen::recorder::to_string(stats).empty());

    NX_CHECK(std::format("{}", *drain).find("VideoDrain") != std::string::npos);
    std::filesystem::remove_all(root, error);
}

/// @brief Discovery mode: schema announcements open each named `Video/<name>`
///        and both streams land in the same session.
void test_video_drain_discovers_two_streams() {
    const std::string root = temp_root() + "-discovery";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "video-discovery";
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
    auto node = nexigen::com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto drain = nexigen::recorder::VideoDrain::create(*node, *writer, {}, 8192U, "run-42");
    NX_CHECK(drain.has_value());
    if (!drain.has_value()) {
        return;
    }
    NX_CHECK(drain->stream_count() == 0U);
    NX_CHECK(drain->adopt_schema(nexigen::com::make_video_frame_schema_descriptor()));

    std::vector<nexigen::com::VariablePublisher<>> publishers;
    std::vector<std::vector<std::byte>> samples;
    std::vector<nexigen::com::VideoFrameHeader> headers;
    for (const std::string_view name :
         {std::string_view("up_right_front_cam"), std::string_view("rear")}) {
        nexigen::com::VideoStreamConfigDescriptor config{};
        NX_CHECK(config.set_stream_name(name).has_value());
        config.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::RawRgb24);
        config.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::Raw);
        config.width = 64U;
        config.height = 48U;
        config.config_epoch = 1U;
        const auto descriptor = nexigen::com::make_video_stream_config_descriptor(config);
        NX_CHECK(drain->adopt_schema(descriptor));

        const auto service = nexigen::com::video_stream_service("run-42", name);
        NX_CHECK(service.has_value());
        const auto service_name = nexigen::com::ServiceName::create(service->c_str());
        NX_CHECK(service_name.has_value());
        nexigen::com::VariablePayloadOptions payload{};
        payload.max_payload_bytes = 8192U;
        payload.type_name = nexigen::com::kVideoFrameTypeName;
        nexigen::com::PublishSubscribeOptions options{};
        options.subscriber_max_buffer_size = 8U;
        options.subscriber_buffer_size = 8U;
        auto publisher =
            nexigen::com::VariablePublisher<>::create(*node, *service_name, payload, options);
        NX_CHECK(publisher.has_value());
        if (!publisher.has_value()) {
            return;
        }
        publishers.push_back(std::move(*publisher));
        samples.emplace_back(nexigen::com::kVideoFrameHeaderBytes + 128U);
        nexigen::com::VideoFrameHeader header{};
        header.capture_mono_ns = 1'000'000U;
        header.source_sequence = 1U;
        header.config_epoch = 1U;
        header.width = 64U;
        header.height = 48U;
        header.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::RawRgb24);
        header.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::Raw);
        headers.push_back(header);
    }
    NX_CHECK(drain->stream_count() == 2U);

    std::vector<std::byte> bitstream(128U);
    for (std::size_t index = 0; index < publishers.size(); ++index) {
        for (std::size_t i = 0; i < bitstream.size(); ++i) {
            bitstream[i] = static_cast<std::byte>(i + index);
        }
        NX_CHECK(
            nexigen::com::write_video_frame(samples[index], headers[index], bitstream).has_value());
    }
    for (int attempt = 0; attempt < 100; ++attempt) {
        for (std::size_t index = 0; index < publishers.size(); ++index) {
            static_cast<void>(publishers[index].send_copy(samples[index]));
        }
        NX_CHECK(drain->drain());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(writer->close().has_value());

    auto reader = nexigen::recorder::SessionReader::open(root + "/video-discovery");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        const auto datasets = reader->datasets();
        NX_CHECK(datasets.has_value());
        if (datasets.has_value()) {
            std::vector<std::string> names;
            for (const auto& dataset : *datasets) {
                if (dataset.kind == nexigen::recorder::DatasetKind::Video) {
                    names.push_back(dataset.stream_name);
                    NX_CHECK(dataset.records >= 1U);
                }
            }
            // @scenario recorder/video-storage#video lands in the run's session
            NX_CHECK(names.size() == 2U);
            NX_CHECK(std::find(names.begin(), names.end(), "up_right_front_cam") != names.end());
            NX_CHECK(std::find(names.begin(), names.end(), "rear") != names.end());
        }
    }
    NX_CHECK(drain->stats().discovery_failures == 0U);
    std::filesystem::remove_all(root, error);
}

/// @brief Parsing edges of the drain path: rejected subscriptions, foreign and
///        malformed descriptors, malformed samples, the pre-announcement frame
///        warning, the header-derived fallback configuration and a write
///        failure after the session closes.
void test_video_drain_parse_edges() {
    const std::string root = temp_root() + "-edges";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "video-edges";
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
    auto node = nexigen::com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    // A service with no stream-name suffix cannot be opened. Each negative
    // case gets its own session: a drain declares the video schema on create,
    // and one writer accepts that declaration only once.
    const auto reject = [&node, &settings](const std::string& id,
                                           const nexigen::recorder::VideoSubscription& candidate) {
        nexigen::recorder::StorageSettings negatives = settings;
        negatives.session_root = temp_root() + "-reject";
        negatives.session_id = id;
        auto candidate_writer = nexigen::recorder::SessionWriter::create(negatives);
        if (!candidate_writer.has_value()) {
            return false;
        }
        const bool created =
            nexigen::recorder::VideoDrain::create(*node, *candidate_writer, {candidate}, 8192U)
                .has_value();
        static_cast<void>(candidate_writer->close());
        return created;
    };

    nexigen::recorder::VideoSubscription suffix_only{};
    suffix_only.service = "Nexigen/Test/";
    NX_CHECK(!reject("reject-suffix", suffix_only));

    // An unusable service name is rejected before any subscription opens.
    nexigen::recorder::VideoSubscription invalid_service{};
    invalid_service.service = "";
    NX_CHECK(!reject("reject-service", invalid_service));
    NX_CHECK(!invalid_service.to_string().empty());

    constexpr std::string_view service = "Nexigen/Test/RecdVideo";
    nexigen::recorder::VideoSubscription subscription{};
    subscription.service = std::string(service);
    auto drain = nexigen::recorder::VideoDrain::create(*node, *writer, {subscription}, 8192U);
    NX_CHECK(drain.has_value());
    if (!drain.has_value()) {
        return;
    }

    // A descriptor that is neither the frame schema nor a stream config is
    // ignored, and a stream config with the wrong encoding is counted.
    NX_CHECK(!drain->adopt_schema(
        nexigen::com::make_schema_descriptor("nexigen.other.v1", "nexigen.pod.v1", "")));
    NX_CHECK(drain->adopt_schema(nexigen::com::make_schema_descriptor(
        nexigen::com::kVideoStreamConfigTypeName, "nexigen.video.config.v1", "")));
    NX_CHECK(drain->stats().malformed_configs == 1U);

    // A valid config naming a stream that is not subscribed is unmatched.
    nexigen::com::VideoStreamConfigDescriptor other{};
    NX_CHECK(other.set_stream_name("OtherCam").has_value());
    NX_CHECK(drain->adopt_schema(nexigen::com::make_video_stream_config_descriptor(other)));
    NX_CHECK(drain->stats().unmatched_configs == 1U);
    NX_CHECK(!drain->config_announced());

    const auto name = nexigen::com::ServiceName::create("Nexigen/Test/RecdVideo");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    nexigen::com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 8192U;
    payload.type_name = nexigen::com::kVideoFrameTypeName;
    nexigen::com::PublishSubscribeOptions service_options{};
    service_options.subscriber_max_buffer_size = 8U;
    service_options.subscriber_buffer_size = 8U;
    auto publisher =
        nexigen::com::VariablePublisher<>::create(*node, *name, payload, service_options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }

    // A sample shorter than the frame header is counted and skipped.
    std::vector<std::byte> short_sample(4U);
    NX_CHECK(publisher->send_copy(short_sample).has_value());

    // A valid frame before the schema announcement extracts the fallback
    // configuration from its header.
    nexigen::com::VideoFrameHeader header{};
    header.capture_mono_ns = 2'000'000U;
    header.source_sequence = 2U;
    header.config_epoch = 7U;
    header.width = 320U;
    header.height = 240U;
    header.codec = static_cast<std::uint16_t>(nexigen::recorder::VideoCodec::H265);
    header.bitstream = static_cast<std::uint16_t>(nexigen::recorder::BitstreamFormat::AnnexB);
    std::vector<std::byte> bitstream(64U);
    for (std::size_t i = 0; i < bitstream.size(); ++i) {
        bitstream[i] = static_cast<std::byte>(0xA0U + i);
    }
    std::vector<std::byte> sample(nexigen::com::kVideoFrameHeaderBytes + bitstream.size());
    NX_CHECK(nexigen::com::write_video_frame(sample, header, bitstream).has_value());
    NX_CHECK(publisher->send_copy(sample).has_value());

    for (int attempt = 0; attempt < 200 && drain->stats().samples_received < 2U; ++attempt) {
        NX_CHECK(drain->drain());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(drain->stats().samples_received >= 2U);
    NX_CHECK(drain->stats().malformed_samples >= 1U);
    NX_CHECK(drain->stats().unannounced_frames >= 1U);
    NX_CHECK(drain->stats().config_fallbacks >= 1U);
    NX_CHECK(drain->stats().write_failures == 0U);
    NX_CHECK(!drain->schema_announced());
    NX_CHECK(!drain->config_announced());

    // The warning is printed once: a second malformed sample still counts.
    NX_CHECK(publisher->send_copy(short_sample).has_value());
    for (int attempt = 0; attempt < 200 && drain->stats().malformed_samples < 2U; ++attempt) {
        NX_CHECK(drain->drain());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(drain->stats().malformed_samples >= 2U);

    NX_CHECK(writer->close().has_value());

    // New subscriptions cannot be opened once the session is closed.
    NX_CHECK(
        !nexigen::recorder::VideoDrain::create(*node, *writer, {subscription}, 8192U).has_value());

    // A frame that arrives after the session closed is a write failure and
    // stops the drain.
    NX_CHECK(publisher->send_copy(sample).has_value());
    bool drain_ok = true;
    for (int attempt = 0; attempt < 200 && drain->stats().write_failures == 0U; ++attempt) {
        drain_ok = drain->drain();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(drain->stats().write_failures >= 1U);
    NX_CHECK(!drain_ok);
    std::filesystem::remove_all(root, error);
}

/// @brief Discovery failures: an announcement that cannot name a service and
///        one that cannot be opened are counted and skipped, not fatal.
void test_video_drain_discovery_failures() {
    const std::string root = temp_root() + "-discovery-failures";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "video-discovery-failures";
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
    auto node = nexigen::com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    // The run id is only validated when a stream is discovered, so an
    // announcement under an unusable run id is counted as malformed.
    nexigen::recorder::StorageSettings bad_settings = settings;
    bad_settings.session_id = "video-bad-run";
    auto bad_writer = nexigen::recorder::SessionWriter::create(bad_settings);
    NX_CHECK(bad_writer.has_value());
    if (!bad_writer.has_value()) {
        return;
    }
    auto bad_run = nexigen::recorder::VideoDrain::create(*node, *bad_writer, {}, 8192U, "bad run");
    NX_CHECK(bad_run.has_value());
    if (bad_run.has_value()) {
        nexigen::com::VideoStreamConfigDescriptor config{};
        NX_CHECK(config.set_stream_name("front").has_value());
        NX_CHECK(bad_run->adopt_schema(nexigen::com::make_video_stream_config_descriptor(config)));
        NX_CHECK(bad_run->stats().malformed_configs == 1U);
        NX_CHECK(bad_run->stream_count() == 0U);
    }
    NX_CHECK(bad_writer->close().has_value());
    std::filesystem::remove_all(root, error);
}

} // namespace

int main() {
    // Exercise the compiled warning sink so its one-line coverage stays with
    // the recorder contract (the header no longer calls fprintf).
    nexigen::recorder::warn_video_drain("video drain warning sink check");
    test_video_drain_roundtrip();
    test_video_drain_discovers_two_streams();
    test_video_drain_parse_edges();
    test_video_drain_discovery_failures();
    std::printf("video drain tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
