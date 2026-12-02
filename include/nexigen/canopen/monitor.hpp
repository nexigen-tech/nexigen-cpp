// nexigen::canopen — passive CANopen monitor.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include <nexigen/canopen/cob_id_binding.hpp>
#include <nexigen/canopen/cob_id_router.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/monitor_frame_result.hpp>
#include <nexigen/canopen/pdo_config.hpp>
#include <nexigen/canopen/pdo_config_tracker.hpp>
#include <nexigen/canopen/sdo_assembler.hpp>
#include <nexigen/hw/can/can_message.hpp>

namespace nexigen::canopen {

/// @brief Passive, single-threaded CANopen state machine.
///
/// The monitor resolves identifiers through the active bindings, assembles SDO
/// traffic, applies completed writes to the matching node's PDO configuration,
/// and reports one structured result per frame. It is transport-, thread-,
/// logger-, meter-, and tracer-free; callers own synchronization and telemetry.
class Monitor {
public:
    /// @brief Maximum bindings addressable by owner slot.
    static constexpr std::size_t max_bindings{128U};

    /// @brief Rebuild routes and per-slot configuration trackers.
    /// @param bindings Current node bindings.
    void rebuild(std::span<const CobIdBinding> bindings);

    /// @brief Consume one frame and advance protocol state.
    /// @param message Frame to process.
    /// @param now_ns Host monotonic time for SDO timeouts.
    /// @return Structured result for the frame.
    [[nodiscard]] MonitorFrameResult feed(const nexigen::hw::can::CanMessage& message,
                                          std::uint64_t now_ns) noexcept;

    /// @brief Drop SDO assemblies older than the timeout.
    /// @param now_ns Host monotonic time.
    void expire(std::uint64_t now_ns) noexcept;

    /// @brief Active routes.
    /// @return Borrowed router.
    [[nodiscard]] const CobIdRouter& router() const noexcept { return router_; }

    /// @brief Current configuration of one binding.
    /// @param slot Owner binding slot.
    /// @return Configuration, or `nullptr` when the slot has no dictionary.
    [[nodiscard]] const PdoConfig* config(std::uint16_t slot) const noexcept;

    /// @brief Number of in-flight SDO assemblies.
    /// @return Assembly count.
    [[nodiscard]] std::size_t active_assemblies() const noexcept;

    /// @brief Completed writes dropped because the fixed FIFO was full.
    /// @return Dropped count.
    [[nodiscard]] std::size_t completed_dropped() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line monitor summary.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Feed one SDO frame and apply completed writes.
    /// @param message Frame.
    /// @param route Resolved route.
    /// @param now_ns Host monotonic time.
    /// @param result Result to update.
    void handle_sdo(const nexigen::hw::can::CanMessage& message, const CobIdRoute& route,
                    std::uint64_t now_ns, MonitorFrameResult& result) noexcept;
    /// @brief Apply a COB-ID change to the router.
    /// @param channel_id Channel identity.
    /// @param slot Owner binding slot.
    /// @param node_id Node id.
    /// @param write Tracked write outcome.
    void apply_route_change(std::uint16_t channel_id, std::uint16_t slot, std::uint8_t node_id,
                            const PdoConfigWrite& write) noexcept;

    CobIdRouter router_{};                                   ///< Active routes.
    std::array<std::optional<PdoConfigTracker>, max_bindings> trackers_{}; ///< Per-slot configs.
    std::array<std::uint8_t, max_bindings> bound_nodes_{};   ///< Node id per bound slot.
    std::array<const EdsDictionary*, max_bindings> bound_dictionaries_{}; ///< Dictionary per slot.
    std::array<bool, max_bindings> bound_{};                 ///< Whether a slot is bound.
    SdoAssembler sdo_{};                                     ///< SDO assembler.
};

} // namespace nexigen::canopen
