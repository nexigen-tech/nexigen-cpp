// nexigen-videoview — live schema discovery implementation.
#include "live_discovery.hpp"

#include <utility>

#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/video/video_stream_config.hpp>

namespace nexigen::videoview {

LiveDiscovery::LiveDiscovery(StreamRegistry& registry, std::string run_id)
    : registry_(registry), run_id_(std::move(run_id)) {}

bool LiveDiscovery::start() {
    if (run_id_.empty()) {
        return false;
    }
    auto node = nexigen::com::Node::create();
    if (!node.has_value()) {
        ++errors_;
        return false;
    }
    node_.emplace(std::move(*node));
    const std::string service = nexigen::com::run_scoped_service("Schema", "");
    const auto name = nexigen::com::ServiceName::create(service.c_str());
    if (!name.has_value()) {
        ++errors_;
        return false;
    }
    nexigen::com::PublishSubscribeOptions options{};
    options.max_publishers = nexigen::com::kSchemaMaxPublishers;
    auto subscriber = SchemaSubscriber::create(*node_, *name, options);
    if (!subscriber.has_value()) {
        subscriber = SchemaSubscriber::create(*node_, *name);
    }
    if (!subscriber.has_value()) {
        ++errors_;
        return false;
    }
    subscriber_.emplace(std::move(*subscriber));
    return true;
}

void LiveDiscovery::poll(std::uint64_t now_ns) noexcept {
    if (!subscriber_.has_value()) {
        static_cast<void>(registry_.expire(now_ns));
        return;
    }
    while (true) {
        const auto received = subscriber_->receive();
        if (!received.has_value()) {
            ++errors_;
            break;
        }
        if (!received->has_value()) {
            break;
        }
        const auto& descriptor = (*received)->payload();
        if (descriptor.name_view() != nexigen::com::kVideoStreamConfigTypeName) {
            continue;
        }
        const auto parsed = nexigen::com::parse_video_stream_config_descriptor(descriptor);
        if (!parsed.has_value()) {
            ++malformed_;
            continue;
        }
        StreamEntry entry{};
        entry.name = std::string(parsed->stream_name_view());
        entry.kind = StreamKind::Live;
        entry.codec = static_cast<recorder::VideoCodec>(parsed->codec);
        entry.bitstream = static_cast<recorder::BitstreamFormat>(parsed->bitstream);
        entry.width = parsed->width;
        entry.height = parsed->height;
        entry.last_seen_ns = now_ns;
        static_cast<void>(registry_.add_live(entry));
    }
    static_cast<void>(registry_.expire(now_ns));
}

void LiveDiscovery::stop() noexcept {
    subscriber_.reset();
    node_.reset();
}

} // namespace nexigen::videoview
