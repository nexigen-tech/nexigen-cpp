// nexigen::tools::bridge — publish-tick conversion and explicit gap frames.
#include "nexigen/tools/bridge/bridge_publisher.hpp"

#include <array>
#include <cstdint>
#include <format>
#include <utility>

#include <nexigen/chrono/timestamp.hpp>

namespace nexigen::tools::bridge {

BridgePublisher::BridgePublisher(metrics::Meter* host_meter, metrics::Meter* self_meter,
                                 std::uint32_t max_series, std::uint32_t publish_interval_ms,
                                 bool lifetime_stats, bool detail, std::string self_prefix) noexcept
    : catalog_(host_meter, self_meter, max_series, lifetime_stats, detail, std::move(self_prefix)),
      publish_interval_ns_(static_cast<std::uint64_t>(publish_interval_ms) * 1'000'000ULL) {}

core::Status BridgePublisher::register_self_instruments() noexcept {
    return catalog_.register_self_instruments();
}

core::Status BridgePublisher::publish_gaps(FrameSink* gap_sink, std::uint64_t fallback_start,
                                           std::uint64_t fallback_end) noexcept {
    core::Status gap_status{};
    const std::span<const PendingGap> gaps = catalog_.pending_gaps();
    if (gaps.empty()) {
        return gap_status;
    }
    if (gap_sink == nullptr || gap_sink->publish_batch == nullptr) {
        catalog_.add_self(SelfCounterId::PublishDropped, gaps.size());
        return gap_status;
    }
    constexpr std::size_t kChunkFrames = 32U;
    std::array<metrics::MetricFrame, kChunkFrames> frames{};
    std::size_t offset = 0;
    while (offset < gaps.size()) {
        std::size_t count = 0;
        while (offset < gaps.size() && count < kChunkFrames) {
            if (!catalog_.build_gap_frame(gaps[offset], fallback_start, fallback_end,
                                          frames[count])) {
                catalog_.add_self(SelfCounterId::PublishDropped);
            } else {
                ++count;
            }
            ++offset;
        }
        if (count == 0U) {
            continue;
        }
        const core::Status published = gap_sink->publish_batch(
            gap_sink->context, std::span<const metrics::MetricFrame>(frames.data(), count));
        if (!published) {
            catalog_.add_self(SelfCounterId::PublishDropped, count);
            if (gap_status.has_value()) {
                gap_status = published;
            }
        }
    }
    return gap_status;
}

core::Status BridgePublisher::publish_tick(metrics::MetricProvider& provider,
                                           FrameSink* gap_sink) noexcept {
    const core::Status collected = provider.collect_now();
    if (!collected) {
        catalog_.add_self(SelfCounterId::PublishDropped);
        return collected;
    }
    const auto now = chrono::Timestamp::now();
    const std::uint64_t now_ns = now ? now->nanoseconds() : last_publish_stamp_ns_;
    const std::uint64_t fallback_end =
        now_ns >= last_publish_stamp_ns_ ? now_ns : last_publish_stamp_ns_;
    const std::uint64_t fallback_start =
        last_publish_stamp_ns_ != 0U
            ? last_publish_stamp_ns_
            : (fallback_end > publish_interval_ns_ ? fallback_end - publish_interval_ns_ : 0U);
    const core::Status gap_status = publish_gaps(gap_sink, fallback_start, fallback_end);
    catalog_.clear_pending_gaps();
    catalog_.reset_publish_window();
    last_publish_stamp_ns_ = fallback_end;
    return gap_status;
}

std::string BridgePublisher::to_string() const {
    return "BridgePublisher(catalog=" + catalog_.to_string() +
           ", last_publish_stamp_ns=" + std::to_string(last_publish_stamp_ns_) + ")";
}

} // namespace nexigen::tools::bridge
