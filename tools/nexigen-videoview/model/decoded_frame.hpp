// nexigen-videoview — decoded RGB frame handed to the render thread.
#pragma once

#include <cstdint>
#include <vector>

namespace nexigen::videoview {

/// @brief One decoded frame in tightly packed RGB24.
struct DecodedFrame {
    std::uint32_t width{0};           ///< Frame width in pixels.
    std::uint32_t height{0};          ///< Frame height in pixels.
    std::uint64_t capture_mono_ns{0}; ///< Capture time preserved from the source.
    std::uint64_t source_sequence{0}; ///< Source sequence preserved verbatim.
    std::uint64_t config_epoch{0};    ///< Source configuration epoch.
    std::vector<std::uint8_t> rgb{};  ///< `width * height * 3` bytes.

    /// @brief Bytes needed for `width * height` RGB24.
    /// @return Buffer size, or zero when either dimension is zero.
    [[nodiscard]] std::size_t byte_size() const noexcept {
        return static_cast<std::size_t>(width) * height * 3U;
    }

    /// @brief Whether a usable RGB buffer is attached.
    /// @return `true` when width/height are set and `rgb` holds exactly that size.
    [[nodiscard]] bool valid() const noexcept {
        return width != 0U && height != 0U && rgb.size() == byte_size();
    }
};

} // namespace nexigen::videoview
