#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/concepts/event_payload_concept.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/hw/can/can_channel_tracker.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/can_driver.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/hw/can/com/can_channel_status_schema.hpp>
#include <nexigen/hw/can/can_message_ring.hpp>

namespace nexigen::com {
/// @brief Producer handle (defined in `com/event/event_producer.hpp`).
///
/// The transmitter only stores and forwards producer pointers, so the template
/// is forward-declared here and the producer header stays out of this closure. A
/// class-template declaration has to name the same constrained parameters as the
/// definition, and the default meter cannot be repeated, so the two-argument
/// spelling appears at the use sites below.
template <nexigen::com::concepts::EventPayload T, nexigen::core::concepts::MeterLike M>
class EventProducer;
} // namespace nexigen::com

namespace nexigen::hw::can {

/// @brief iceoryx2-to-driver bridge for a set of channels.
class CanTransmitter {
public:
    /// @brief Bind a driver, transport node, and channel configurations.
    /// @param driver Driver that must outlive the transmitter.
    /// @param node Transport node used for the run-scoped schema channel; must
    ///        outlive the transmitter.
    /// @param configs Channel configurations.
    /// @param status_producers Optional status producers aligned with `configs`.
    /// @note The transmitter owns one `com::SchemaAnnouncer` for
    ///       `CanChannelStatus`; it is a no-op when `NEXIGEN_RUN_ID` is unset.
    CanTransmitter(CanDriver& driver, com::Node& node, std::span<const CanChannelConfig> configs,
                   std::span<com::EventProducer<wire::can::CanChannelStatus, core::NullMeter>*>
                       status_producers = {}) noexcept;

    /// @brief Open every channel and start one submit worker per channel.
    /// @return OK, or the first open/thread failure.
    [[nodiscard]] core::Status start() noexcept;

    /// @brief Stop workers and close every opened channel.
    void stop() noexcept;

    /// @brief Enqueue one transmission request.
    /// @param channel Channel name.
    /// @param message Message to submit.
    /// @return OK, `NotFound`, `BufferFull`, `InvalidArgument` or `UnsupportedFormat`.
    [[nodiscard]] core::Status enqueue(std::string_view channel,
                                       const wire::can::CanMessage& message) noexcept;

    /// @brief Enqueue one complete transmission packet.
    ///
    /// Admission is all-or-nothing: every contained message is validated and
    /// normalized, or the whole packet is rejected. A dropped packet counts as
    /// `batch.count` dropped messages.
    ///
    /// @param channel Channel name.
    /// @param batch Packet to submit.
    /// @return OK, `NotFound`, `BufferFull`, `InvalidArgument` or `UnsupportedFormat`.
    [[nodiscard]] core::Status enqueue_batch(std::string_view channel,
                                             const wire::can::CanMessageBatch& batch) noexcept;

    /// @brief Total messages accepted by the driver.
    /// @return Submitted message count across all channels.
    [[nodiscard]] std::uint64_t submitted() const noexcept {
        return submitted_.load(std::memory_order_relaxed);
    }

    /// @brief Total messages dropped because a channel queue was full.
    /// @return Dropped message count across all channels.
    [[nodiscard]] std::uint64_t dropped() const noexcept;

    /// @brief Total messages rejected by validation.
    /// @return Rejected message count across all channels.
    [[nodiscard]] std::uint64_t rejected() const noexcept;

    /// @brief Total messages the driver failed to submit.
    /// @return Failed message count across all channels.
    [[nodiscard]] std::uint64_t failed() const noexcept;

    /// @brief Render the transmitter for cold-path diagnostics.
    /// @return Human-readable summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("CanTransmitter(channels={}, submitted={})", channels_.size(),
                           submitted_.load(std::memory_order_relaxed));
    }

private:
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
        explicit TrackingSink(CanTransmitter& owner) noexcept : owner_(&owner) {}
        void on_message(const wire::can::CanMessage& message) noexcept override;

    private:
        CanTransmitter* owner_{nullptr};
    };

    void on_driver_message(const wire::can::CanMessage& message) noexcept;
    void publish_status(Channel& channel) noexcept;
    [[nodiscard]] Channel* find(std::string_view channel) noexcept;

    [[nodiscard]] core::Status validate_message(Channel& channel, wire::can::CanMessage& message,
                                                std::uint64_t& fallback_ns) noexcept;
    void submit_loop(Channel& channel, std::stop_token token) noexcept;
    void submit_packet(Channel& channel, wire::can::CanMessageBatch& packet) noexcept;

    CanDriver* driver_{nullptr};
    TrackingSink tracking_sink_{*this};
    std::vector<std::unique_ptr<Channel>> channels_{};
    std::vector<std::jthread> workers_{};
    std::atomic<std::uint64_t> submitted_{0};
    std::optional<com::SchemaAnnouncer>
        status_schema_announcer_{}; ///< `wire::can::CanChannelStatus` schema.
};

/// @brief Free helper mirroring `CanTransmitter::to_string`.
/// @param transmitter Transmitter to render.
/// @return Human-readable summary.
[[nodiscard]] inline std::string to_string(const CanTransmitter& transmitter) {
    return transmitter.to_string();
}

} // namespace nexigen::hw::can

/// @brief `std::formatter` for `CanTransmitter`.
template <>
struct std::formatter<nexigen::hw::can::CanTransmitter> : std::formatter<std::string_view> {
    /// @brief Format the transmitter through `to_string`.
    /// @tparam Ctx Format context.
    /// @param transmitter Transmitter to render.
    /// @param ctx Context.
    /// @return Iterator past the text.
    template <class Ctx>
    auto format(const nexigen::hw::can::CanTransmitter& transmitter, Ctx& ctx) const {
        const std::string text = transmitter.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
