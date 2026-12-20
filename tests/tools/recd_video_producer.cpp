// Test-only video producer: announces the com video-frame schema and the named
// stream configuration on `Nexigen/<run_id>/Schema`, then publishes
// variable-size video frames on `Nexigen/<run_id>/Video/<stream_name>`, so the
// nexigen-recd video smoke test can verify that a named video stream lands in
// `.nxvid` end-to-end.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <thread>
#include <vector>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/pubsub/variable_payload_options.hpp>
#include <nexigen/com/pubsub/variable_publisher.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_frame_schema.hpp>
#include <nexigen/com/video/video_stream_config.hpp>
#include <nexigen/recorder/recorder_types.hpp>

int main() {
    using namespace nexigen;
    if (com::run_id_from_env().empty()) {
        std::fprintf(stderr, "recd-video-producer: NEXIGEN_RUN_ID must be set\n");
        return 1;
    }
    auto node = com::Node::create();
    if (!node.has_value()) {
        return 1;
    }
    com::SchemaAnnouncer frame_announcer(*node, com::make_video_frame_schema_descriptor());

    constexpr std::string_view stream_name = "cam0";
    com::VideoStreamConfigDescriptor announced{};
    if (!announced.set_stream_name(stream_name).has_value()) {
        return 1;
    }
    announced.codec = static_cast<std::uint16_t>(recorder::VideoCodec::H265);
    announced.bitstream = static_cast<std::uint16_t>(recorder::BitstreamFormat::AnnexB);
    announced.width = 640U;
    announced.height = 480U;
    announced.config_epoch = 1U;
    announced.extradata_size = 4U;
    announced.extradata[0] = 0x00U;
    announced.extradata[1] = 0x00U;
    announced.extradata[2] = 0x00U;
    announced.extradata[3] = 0x01U;
    com::SchemaAnnouncer config_announcer(*node,
                                          com::make_video_stream_config_descriptor(announced));

    const auto service = com::video_stream_service_for_env(stream_name);
    if (!service.has_value()) {
        return 1;
    }
    const auto name = com::ServiceName::create(service->c_str());
    if (!name.has_value()) {
        return 1;
    }
    com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 1U << 20U;
    payload.type_name = com::kVideoFrameTypeName;
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher = com::VariablePublisher<>::create(*node, *name, payload, options);
    if (!publisher.has_value()) {
        return 1;
    }

    std::vector<std::byte> bitstream(1024U);
    for (std::size_t i = 0; i < bitstream.size(); ++i) {
        bitstream[i] = static_cast<std::byte>(i & 0xFFU);
    }
    std::vector<std::byte> sample(com::kVideoFrameHeaderBytes + bitstream.size());

    // Let the recorder adopt the frame schema and the per-epoch configuration
    // before the first frame so extradata is available for the first frame.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(800);
    std::uint64_t sequence = 1U;
    while (std::chrono::steady_clock::now() < deadline) {
        com::VideoFrameHeader header{};
        header.capture_mono_ns = sequence * 20'000'000U;
        header.source_sequence = sequence;
        header.config_epoch = 1U;
        header.width = 640U;
        header.height = 480U;
        header.codec = static_cast<std::uint16_t>(recorder::VideoCodec::H265);
        header.bitstream = static_cast<std::uint16_t>(recorder::BitstreamFormat::AnnexB);
        if (!com::write_video_frame(sample, header, bitstream).has_value()) {
            return 1;
        }
        if (!publisher->send_copy(sample).has_value()) {
            return 1;
        }
        ++sequence;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return frame_announcer.active() && config_announcer.active() ? 0 : 1;
}
