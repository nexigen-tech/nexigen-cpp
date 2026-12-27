#include <nexigen/hw/can/com/can_transmitter.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/can_channel_tracker.hpp>
#include <nexigen/hw/can/can_driver.hpp>
#include <nexigen/hw/can/i_can_message_sink.hpp>
#include <nexigen/hw/can/can_message_ring.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
namespace nexigen::hw::can {

/// @brief Compiled state behind `CanTransmitter`.
class CanTransmitter::Impl {
public:
    struct Channel {
        CanChannelConfig config{};
        detail::CanBatchRing<16> ring{};
        com::EventProducer<wire::can::CanChannelStatus, core::NullMeter>* status_producer{nullptr};
        CanChannelTracker tracker{};
        std::uint64_t last_status_ns{0};
        std::atomic<std::uint64_t> dropped{0};
        std::atomic<std::uint64_t> rejected{0};
        std::atomic<std::uint64_t> failed{0};
        bool opened{false};
    };

    class TrackingSink final : public ICanMessageSink {
    public:
        explicit TrackingSink(Impl& owner) noexcept : owner_(&owner) {}
        void on_message(const wire::can::CanMessage& message) noexcept override;

    private:
        Impl* owner_{nullptr};
    };

    Impl(CanDriver& driver, com::Node& node, std::span<const CanChannelConfig> configs,
         std::span<com::EventProducer<wire::can::CanChannelStatus, core::NullMeter>*>
             status_producers) noexcept
        : driver_(&driver) {
        channels_.reserve(configs.size());
        for (std::size_t i = 0; i < configs.size(); ++i) {
            auto channel = std::make_unique<Channel>();
            channel->config = configs[i];
            if (i < status_producers.size()) {
                channel->status_producer = status_producers[i];
            }
            channels_.push_back(std::move(channel));
        }
        status_schema_announcer_.emplace(node, can_channel_status_schema());
    }

    core::Status start() noexcept {
        if (driver_ == nullptr) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        for (auto& channel : channels_) {
            if (const core::Status opened = driver_->open_channel(channel->config, tracking_sink_);
                !opened) {
                stop();
                return opened;
            }
            channel->opened = true;
            workers_.emplace_back(
                [this, raw = channel.get()](std::stop_token token) { submit_loop(*raw, token); });
        }
        return {};
    }

    void stop() noexcept {
        for (auto& worker : workers_) {
            worker.request_stop();
        }
        for (auto& worker : workers_) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        workers_.clear();
        if (driver_ != nullptr) {
            for (auto& channel : channels_) {
                if (channel->opened) {
                    static_cast<void>(driver_->close_channel(channel->config.name));
                    channel->opened = false;
                }
            }
        }
    }

    [[nodiscard]] Channel* find(std::string_view channel) noexcept {
        for (auto& candidate : channels_) {
            if (candidate->config.name == channel) {
                return candidate.get();
            }
        }
        return nullptr;
    }

    void on_driver_message(const wire::can::CanMessage& message) noexcept {
        for (auto& channel : channels_) {
            if (channel->config.channel_id != message.channel_id) {
                continue;
            }
            channel->tracker.observe(message);
            const bool state_changed = channel->tracker.consume_state_changed();
            const std::uint64_t now = message.hardware_timestamp_ns;
            const std::uint64_t interval = channel->config.status_interval_ns;
            if (channel->status_producer != nullptr &&
                (state_changed || interval == 0U || now - channel->last_status_ns >= interval)) {
                publish_status(*channel);
            }
            return;
        }
    }

    void publish_status(Channel& channel) noexcept {
        if (channel.status_producer == nullptr) {
            return;
        }
        const auto now = nexigen::chrono::Timestamp::now();
        const std::uint64_t timestamp = now ? now->nanoseconds() : 0U;
        channel.last_status_ns = timestamp;
        static_cast<void>(channel.status_producer->publish(
            channel.tracker.status(), wire::can::event_status,
            com::EventTime{timestamp, com::TimestampDomain::Hardware}, com::HardwareMetadata{}));
    }

    core::Status enqueue(std::string_view channel, const wire::can::CanMessage& message) noexcept {
        wire::can::CanMessageBatch packet{};
        packet.channel_id = message.channel_id;
        packet.count = 1U;
        packet.messages[0] = message;
        return enqueue_batch(channel, packet);
    }

    core::Status validate_message(Channel& channel, wire::can::CanMessage& message,
                                  std::uint64_t& fallback_ns) noexcept {
        if (const core::Status valid = message.validate(); !valid) {
            return valid;
        }
        if (message.kind == wire::can::CanMessageKind::Error ||
            message.kind == wire::can::CanMessageKind::Overload ||
            message.kind == wire::can::CanMessageKind::BusIdle) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (message.channel_id != channel.config.channel_id) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (message.kind == wire::can::CanMessageKind::FdData && !channel.config.fd_enabled) {
            return std::unexpected(core::ErrorCode::UnsupportedFormat);
        }
        if (message.hardware_timestamp_ns == 0U) {
            if (fallback_ns == 0U) {
                const auto now = nexigen::chrono::Timestamp::now();
                if (!now) {
                    return std::unexpected(core::ErrorCode::SystemError);
                }
                fallback_ns = now->nanoseconds();
            }
            message.hardware_timestamp_ns = fallback_ns;
            message.timestamp_source = wire::can::CanTimestampSource::Simulated;
        }
        if (message.origin == wire::can::CanMessageOrigin::Unknown) {
            message.origin = wire::can::CanMessageOrigin::LocalTransmit;
        }
        return {};
    }

    core::Status enqueue_batch(std::string_view channel,
                               const wire::can::CanMessageBatch& batch) noexcept {
        Channel* target = find(channel);
        if (target == nullptr) {
            return std::unexpected(core::ErrorCode::NotFound);
        }
        if (batch.count == 0U || batch.count > wire::can::CanMessageBatch::max_messages ||
            batch.reserved != 0U || batch.first_sequence > UINT64_MAX - batch.count) {
            target->rejected.fetch_add(batch.count, std::memory_order_relaxed);
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (batch.channel_id != target->config.channel_id) {
            target->rejected.fetch_add(batch.count, std::memory_order_relaxed);
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        wire::can::CanMessageBatch pending = batch;
        std::uint64_t fallback_ns = 0U;
        for (std::size_t index = 0; index < pending.count; ++index) {
            if (const core::Status valid =
                    validate_message(*target, pending.messages[index], fallback_ns);
                !valid) {
                target->rejected.fetch_add(batch.count, std::memory_order_relaxed);
                return valid;
            }
        }
        if (!target->ring.try_push(pending)) {
            target->dropped.fetch_add(batch.count, std::memory_order_relaxed);
            return std::unexpected(core::ErrorCode::BufferFull);
        }
        return {};
    }

    std::uint64_t dropped() const noexcept {
        std::uint64_t total = 0U;
        for (const auto& channel : channels_) {
            total += channel->dropped.load(std::memory_order_relaxed);
        }
        return total;
    }

    std::uint64_t rejected() const noexcept {
        std::uint64_t total = 0U;
        for (const auto& channel : channels_) {
            total += channel->rejected.load(std::memory_order_relaxed);
        }
        return total;
    }

    std::uint64_t failed() const noexcept {
        std::uint64_t total = 0U;
        for (const auto& channel : channels_) {
            total += channel->failed.load(std::memory_order_relaxed);
        }
        return total;
    }

    void submit_packet(Channel& channel, wire::can::CanMessageBatch& packet) noexcept {
        if (packet.count == 0U) {
            return;
        }
        core::Status status = core::Status{};
        if (packet.count == 1U) {
            status = driver_->submit(channel.config.name, packet.messages[0]);
            for (int attempt = 0; !status.has_value() &&
                                  (status.error() == core::ErrorCode::BufferFull ||
                                   status.error() == core::ErrorCode::SystemError) &&
                                  attempt < 8;
                 ++attempt) {
                std::this_thread::yield();
                status = driver_->submit(channel.config.name, packet.messages[0]);
            }
        } else {
            status = driver_->submit_batch(channel.config.name, packet);
        }
        if (status.has_value()) {
            submitted_.fetch_add(packet.count, std::memory_order_relaxed);
        } else {
            channel.failed.fetch_add(packet.count, std::memory_order_relaxed);
            if (status.error() == core::ErrorCode::SystemError) {
                channel.tracker.set_state(wire::can::CanChannelState::Warning);
                publish_status(channel);
            }
        }
    }

    void submit_loop(Channel& channel, std::stop_token token) noexcept {
        wire::can::CanMessageBatch packet{};
        while (!token.stop_requested()) {
            if (!channel.ring.try_pop(packet)) {
                std::this_thread::sleep_for(std::chrono::microseconds{100});
                continue;
            }
            submit_packet(channel, packet);
        }
    }

    [[nodiscard]] std::string to_string() const {
        return std::format("CanTransmitter(channels={}, submitted={})", channels_.size(),
                           submitted_.load(std::memory_order_relaxed));
    }

    CanDriver* driver_{nullptr};
    TrackingSink tracking_sink_{*this};
    std::vector<std::unique_ptr<Channel>> channels_{};
    std::vector<std::jthread> workers_{};
    std::atomic<std::uint64_t> submitted_{0};
    std::optional<com::SchemaAnnouncer>
        status_schema_announcer_{}; ///< `wire::can::CanChannelStatus` schema.
};

void CanTransmitter::Impl::TrackingSink::on_message(const wire::can::CanMessage& message) noexcept {
    owner_->on_driver_message(message);
}

CanTransmitter::CanTransmitter(
    CanDriver& driver, com::Node& node, std::span<const CanChannelConfig> configs,
    std::span<com::EventProducer<wire::can::CanChannelStatus, core::NullMeter>*>
        status_producers) noexcept
    : impl_(std::make_unique<Impl>(driver, node, configs, status_producers)) {}

CanTransmitter::~CanTransmitter() noexcept = default;

core::Status CanTransmitter::start() noexcept {
    return impl_ ? impl_->start() : std::unexpected(core::ErrorCode::NotInitialized);
}

void CanTransmitter::stop() noexcept {
    if (impl_) {
        impl_->stop();
    }
}

core::Status CanTransmitter::enqueue(std::string_view channel,
                                     const wire::can::CanMessage& message) noexcept {
    return impl_ ? impl_->enqueue(channel, message)
                 : std::unexpected(core::ErrorCode::NotInitialized);
}

core::Status CanTransmitter::enqueue_batch(std::string_view channel,
                                           const wire::can::CanMessageBatch& batch) noexcept {
    return impl_ ? impl_->enqueue_batch(channel, batch)
                 : std::unexpected(core::ErrorCode::NotInitialized);
}

std::uint64_t CanTransmitter::submitted() const noexcept {
    return impl_ ? impl_->submitted_.load(std::memory_order_relaxed) : 0U;
}

std::uint64_t CanTransmitter::dropped() const noexcept {
    return impl_ ? impl_->dropped() : 0U;
}

std::uint64_t CanTransmitter::rejected() const noexcept {
    return impl_ ? impl_->rejected() : 0U;
}

std::uint64_t CanTransmitter::failed() const noexcept {
    return impl_ ? impl_->failed() : 0U;
}

std::string CanTransmitter::to_string() const {
    return impl_ ? impl_->to_string() : "CanTransmitter(channels=0, submitted=0)";
}

} // namespace nexigen::hw::can
