// nexigen::com — producer-announced schema for the video frame payload
// (change video-as-com-stream; spec com/publish-subscribe "Producer-announced
// payload schema" and "Payload type name identity").
//
// The descriptor names the same `kVideoFrameTypeName` the variable publisher
// uses, and its `nexigen.pod.v1` field layout is derived from
// `VideoFrameHeader`'s actual offsets so a reorder updates the descriptor.
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/video/video_frame.hpp>

namespace nexigen::com {

/// @brief Field-layout JSON (`nexigen.pod.v1`) for `VideoFrameHeader`.
///
/// The offsets and element sizes come from the live type, not a hand-copied
/// table. The trailing `payload` field describes the variable bitstream bytes
/// after the header.
///
/// @return The `[...]` field-array text.
/// @note Cold path; allocates a `std::string`.
[[nodiscard]] std::string video_frame_schema_json();

/// @brief Build the schema descriptor a video producer announces.
///
/// @return A descriptor whose `name` is `kVideoFrameTypeName`, encoding
///         `nexigen.pod.v1`, and layout `video_frame_schema_json()`.
/// @note Cold path. The descriptor is bounded and never throws.
[[nodiscard]] SchemaDescriptor make_video_frame_schema_descriptor() noexcept;

} // namespace nexigen::com
