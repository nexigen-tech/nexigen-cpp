// nexigen::canopen — SDO expedited and segmented assembly.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <nlohmann/json_fwd.hpp>

#include <nexigen/canopen/sdo_event.hpp>
#include <nexigen/wire/can/can_message.hpp>

// nexigen::canopen — completed SDO write.

namespace nexigen::canopen {

/// @brief One successful SDO write observed by the assembler.
struct SdoCompletedWrite {
    std::uint16_t index{0};                ///< Object index.
    std::uint8_t subindex{0};              ///< Object subindex.
    std::array<std::uint8_t, 4096> data{}; ///< Written payload.
    std::size_t size{0};                   ///< Payload byte count.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line write summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("SdoCompletedWrite(index=0x{:04x}, sub={}, size={})", index, subindex,
                           size);
    }
};

/// @brief Free helper mirroring `SdoCompletedWrite::to_string`.
[[nodiscard]] inline std::string to_string(const SdoCompletedWrite& write) {
    return write.to_string();
}

/// @brief Serialize one completed SDO write.
void to_json(nlohmann::json& j, const SdoCompletedWrite& write);
/// @brief Parse one completed SDO write without throwing.
void from_json(const nlohmann::json& j, SdoCompletedWrite& write) noexcept;

} // namespace nexigen::canopen

namespace nexigen::canopen {

/// @brief Decodes SDO traffic and assembles segmented transfers.
///
/// One assembler and one pending write exist per node and direction, so
/// interleaved transfers never mix. Writes are reported only after the server
/// response.
class SdoAssembler {
public:
    /// @brief Assembly buffer size.
    static constexpr std::size_t max_transfer_bytes{4096U};
    /// @brief Segmented-transfer timeout.
    static constexpr std::uint64_t timeout_ns{1'000'000'000ULL};
    /// @brief Fixed completed-write FIFO depth.
    static constexpr std::size_t completed_capacity{16U};

    /// @brief Consume one SDO frame.
    /// @param message Frame.
    /// @param response Whether the frame came from `0x580 + node`.
    /// @param now_ns Host monotonic time.
    /// @param out Structured event; unchanged when the frame is not SDO.
    /// @return `true` when the frame looked like SDO traffic.
    bool feed(const nexigen::wire::can::CanMessage& message, bool response, std::uint64_t now_ns,
              SdoEvent& out) noexcept;

    /// @brief Take the next completed write.
    /// @return Completed write or `std::nullopt`.
    std::optional<SdoCompletedWrite> take_completed();

    /// @brief Drop assemblers older than the timeout.
    /// @param now_ns Host monotonic time.
    void expire(std::uint64_t now_ns) noexcept;

    /// @brief Drop every assembler, pending write and completed write.
    void reset() noexcept;

    /// @brief Number of in-flight assemblies.
    /// @return Assembly count.
    [[nodiscard]] std::size_t active_assemblies() const noexcept;

    /// @brief Completed writes dropped because the fixed FIFO was full.
    /// @return Dropped count since construction.
    [[nodiscard]] std::size_t completed_dropped() const noexcept { return completed_dropped_; }

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line assembler summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("SdoAssembler(active={}, completed={}, dropped={})", active_assemblies(),
                           completed_count_, completed_dropped_);
    }

private:
    /// @brief Segmented transfer state for one node and direction.
    struct Assembly {
        bool active{false};
        bool request{false};
        std::uint16_t index{0};
        std::uint8_t subindex{0};
        std::size_t expected{0};
        std::size_t length{0};
        std::uint64_t started{0};
        std::array<std::uint8_t, max_transfer_bytes> data{};
    };

    /// @brief Download waiting for the server response.
    struct PendingWrite {
        bool active{false};
        std::uint16_t index{0};
        std::uint8_t subindex{0};
        std::size_t length{0};
        bool complete{false};
        bool response_ok{false};
        std::array<std::uint8_t, max_transfer_bytes> data{};
    };

    /// @brief Node index from an SDO identifier.
    [[nodiscard]] static std::size_t
    node_index(const nexigen::wire::can::CanMessage& message) noexcept;
    /// @brief Append seven segment bytes.
    [[nodiscard]] bool append_segment(Assembly& assembly,
                                      const nexigen::wire::can::CanMessage& message) noexcept;
    /// @brief Emit a pending write when both data and response are complete.
    void maybe_complete(std::size_t node, SdoEvent& out);
    /// @brief Append one completed write to the fixed FIFO.
    void queue_completed(const SdoCompletedWrite& write) noexcept;
    /// @brief Handle one download request.
    void handle_request(std::size_t node, const nexigen::wire::can::CanMessage& message,
                        std::uint8_t command, SdoEvent& out, std::uint64_t now_ns);
    /// @brief Handle one download segment.
    [[nodiscard]] bool handle_download_segment(std::size_t node,
                                               const nexigen::wire::can::CanMessage& message,
                                               SdoEvent& out);
    /// @brief Handle one upload segment response.
    [[nodiscard]] bool handle_upload_segment(std::size_t node,
                                             const nexigen::wire::can::CanMessage& message,
                                             SdoEvent& out);
    /// @brief Handle one upload/segment response.
    void handle_response(std::size_t node, const nexigen::wire::can::CanMessage& message,
                         std::uint8_t command, SdoEvent& out, std::uint64_t now_ns);
    /// @brief Handle an SDO abort.
    void handle_abort(std::size_t node, const nexigen::wire::can::CanMessage& message,
                      SdoEvent& out) noexcept;

    std::array<Assembly, 128> assemblies_{};                        ///< Per-node assembly state.
    std::array<PendingWrite, 128> pending_{};                       ///< Per-node pending write.
    std::array<SdoCompletedWrite, completed_capacity> completed_{}; ///< Fixed FIFO.
    std::size_t completed_head_{0};                                 ///< Oldest completed write.
    std::size_t completed_count_{0};                                ///< Retained completed writes.
    std::size_t completed_dropped_{0};                              ///< Overflow count.
};

} // namespace nexigen::canopen
