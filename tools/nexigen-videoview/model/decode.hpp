// nexigen-videoview — raw codec decode seam (change video-streams).
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <nexigen/recorder/recorder_types.hpp>

#include "decode_status.hpp"

namespace nexigen::videoview {

/// @brief Decode one raw payload into tightly packed RGB24.
///
/// The five uncompressed codecs the recorder can carry are decoded without a
/// media library. Compressed codecs (`JpegXs`, `H264`, `H265`, `Av1`) and an
/// unknown tag are rejected explicitly instead of being misinterpreted.
///
/// @param codec Declared codec tag.
/// @param source Encoded/raw payload bytes.
/// @param width Declared width in pixels.
/// @param height Declared height in pixels.
/// @param out Destination buffer, resized to `width * height * 3` on success.
/// @param max_width Largest width the caller pre-allocated for.
/// @param max_height Largest height the caller pre-allocated for.
/// @return `Ok`, or the reason decoding was refused.
[[nodiscard]] DecodeStatus
decode_raw_frame(recorder::VideoCodec codec, std::span<const std::uint8_t> source,
                 std::uint32_t width, std::uint32_t height, std::vector<std::uint8_t>& out,
                 std::uint32_t max_width = 1920U, std::uint32_t max_height = 1080U) noexcept;

} // namespace nexigen::videoview
