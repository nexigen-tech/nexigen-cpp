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

/// @brief iceoryx2-to-driver bridge for a set of channels.
///
/// The queue, tracking sink, validation and submit workers live in compiled
/// state behind `Impl` in `src/hw/can/com/can_transmitter.cpp`, keeping this
/// header a declaration surface.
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

    /// @brief Release compiled state and join workers.
    ~CanTransmitter() noexcept;

    CanTransmitter(const CanTransmitter&) = delete;
    CanTransmitter& operator=(const CanTransmitter&) = delete;
    CanTransmitter(CanTransmitter&&) = delete;
    CanTransmitter& operator=(CanTransmitter&&) = delete;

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
    [[nodiscard]] std::uint64_t submitted() const noexcept;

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
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Compiled transmitter state (channels, tracking sink, workers).
    class Impl;
    std::unique_ptr<Impl> impl_{}; ///< Owns the compiled transmitter state.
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
