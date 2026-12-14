// nexigen::canopen::decode — CANopen presentation over the shared monitor.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include <nexigen/canopen/cob_id_route.hpp>
#include <nexigen/canopen/cob_id_router.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/monitor.hpp>
#include <nexigen/canopen/monitor_frame_result.hpp>
#include <nexigen/canopen/pdo_config.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/canopen/decode/canopen_registry.hpp>
#include <nexigen/canopen/decode/co_decoded.hpp>
#include <nexigen/canopen/decode/co_runtime.hpp>

namespace nexigen::canopen::decode {

using canopen::EdsDictionary;

/// @brief Renders CAN frames through the shared passive monitor.
class CanOpenDecoder {
public:
    /// @brief Completed SDO write a recorded frame refers to.
    ///
    /// The viewer keeps its own sparse journal and resolves the entry; the
    /// decoder only needs the written size to render the response.
    struct CompletedWrite {
        std::uint16_t index{0};   ///< Object index.
        std::uint8_t subindex{0}; ///< Object subindex.
        std::uint16_t size{0};    ///< Written byte count.

        /// @brief Cold-path diagnostic rendering.
        /// @return One-line write summary.
        [[nodiscard]] std::string to_string() const;
    };

    /// @brief Bind the presenter to the registry.
    /// @param registry Bindings.
    explicit CanOpenDecoder(CanOpenRegistry& registry);

    /// @brief Rebuild the monitor from the registry.
    void rebuild();
    /// @brief Alias for `rebuild()` kept for existing call sites.
    void sync() { rebuild(); }

    /// @brief Advance protocol state for one frame (ingest path).
    /// @param message Frame to process.
    /// @param now_ns Host monotonic time.
    /// @return Monitor result with the configuration epoch.
    canopen::MonitorFrameResult feed_frame(const nexigen::wire::can::CanMessage& message,
                                           std::uint64_t now_ns);

    /// @brief Decode one frame sequentially (feed plus render).
    /// @param message Frame to decode.
    /// @param map_epoch Mapping epoch reported by the record.
    /// @param now_ns Host monotonic time.
    /// @return Decoded presentation.
    CoDecoded decode(const nexigen::wire::can::CanMessage& message, std::uint8_t map_epoch,
                     std::uint64_t now_ns);

    /// @brief Render a recorded frame without advancing protocol state.
    /// @param message Recorded frame.
    /// @param map_epoch Mapping epoch recorded with the frame.
    /// @param write Completed write the record refers to, or `nullptr`.
    /// @return Decoded presentation.
    CoDecoded present(const nexigen::wire::can::CanMessage& message, std::uint8_t map_epoch,
                      const CompletedWrite* write);

    /// @brief Drop SDO assemblies older than the timeout.
    /// @param now_ns Host monotonic time.
    void expire(std::uint64_t now_ns) noexcept;

    /// @brief Configuration history of one binding.
    /// @param slot Registry slot.
    /// @return Runtime or `nullptr`.
    [[nodiscard]] const CoNodeRuntime* runtime(std::uint16_t slot) const noexcept;

    /// @brief Shared protocol state.
    /// @return Borrowed monitor.
    [[nodiscard]] const canopen::Monitor& monitor() const noexcept { return monitor_; }
    /// @brief Active routes.
    /// @return Borrowed router.
    [[nodiscard]] const canopen::CobIdRouter& router() const noexcept { return monitor_.router(); }

    /// @brief Colour policy.
    /// @return Current policy.
    [[nodiscard]] NodeColourMode colour_mode() const noexcept { return colour_mode_; }
    /// @brief Change the colour policy.
    /// @param mode New policy.
    void set_colour_mode(NodeColourMode mode) noexcept { colour_mode_ = mode; }
    /// @brief Colour for one decoded row.
    /// @param decoded Decoded frame.
    /// @return RGBA colour.
    [[nodiscard]] std::uint32_t colour(const CoDecoded& decoded) const noexcept;

private:
    /// @brief Create or refresh the configuration history for one slot.
    /// @return Runtime or `nullptr` when the binding has no dictionary.
    CoNodeRuntime* ensure_runtime(std::uint16_t slot);
    /// @brief Append the monitor's configuration after a change.
    /// @param slot Registry slot.
    void append_config(std::uint16_t slot);
    /// @brief Apply an NMT event to the registry bindings.
    void apply_nmt(const nexigen::wire::can::CanMessage& message,
                   const canopen::MonitorFrameResult& result) noexcept;
    /// @brief Apply a heartbeat event to the matching binding.
    void apply_heartbeat(const nexigen::wire::can::CanMessage& message,
                         const canopen::MonitorFrameResult& result, std::uint64_t now_ns) noexcept;
    /// @brief Decode a TPDO/RPDO payload.
    void decode_pdo_record(const nexigen::wire::can::CanMessage& message, CoService service,
                           std::uint8_t pdo, std::uint16_t slot, std::uint8_t epoch,
                           CoDecoded& out);
    /// @brief Render the result of a sequential monitor feed.
    void render_result(const nexigen::wire::can::CanMessage& message,
                       const canopen::MonitorFrameResult& result, CoDecoded& out);
    /// @brief Render NMT, heartbeat, EMCY, SYNC, or TIME.
    /// @return `true` when the service was handled.
    [[nodiscard]] bool render_result_stateless(const nexigen::wire::can::CanMessage& message,
                                               const canopen::MonitorFrameResult& result,
                                               CoDecoded& out);
    /// @brief Render SDO or PDO.
    void render_result_data(const nexigen::wire::can::CanMessage& message,
                            const canopen::MonitorFrameResult& result, CoDecoded& out);
    /// @brief Render one recorded frame without advancing protocol state.
    void render_presented(const canopen::CobIdRoute& route,
                          const nexigen::wire::can::CanMessage& message, std::uint8_t map_epoch,
                          const CompletedWrite* write, CoDecoded& out);
    /// @brief Render one recorded SDO frame.
    void render_presented_sdo(const canopen::CobIdRoute& route,
                              const nexigen::wire::can::CanMessage& message,
                              const CompletedWrite* write, CoDecoded& out);

    CanOpenRegistry* registry_{nullptr}; ///< Binding registry.
    canopen::Monitor monitor_{};         ///< Shared protocol state.
    std::array<std::optional<CoNodeRuntime>, CanOpenRegistry::capacity> runtimes_{};
    std::array<const EdsDictionary*, CanOpenRegistry::capacity> dictionaries_{};
    NodeColourMode colour_mode_{NodeColourMode::Node}; ///< Colour policy.
};

} // namespace nexigen::canopen::decode
