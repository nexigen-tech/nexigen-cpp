// nexigen-videoview — live capture thread implementation (change video-streams).
#include "capture_thread.hpp"

#include <chrono>
#include <cstdio>
#include <span>
#include <utility>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/variable_subscriber.hpp>
#include <nexigen/com/video/video_frame.hpp>

#include "decode.hpp"

namespace nexigen::videoview {

LiveCaptureThread::LiveCaptureThread(FrameHandoff& handoff, CaptureConfig config)
    : handoff_(handoff), config_(std::move(config)) {
    config_codec_.store(static_cast<std::uint16_t>(config_.codec), std::memory_order_relaxed);
    config_width_.store(config_.width, std::memory_order_relaxed);
    config_height_.store(config_.height, std::memory_order_relaxed);
}

void LiveCaptureThread::update_config(recorder::VideoCodec codec, std::uint32_t width,
                                      std::uint32_t height) noexcept {
    config_codec_.store(static_cast<std::uint16_t>(codec), std::memory_order_relaxed);
    config_width_.store(width, std::memory_order_relaxed);
    config_height_.store(height, std::memory_order_relaxed);
}

LiveCaptureThread::~LiveCaptureThread() {
    stop();
}

bool LiveCaptureThread::start() {
    if (running_.exchange(true, std::memory_order_acq_rel)) {
        return true;
    }
    stop_.store(false, std::memory_order_release);
    thread_ = std::thread([this] { run(); });
    return true;
}

void LiveCaptureThread::stop() noexcept {
    stop_.store(true, std::memory_order_release);
    if (thread_.joinable()) {
        thread_.join();
    }
    running_.store(false, std::memory_order_release);
}

CaptureStats LiveCaptureThread::stats() const noexcept {
    CaptureStats snapshot{};
    snapshot.frames_received = frames_received_.load(std::memory_order_relaxed);
    snapshot.frames_decoded = frames_decoded_.load(std::memory_order_relaxed);
    snapshot.frames_dropped = handoff_.dropped();
    snapshot.decode_rejections = decode_rejections_.load(std::memory_order_relaxed);
    snapshot.transport_errors = transport_errors_.load(std::memory_order_relaxed);
    snapshot.handoff_depth = handoff_.depth();
    snapshot.last_decode_ns = last_decode_ns_.load(std::memory_order_relaxed);
    snapshot.total_decode_ns = total_decode_ns_.load(std::memory_order_relaxed);
    return snapshot;
}

void LiveCaptureThread::run() {
    auto node = nexigen::com::Node::create();
    if (!node.has_value()) {
        transport_errors_.fetch_add(1U, std::memory_order_relaxed);
        running_.store(false, std::memory_order_release);
        return;
    }
    const auto service = nexigen::com::ServiceName::create(config_.service.c_str());
    if (!service.has_value()) {
        transport_errors_.fetch_add(1U, std::memory_order_relaxed);
        running_.store(false, std::memory_order_release);
        return;
    }
    nexigen::com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = config_.max_payload_bytes;
    payload.type_name = nexigen::com::kVideoFrameTypeName;
    nexigen::com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto subscriber = nexigen::com::VariableSubscriber<>::create(*node, *service, payload, options);
    if (!subscriber.has_value()) {
        std::fprintf(stderr, "nexigen-videoview: cannot subscribe to %s\n",
                     config_.service.c_str());
        transport_errors_.fetch_add(1U, std::memory_order_relaxed);
        running_.store(false, std::memory_order_release);
        return;
    }
    DecodedFrame decoded{};
    while (!stop_.load(std::memory_order_acquire)) {
        auto received = subscriber->receive();
        if (!received.has_value()) {
            transport_errors_.fetch_add(1U, std::memory_order_relaxed);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        if (!received->has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        auto sample = std::move(**received);
        frames_received_.fetch_add(1U, std::memory_order_relaxed);
        const auto frame = nexigen::com::parse_video_frame(sample.payload());
        if (!frame.has_value()) {
            decode_rejections_.fetch_add(1U, std::memory_order_relaxed);
            continue;
        }
        process(*frame, decoded);
    }
    running_.store(false, std::memory_order_release);
}

void LiveCaptureThread::process(const com::VideoFrameView& frame, DecodedFrame& decoded) noexcept {
    const auto announced_codec =
        static_cast<recorder::VideoCodec>(config_codec_.load(std::memory_order_relaxed));
    const auto codec = frame.header.codec != 0U
                           ? static_cast<recorder::VideoCodec>(frame.header.codec)
                           : announced_codec;
    const std::uint32_t announced_width = config_width_.load(std::memory_order_relaxed);
    const std::uint32_t announced_height = config_height_.load(std::memory_order_relaxed);
    const std::uint32_t width = frame.header.width != 0U ? frame.header.width : announced_width;
    const std::uint32_t height = frame.header.height != 0U ? frame.header.height : announced_height;
    const auto bytes = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(frame.bytes.data()), frame.bytes.size());
    const auto started = std::chrono::steady_clock::now();
    const auto status = decode_raw_frame(codec, bytes, width, height, decoded.rgb, 1920U, 1080U);
    const auto elapsed =
        static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                       std::chrono::steady_clock::now() - started)
                                       .count());
    last_decode_ns_.store(elapsed, std::memory_order_relaxed);
    if (status != DecodeStatus::Ok) {
        decode_rejections_.fetch_add(1U, std::memory_order_relaxed);
        return;
    }
    decoded.width = width;
    decoded.height = height;
    decoded.capture_mono_ns = frame.header.capture_mono_ns;
    decoded.source_sequence = frame.header.source_sequence;
    decoded.config_epoch = frame.header.config_epoch;
    publish(decoded, elapsed);
}

void LiveCaptureThread::publish(const DecodedFrame& frame, std::uint64_t decode_ns) noexcept {
    handoff_.publish(frame);
    frames_decoded_.fetch_add(1U, std::memory_order_relaxed);
    total_decode_ns_.fetch_add(decode_ns, std::memory_order_relaxed);
}

} // namespace nexigen::videoview
