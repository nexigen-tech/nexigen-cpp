#pragma once

#include <memory>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/hw/can/can_driver.hpp>

namespace nexigen::hw::can {

/// @brief `CanDriver` backed by `nexigen-canvbus` over iceoryx2.
///
/// The driver subscribes to each channel's `vbus/rx` service and publishes
/// transmission requests on `vbus/tx`. It is the virtual-hardware backend used
/// by `nexigen-canrx` and `nexigen-cantx`. The runtime state and endpoint
/// plumbing are compiled in `src/hw/can/com/virtual_can_driver.cpp` so this
/// header stays a declaration surface.
class VirtualCanDriver final : public CanDriver {
public:
    /// @brief Create the transport node and wait set.
    /// @param app_id Application identity stamped on vbus publications.
    explicit VirtualCanDriver(std::string_view app_id) noexcept;

    /// @brief Stop the wait thread and release services.
    ~VirtualCanDriver() override;

    VirtualCanDriver(const VirtualCanDriver&) = delete;
    VirtualCanDriver& operator=(const VirtualCanDriver&) = delete;
    VirtualCanDriver(VirtualCanDriver&&) = delete;
    VirtualCanDriver& operator=(VirtualCanDriver&&) = delete;

    /// @brief Report virtual capabilities.
    /// @return Capabilities with all optional kinds enabled.
    [[nodiscard]] core::Result<CanDriverCapabilities> capabilities() noexcept override;

    /// @brief Open a virtual channel endpoint.
    /// @param config Channel configuration.
    /// @param sink Receiver of `vbus/rx` messages.
    /// @return OK, or a service/attach failure.
    [[nodiscard]] core::Status open_channel(const CanChannelConfig& config,
                                            ICanMessageSink& sink) noexcept override;

    /// @brief Publish a transmission request on `vbus/tx`.
    /// @param channel Channel name.
    /// @param message Message to publish.
    /// @return Publish outcome or a mapping error.
    [[nodiscard]] core::Status submit(std::string_view channel,
                                      const wire::can::CanMessage& message) noexcept override;

    /// @brief Publish a bounded batch on `vbus/tx`.
    /// @param channel Logical channel name.
    /// @param batch Validated batch envelope.
    /// @return Publish outcome or a mapping error.
    [[nodiscard]] core::Status
    submit_batch(std::string_view channel,
                 const wire::can::CanMessageBatch& batch) noexcept override;

    /// @brief Close one virtual channel endpoint.
    /// @param channel Channel name.
    /// @return OK or `NotFound`.
    [[nodiscard]] core::Status close_channel(std::string_view channel) noexcept override;

    /// @brief Current usable state.
    /// @return `true` when the node and wait set were created.
    [[nodiscard]] bool usable() const noexcept { return usable_; }

private:
    /// @brief Compiled driver state (node, wait set, endpoints, worker).
    class Impl;
    std::unique_ptr<Impl> impl_{}; ///< Owns the compiled driver state.
    bool usable_{false};           ///< Published node/wait-set readiness.
};

} // namespace nexigen::hw::can
