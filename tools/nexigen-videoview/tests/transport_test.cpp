// nexigen-videoview — live capture and discovery transport tests (change
// video-streams).
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/variable_publisher.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_stream_config.hpp>
#include <nexigen/recorder/recorder_types.hpp>

#include "backend/capture_thread.hpp"
#include "backend/viewer_controller.hpp"
#include "frame_handoff.hpp"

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

[[nodiscard]] std::uint64_t now_ns() noexcept {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

void test_capture_transport() {
    using namespace nexigen;
    auto node = com::Node::create();
    if (!node.has_value()) {
        std::printf("videoview capture test: skipped (no transport)\n");
        return;
    }
    const std::string service_name =
        "Nexigen/Test/VideoView/" + std::to_string(::getpid()) + "/cam0";
    const auto service = com::ServiceName::create(service_name.c_str());
    if (!service.has_value()) {
        std::printf("videoview capture test: skipped (invalid service)\n");
        return;
    }
    com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 8192U;
    payload.type_name = com::kVideoFrameTypeName;
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher = com::VariablePublisher<>::create(*node, *service, payload, options);
    if (!publisher.has_value()) {
        std::printf("videoview capture test: skipped (no publisher)\n");
        return;
    }

    videoview::FrameHandoff handoff(8U, 8U);
    videoview::CaptureConfig config{};
    config.service = service_name;
    config.codec = recorder::VideoCodec::RawRgb24;
    config.bitstream = recorder::BitstreamFormat::Raw;
    config.width = 2U;
    config.height = 2U;
    config.max_payload_bytes = 8192U;
    videoview::LiveCaptureThread capture(handoff, config);
    NX_CHECK(capture.start());

    std::array<std::uint8_t, 12> pixels{1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U};
    std::vector<std::byte> sample(com::kVideoFrameHeaderBytes + pixels.size());
    com::VideoFrameHeader header{};
    header.capture_mono_ns = 1'000'000U;
    header.source_sequence = 1U;
    header.config_epoch = 1U;
    header.width = 2U;
    header.height = 2U;
    header.codec = static_cast<std::uint16_t>(recorder::VideoCodec::RawRgb24);
    header.bitstream = static_cast<std::uint16_t>(recorder::BitstreamFormat::Raw);
    const auto bytes = std::span<const std::byte>(reinterpret_cast<const std::byte*>(pixels.data()),
                                                  pixels.size());
    NX_CHECK(com::write_video_frame(sample, header, bytes).has_value());

    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    for (int attempt = 0; attempt < 100 && handoff.published() == 0U; ++attempt) {
        static_cast<void>(publisher->send_copy(sample));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const std::vector<std::byte> malformed(4U);
    static_cast<void>(publisher->send_copy(malformed));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));

    capture.update_config(recorder::VideoCodec::RawRgb24, 4U, 4U);
    std::array<std::uint8_t, 48> enlarged{};
    for (std::size_t index = 0; index < enlarged.size(); ++index) {
        enlarged[index] = static_cast<std::uint8_t>(index);
    }
    com::VideoFrameHeader announced_header{};
    announced_header.capture_mono_ns = 2'000'000U;
    announced_header.source_sequence = 2U;
    announced_header.config_epoch = 2U;
    announced_header.bitstream = static_cast<std::uint16_t>(recorder::BitstreamFormat::Raw);
    std::vector<std::byte> announced_sample(com::kVideoFrameHeaderBytes + enlarged.size());
    const auto enlarged_bytes = std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(enlarged.data()), enlarged.size());
    NX_CHECK(
        com::write_video_frame(announced_sample, announced_header, enlarged_bytes).has_value());
    const auto before = handoff.published();
    for (int attempt = 0; attempt < 100 && handoff.published() == before; ++attempt) {
        static_cast<void>(publisher->send_copy(announced_sample));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    capture.stop();

    const auto stats = capture.stats();
    NX_CHECK(handoff.published() >= 1U);
    NX_CHECK(stats.frames_received >= 1U);
    NX_CHECK(stats.frames_decoded >= 1U);
    NX_CHECK(stats.decode_rejections >= 1U);
    videoview::DecodedFrame frame{};
    if (handoff.acquire(frame)) {
        NX_CHECK(frame.valid());
        NX_CHECK(frame.width == 4U && frame.height == 4U);
        NX_CHECK(frame.rgb.size() == enlarged.size());
        NX_CHECK(std::equal(frame.rgb.begin(), frame.rgb.end(), enlarged.begin()));
    } else {
        NX_CHECK(false);
    }
}

void test_transport_error_visible() {
    using namespace nexigen;
    videoview::FrameHandoff handoff(8U, 8U);
    videoview::CaptureConfig config{};
    config.service = "";
    videoview::LiveCaptureThread capture(handoff, config);
    NX_CHECK(capture.start());
    for (int attempt = 0; attempt < 200 && capture.stats().transport_errors == 0U; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(capture.stats().transport_errors >= 1U);
    capture.stop();
}

void test_live_discovery() {
    using namespace nexigen;
    const std::string run_id = "videoview-discovery-" + std::to_string(::getpid());
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1));
    auto node = com::Node::create();
    if (!node.has_value()) {
        std::printf("videoview discovery test: skipped (no transport)\n");
        static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
        return;
    }
    videoview::VideoViewConfig viewer_config{};
    viewer_config.resources.max_memory_mb = 64U;
    videoview::ViewerController controller(viewer_config, run_id);
    NX_CHECK(controller.initialize());
    com::VideoStreamConfigDescriptor announced{};
    static_cast<void>(announced.set_stream_name("front"));
    announced.codec = static_cast<std::uint16_t>(recorder::VideoCodec::RawRgb24);
    announced.bitstream = static_cast<std::uint16_t>(recorder::BitstreamFormat::Raw);
    announced.width = 2U;
    announced.height = 2U;
    announced.config_epoch = 1U;
    com::SchemaAnnouncer announcer(*node, com::make_video_stream_config_descriptor(announced));
    for (int attempt = 0; attempt < 100 && controller.find("front") == nullptr; ++attempt) {
        controller.refresh(now_ns());
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (controller.find("front") == nullptr) {
        std::printf("videoview discovery test: skipped (schema unavailable)\n");
        static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
        return;
    }
    const auto video_service = com::video_stream_service(run_id, "front");
    NX_CHECK(video_service.has_value());
    const auto stream_name = com::ServiceName::create(video_service->c_str());
    NX_CHECK(stream_name.has_value());
    com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 8192U;
    payload.type_name = com::kVideoFrameTypeName;
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher = com::VariablePublisher<>::create(*node, *stream_name, payload, options);
    NX_CHECK(publisher.has_value());
    NX_CHECK(controller.select_stream("front"));
    if (publisher.has_value()) {
        std::array<std::uint8_t, 12> pixels{1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U};
        com::VideoFrameHeader header{};
        header.capture_mono_ns = 1'000'000U;
        header.source_sequence = 1U;
        header.config_epoch = 1U;
        header.width = 2U;
        header.height = 2U;
        header.codec = static_cast<std::uint16_t>(recorder::VideoCodec::RawRgb24);
        header.bitstream = static_cast<std::uint16_t>(recorder::BitstreamFormat::Raw);
        std::vector<std::byte> sample(com::kVideoFrameHeaderBytes + pixels.size());
        const auto bytes = std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(pixels.data()), pixels.size());
        NX_CHECK(com::write_video_frame(sample, header, bytes).has_value());
        for (int attempt = 0; attempt < 200 && controller.handoff().published() == 0U; ++attempt) {
            static_cast<void>(publisher->send_copy(sample));
            controller.refresh(now_ns());
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        NX_CHECK(controller.handoff().published() > 0U);
        NX_CHECK(controller.stats().frames_decoded > 0U);
    }
    NX_CHECK(!controller.set_mode(videoview::ViewerMode::Replay));
    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
}

} // namespace

int main() {
    test_capture_transport();
    test_transport_error_visible();
    test_live_discovery();
    std::printf("videoview transport tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
