#include <nexigen/hw/can/com/virtual_can_driver.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/event_consumer.hpp>
#include <nexigen/com/event/event_consumer_set.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>

namespace nexigen::hw::can {

namespace {

using BatchEventCb =
    std::function<void(const com::EventHeader&, const wire::can::CanMessageBatch&)>;

BatchEventCb make_batch_callback(ICanMessageSink& sink, std::atomic<std::uint64_t>& lost_messages,
                                 std::uint16_t channel_id) {
    auto expected = std::make_shared<std::optional<std::uint64_t>>();
    return [&sink, &lost_messages, expected, channel_id](const com::EventHeader&,
                                                         const wire::can::CanMessageBatch& batch) {
        if (batch.channel_id != channel_id || batch.count == 0U) {
            return;
        }
        if (expected->has_value() && batch.first_sequence > **expected) {
            lost_messages.fetch_add(batch.first_sequence - **expected, std::memory_order_relaxed);
        }
        for (std::size_t index = 0; index < batch.count; ++index) {
            sink.on_message(batch.messages[index]);
        }
        *expected = batch.first_sequence + batch.count;
    };
}

} // namespace

/// @brief Compiled state behind `VirtualCanDriver`.
class VirtualCanDriver::Impl {
public:
    explicit Impl(std::string_view app_id) noexcept : app_id_(app_id) {
        auto node = com::Node::create();
        if (!node) {
            return;
        }
        node_ = std::make_unique<com::Node>(std::move(*node));
        set_.emplace(*node_);
        if (!*set_) {
            node_.reset();
            set_.reset();
            return;
        }
        worker_ = std::jthread([this](std::stop_token token) { wait_loop(token); });
    }

    ~Impl() {
        if (worker_.joinable()) {
            worker_.request_stop();
            worker_.join();
        }
        channels_.clear();
        set_.reset();
        node_.reset();
    }

    [[nodiscard]] bool usable() const noexcept { return worker_.joinable() && set_.has_value(); }

    [[nodiscard]] core::Result<CanDriverCapabilities> capabilities() noexcept {
        if (!usable()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        CanDriverCapabilities caps{};
        caps.supports_fd = true;
        caps.supports_remote = true;
        caps.hardware_timestamps = true;
        caps.hardware_sequence = true;
        caps.error_frames = true;
        caps.overload_frames = true;
        caps.heartbeats = true;
        caps.batch_submission = true;
        caps.max_channels = 16;
        return caps;
    }

    [[nodiscard]] core::Status open_channel(const CanChannelConfig& config,
                                            ICanMessageSink& sink) noexcept {
        if (!usable() || !set_.has_value()) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (core::Status valid = config.validate(); !valid) {
            return valid;
        }
        if (find(config.name) != nullptr) {
            return std::unexpected(core::ErrorCode::Conflict);
        }
        auto rx_name = vbus_rx_service(config.name);
        auto tx_name = vbus_tx_service(config.name);
        if (!rx_name || !tx_name) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        auto rx_service = com::ServiceName::create(rx_name->c_str());
        auto tx_service = com::ServiceName::create(tx_name->c_str());
        if (!rx_service || !tx_service) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        const com::ChannelConfig channel_config = batch_channel_config();
        auto rx_channel = com::EventChannel<wire::can::CanMessageBatch>::create(*node_, *rx_service,
                                                                                channel_config);
        if (!rx_channel) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        using EventCb = BatchEventCb;
        using LossCb = std::function<void(const com::LossInfo&)>;
        EventCb on_event = make_batch_callback(sink, lost_messages_, config.channel_id);
        LossCb on_loss = [](const com::LossInfo&) {};
        auto consumer = rx_channel->consumer(std::move(on_event), std::move(on_loss));
        if (!consumer) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        auto endpoint = std::make_unique<Endpoint<EventCb, LossCb>>(
            *node_, *tx_service, channel_config, app_id_, std::move(*rx_channel),
            std::move(*consumer));
        if (auto attached = set_->attach(endpoint->consumer()); !attached) {
            std::fprintf(stderr, "vcan: attach failed\n");
            return std::unexpected(core::ErrorCode::SystemError);
        }
        channels_.emplace_back(config.name, std::move(endpoint));
        return {};
    }

    [[nodiscard]] core::Status submit(std::string_view channel,
                                      const wire::can::CanMessage& message) noexcept {
        wire::can::CanMessageBatch batch{};
        batch.channel_id = message.channel_id;
        batch.count = 1U;
        batch.messages[0] = message;
        return submit_batch(channel, batch);
    }

    [[nodiscard]] core::Status submit_batch(std::string_view channel,
                                            const wire::can::CanMessageBatch& batch) noexcept {
        EndpointBase* endpoint = find(channel);
        if (endpoint == nullptr) {
            return std::unexpected(core::ErrorCode::NotFound);
        }
        if (core::Status valid = batch.validate(); !valid) {
            return valid;
        }
        auto* producer = endpoint->ensure_producer();
        if (producer == nullptr) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        const wire::can::CanMessage& first = batch.messages[0];
        if (!producer
                 ->publish(batch, wire::can::event_tx, event_time(first), hardware_metadata(first))
                 .has_value()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    [[nodiscard]] core::Status close_channel(std::string_view channel) noexcept {
        for (auto it = channels_.begin(); it != channels_.end(); ++it) {
            if (it->first != channel) {
                continue;
            }
            if (set_.has_value()) {
                static_cast<void>(set_->detach(it->second->consumer()));
            }
            channels_.erase(it);
            return {};
        }
        return std::unexpected(core::ErrorCode::NotFound);
    }

private:
    class EndpointBase {
    public:
        virtual ~EndpointBase() = default;
        [[nodiscard]] virtual com::IEventConsumer& consumer() noexcept = 0;
        [[nodiscard]] virtual com::EventProducer<wire::can::CanMessageBatch>*
        ensure_producer() noexcept = 0;
    };

    template <class OnEvent, class OnLoss> class Endpoint final : public EndpointBase {
    public:
        Endpoint(com::Node& node, com::ServiceName tx_name, com::ChannelConfig config,
                 std::string app_id, com::EventChannel<wire::can::CanMessageBatch> rx_channel,
                 com::EventConsumer<wire::can::CanMessageBatch, OnEvent, OnLoss> consumer)
            : node_(&node), tx_name_(std::move(tx_name)), config_(config),
              app_id_(std::move(app_id)), rx_channel_(std::move(rx_channel)),
              consumer_(std::move(consumer)) {}

        [[nodiscard]] com::IEventConsumer& consumer() noexcept override { return consumer_; }

        [[nodiscard]] com::EventProducer<wire::can::CanMessageBatch>*
        ensure_producer() noexcept override {
            if (producer_.has_value()) {
                return &*producer_;
            }
            auto created = com::EventProducer<wire::can::CanMessageBatch>::create(*node_, tx_name_,
                                                                                  config_, app_id_);
            if (!created.has_value()) {
                return nullptr;
            }
            producer_.emplace(std::move(*created));
            return &*producer_;
        }

    private:
        com::Node* node_{nullptr};
        com::ServiceName tx_name_;
        com::ChannelConfig config_{};
        std::string app_id_{};
        com::EventChannel<wire::can::CanMessageBatch> rx_channel_;
        com::EventConsumer<wire::can::CanMessageBatch, OnEvent, OnLoss> consumer_;
        std::optional<com::EventProducer<wire::can::CanMessageBatch>> producer_{};
    };

    void wait_loop(std::stop_token token) noexcept {
        while (!token.stop_requested()) {
            if (set_) {
                static_cast<void>(set_->wait_for(std::chrono::milliseconds{100}));
            }
        }
    }

    [[nodiscard]] EndpointBase* find(std::string_view channel) noexcept {
        for (auto& entry : channels_) {
            if (entry.first == channel) {
                return entry.second.get();
            }
        }
        return nullptr;
    }

    std::string app_id_{};
    std::unique_ptr<com::Node> node_{};
    std::optional<com::EventConsumerSet<16>> set_{};
    std::vector<std::pair<std::string, std::unique_ptr<EndpointBase>>> channels_{};
    std::atomic<std::uint64_t> lost_messages_{0};
    std::jthread worker_{};
};

VirtualCanDriver::VirtualCanDriver(std::string_view app_id) noexcept
    : impl_(std::make_unique<Impl>(app_id)), usable_(impl_->usable()) {}

VirtualCanDriver::~VirtualCanDriver() = default;

core::Result<CanDriverCapabilities> VirtualCanDriver::capabilities() noexcept {
    return impl_->capabilities();
}

core::Status VirtualCanDriver::open_channel(const CanChannelConfig& config,
                                            ICanMessageSink& sink) noexcept {
    return impl_->open_channel(config, sink);
}

core::Status VirtualCanDriver::submit(std::string_view channel,
                                      const wire::can::CanMessage& message) noexcept {
    return impl_->submit(channel, message);
}

core::Status VirtualCanDriver::submit_batch(std::string_view channel,
                                            const wire::can::CanMessageBatch& batch) noexcept {
    return impl_->submit_batch(channel, batch);
}

core::Status VirtualCanDriver::close_channel(std::string_view channel) noexcept {
    return impl_->close_channel(channel);
}

} // namespace nexigen::hw::can
