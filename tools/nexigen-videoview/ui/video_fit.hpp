// nexigen-videoview — aspect-fit geometry (change video-streams).
#pragma once

#include <algorithm>
#include <cstdint>

namespace nexigen::videoview {

/// @brief One aspect-fit destination rectangle.
struct FitRect {
    float x{0.0F};      ///< Left offset inside the content area.
    float y{0.0F};      ///< Top offset inside the content area.
    float width{0.0F};  ///< Scaled width.
    float height{0.0F}; ///< Scaled height.
};

/// @brief Letterbox/pillarbox a frame into a content area without distortion.
/// @param content_width Available width.
/// @param content_height Available height.
/// @param frame_width Frame width in pixels.
/// @param frame_height Frame height in pixels.
/// @return The centred destination rectangle.
[[nodiscard]] inline FitRect aspect_fit(float content_width, float content_height,
                                        std::uint32_t frame_width,
                                        std::uint32_t frame_height) noexcept {
    if (content_width <= 0.0F || content_height <= 0.0F || frame_width == 0U ||
        frame_height == 0U) {
        return {};
    }
    const float scale = std::min(content_width / static_cast<float>(frame_width),
                                 content_height / static_cast<float>(frame_height));
    const float width = static_cast<float>(frame_width) * scale;
    const float height = static_cast<float>(frame_height) * scale;
    return FitRect{(content_width - width) * 0.5F, (content_height - height) * 0.5F, width, height};
}

} // namespace nexigen::videoview
