#pragma once

#include <cstdint>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/can_driver.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>

namespace nexigen::hw::can {

/// @brief Driver-to-iceoryx2 bridge for a set of channels.
///
/// The driver callback only copies into a bounded SPSC ring; one worker per
/// channel publishes from that ring. The runtime state (channels, rings,
/// trackers, workers and schema announcers) is compiled in
/// `src/hw/can/com/can_receiver.cpp` behind `Impl` so this header stays a
/// declaration surface.
class CanReceiver final : public ICanMessageSink {
public:
    /// @brief Bind a driver, transport node, configurations, and producers.
    /// @param driver Driver that must outlive the receiver.
    /// @param node Transport node used for the run-scoped schema channel; must
    ///        outlive the receiver.
    /// @param configs Channel configurations.
    /// @param producers One message producer per configuration, in the same order.
    /// @param status_producers Optional status producers in the same order.
    /// @note The receiver owns one `com::SchemaAnnouncer` for `CanMessageBatch`
    ///       and one for `CanChannelStatus`; both are no-ops when
    ///       `NEXIGEN_RUN_ID` is unset.
    CanReceiver(
        CanDriver& driver, com::Node& node, std::span<const CanChannelConfig> configs,
        std::span<com::EventProducer<wire::can::CanMessageBatch, core::NullMeter>*> producers,
        std::span<com::EventProducer<wire::can::CanChannelStatus, core::NullMeter>*>
            status_producers = {}) noexcept;

    /// @brief Release compiled state and join workers.
    ~CanReceiver() noexcept;

    CanReceiver(const CanReceiver&) = delete;
    CanReceiver& operator=(const CanReceiver&) = delete;
    CanReceiver(CanReceiver&&) = delete;
    CanReceiver& operator=(CanReceiver&&) = delete;

    /// @brief Open every channel and start one publish worker per channel.
    /// @return OK, or the first open/thread failure.
    [[nodiscard]] core::Status start() noexcept;

    /// @brief Stop workers and close every opened channel.
    void stop() noexcept;

    /// @brief Driver callback; copies into the channel ring.
    /// @param message Driver message.
    void on_message(const wire::can::CanMessage& message) noexcept override;

    /// @brief Render the receiver for cold-path diagnostics.
    /// @return Human-readable summary.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Compiled receiver state (channels, workers, counters, announcers).
    class Impl;
    std::unique_ptr<Impl> impl_{}; ///< Owns the compiled receiver state.
};

/// @brief Free helper mirroring `CanReceiver::to_string`.
/// @param receiver Receiver to render.
/// @return Human-readable summary.
[[nodiscard]] inline std::string to_string(const CanReceiver& receiver) {
    return receiver.to_string();
}

} // namespace nexigen::hw::can

/// @brief `std::formatter` for `CanReceiver`.
template <>
struct std::formatter<nexigen::hw::can::CanReceiver> : std::formatter<std::string_view> {
    /// @brief Format the receiver through `to_string`.
    /// @tparam Ctx Format context.
    /// @param receiver Receiver to render.
    /// @param ctx Context.
    /// @return Iterator past the text.
    template <class Ctx>
    auto format(const nexigen::hw::can::CanReceiver& receiver, Ctx& ctx) const {
        const std::string text = receiver.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
