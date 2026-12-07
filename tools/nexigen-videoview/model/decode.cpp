// nexigen-videoview — raw codec decode implementation (change video-streams).
#include "decode.hpp"

#include <algorithm>
#include <cstddef>

namespace nexigen::videoview {

namespace {

using recorder::VideoCodec;

[[nodiscard]] std::uint8_t clamp_byte(int value) noexcept {
    return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
}

[[nodiscard]] DecodeStatus decode_rgb24(std::span<const std::uint8_t> source,
                                        std::vector<std::uint8_t>& out) noexcept {
    out.assign(source.begin(), source.end());
    return DecodeStatus::Ok;
}

[[nodiscard]] DecodeStatus decode_bgr24(std::span<const std::uint8_t> source,
                                        std::vector<std::uint8_t>& out) noexcept {
    out.resize(source.size());
    for (std::size_t i = 0; i + 2U < source.size(); i += 3U) {
        out[i] = source[i + 2U];
        out[i + 1U] = source[i + 1U];
        out[i + 2U] = source[i];
    }
    return DecodeStatus::Ok;
}

/// @brief Convert one limited-range YUV triplet to RGB.
void yuv_to_rgb(std::uint8_t y, std::uint8_t u, std::uint8_t v, std::uint8_t* rgb) noexcept {
    const int c = static_cast<int>(y) - 16;
    const int d = static_cast<int>(u) - 128;
    const int e = static_cast<int>(v) - 128;
    const int r = (298 * c + 409 * e + 128) >> 8;
    const int g = (298 * c - 100 * d - 208 * e + 128) >> 8;
    const int b = (298 * c + 516 * d + 128) >> 8;
    rgb[0] = clamp_byte(r);
    rgb[1] = clamp_byte(g);
    rgb[2] = clamp_byte(b);
}

[[nodiscard]] DecodeStatus decode_yuv420p(std::span<const std::uint8_t> source, std::uint32_t width,
                                          std::uint32_t height,
                                          std::vector<std::uint8_t>& out) noexcept {
    const std::size_t luma = static_cast<std::size_t>(width) * height;
    const std::size_t chroma = luma / 4U;
    const auto* y_plane = source.data();
    const auto* u_plane = source.data() + luma;
    const auto* v_plane = u_plane + chroma;
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t chroma_index =
                static_cast<std::size_t>(y / 2U) * (width / 2U) + (x / 2U);
            yuv_to_rgb(y_plane[static_cast<std::size_t>(y) * width + x], u_plane[chroma_index],
                       v_plane[chroma_index],
                       out.data() + (static_cast<std::size_t>(y) * width + x) * 3U);
        }
    }
    return DecodeStatus::Ok;
}

[[nodiscard]] DecodeStatus decode_nv12(std::span<const std::uint8_t> source, std::uint32_t width,
                                       std::uint32_t height,
                                       std::vector<std::uint8_t>& out) noexcept {
    const std::size_t luma = static_cast<std::size_t>(width) * height;
    const auto* y_plane = source.data();
    const auto* uv_plane = source.data() + luma;
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t uv_index = static_cast<std::size_t>(y / 2U) * width + (x / 2U) * 2U;
            yuv_to_rgb(y_plane[static_cast<std::size_t>(y) * width + x], uv_plane[uv_index],
                       uv_plane[uv_index + 1U],
                       out.data() + (static_cast<std::size_t>(y) * width + x) * 3U);
        }
    }
    return DecodeStatus::Ok;
}

/// @brief Channel index of one RGGB Bayer sample (0=R, 1=G, 2=B).
[[nodiscard]] int bayer_channel(std::uint32_t x, std::uint32_t y) noexcept {
    const bool even_x = (x & 1U) == 0U;
    const bool even_y = (y & 1U) == 0U;
    if (even_y) {
        return even_x ? 0 : 1;
    }
    return even_x ? 1 : 2;
}

[[nodiscard]] std::uint8_t bayer_sample(std::span<const std::uint8_t> source, std::uint32_t width,
                                        std::uint32_t height, int x, int y) noexcept {
    const int clamped_x = std::clamp(x, 0, static_cast<int>(width) - 1);
    const int clamped_y = std::clamp(y, 0, static_cast<int>(height) - 1);
    return source[static_cast<std::size_t>(clamped_y) * width +
                  static_cast<std::size_t>(clamped_x)];
}

/// @brief Bilinear average of the neighbours carrying `channel`.
[[nodiscard]] int bayer_neighbour_average(std::span<const std::uint8_t> source, std::uint32_t width,
                                          std::uint32_t height, std::uint32_t x, std::uint32_t y,
                                          int channel) noexcept {
    int sum = 0;
    int count = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) {
                continue;
            }
            const int nx = static_cast<int>(x) + dx;
            const int ny = static_cast<int>(y) + dy;
            if (nx < 0 || ny < 0 || nx >= static_cast<int>(width) ||
                ny >= static_cast<int>(height)) {
                continue;
            }
            if (bayer_channel(static_cast<std::uint32_t>(nx), static_cast<std::uint32_t>(ny)) ==
                channel) {
                sum += bayer_sample(source, width, height, nx, ny);
                ++count;
            }
        }
    }
    return count == 0
               ? bayer_sample(source, width, height, static_cast<int>(x), static_cast<int>(y))
               : sum / count;
}

[[nodiscard]] DecodeStatus decode_bayer8(std::span<const std::uint8_t> source, std::uint32_t width,
                                         std::uint32_t height,
                                         std::vector<std::uint8_t>& out) noexcept {
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const int native = bayer_channel(x, y);
            const std::size_t index = (static_cast<std::size_t>(y) * width + x) * 3U;
            for (int channel = 0; channel < 3; ++channel) {
                out[index + static_cast<std::size_t>(channel)] =
                    channel == native ? bayer_sample(source, width, height, static_cast<int>(x),
                                                     static_cast<int>(y))
                                      : static_cast<std::uint8_t>(bayer_neighbour_average(
                                            source, width, height, x, y, channel));
            }
        }
    }
    return DecodeStatus::Ok;
}

[[nodiscard]] bool supported(recorder::VideoCodec codec) noexcept {
    switch (codec) {
        case VideoCodec::RawRgb24:
        case VideoCodec::RawBgr24:
        case VideoCodec::RawNv12:
        case VideoCodec::RawYuv420p:
        case VideoCodec::RawBayer8:  return true;
        default:                     return false;
    }
}

[[nodiscard]] std::size_t expected_bytes(recorder::VideoCodec codec, std::uint32_t width,
                                         std::uint32_t height) noexcept {
    const std::size_t pixels = static_cast<std::size_t>(width) * height;
    switch (codec) {
        case VideoCodec::RawRgb24:
        case VideoCodec::RawBgr24:   return pixels * 3U;
        case VideoCodec::RawNv12:
        case VideoCodec::RawYuv420p: return pixels + pixels / 2U;
        case VideoCodec::RawBayer8:  return pixels;
        default:                     return 0U;
    }
}

} // namespace

DecodeStatus decode_raw_frame(recorder::VideoCodec codec, std::span<const std::uint8_t> source,
                              std::uint32_t width, std::uint32_t height,
                              std::vector<std::uint8_t>& out, std::uint32_t max_width,
                              std::uint32_t max_height) noexcept {
    if (!supported(codec)) {
        return DecodeStatus::UnsupportedCodec;
    }
    if (width == 0U || height == 0U) {
        return DecodeStatus::InvalidPayload;
    }
    if (width > max_width || height > max_height) {
        return DecodeStatus::FrameTooLarge;
    }
    if (source.size() < expected_bytes(codec, width, height)) {
        return DecodeStatus::InvalidPayload;
    }
    out.resize(static_cast<std::size_t>(width) * height * 3U);
    if (codec == VideoCodec::RawRgb24) {
        return decode_rgb24(source.first(out.size()), out);
    }
    if (codec == VideoCodec::RawBgr24) {
        return decode_bgr24(source.first(out.size()), out);
    }
    if (codec == VideoCodec::RawNv12) {
        return decode_nv12(source, width, height, out);
    }
    if (codec == VideoCodec::RawYuv420p) {
        return decode_yuv420p(source, width, height, out);
    }
    return decode_bayer8(source, width, height, out);
}

} // namespace nexigen::videoview
