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
[[nodiscard]] inline std::string video_frame_schema_json() {
    return std::format(
        "["
        R"({{"name":"capture_mono_ns","type":"u64","offset":{},"element_size":8,"count":1,"stride":8}},)"
        R"({{"name":"source_sequence","type":"u64","offset":{},"element_size":8,"count":1,"stride":8}},)"
        R"({{"name":"config_epoch","type":"u64","offset":{},"element_size":8,"count":1,"stride":8}},)"
        R"({{"name":"width","type":"u32","offset":{},"element_size":4,"count":1,"stride":4}},)"
        R"({{"name":"height","type":"u32","offset":{},"element_size":4,"count":1,"stride":4}},)"
        R"({{"name":"codec","type":"u16","offset":{},"element_size":2,"count":1,"stride":2}},)"
        R"({{"name":"bitstream","type":"u16","offset":{},"element_size":2,"count":1,"stride":2}},)"
        R"({{"name":"frame_bytes","type":"u32","offset":{},"element_size":4,"count":1,"stride":4}},)"
        R"({{"name":"reserved","type":"u32","offset":{},"element_size":4,"count":1,"stride":4}},)"
        R"({{"name":"payload","type":"u8[]","offset":{},"element_size":1,"count":0,"stride":1}})"
        "]",
        offsetof(VideoFrameHeader, capture_mono_ns), offsetof(VideoFrameHeader, source_sequence),
        offsetof(VideoFrameHeader, config_epoch), offsetof(VideoFrameHeader, width),
        offsetof(VideoFrameHeader, height), offsetof(VideoFrameHeader, codec),
        offsetof(VideoFrameHeader, bitstream), offsetof(VideoFrameHeader, frame_bytes),
        offsetof(VideoFrameHeader, reserved), kVideoFrameHeaderBytes);
}

/// @brief Build the schema descriptor a video producer announces.
///
/// @return A descriptor whose `name` is `kVideoFrameTypeName`, encoding
///         `nexigen.pod.v1`, and layout `video_frame_schema_json()`.
/// @note Cold path. The descriptor is bounded and never throws.
[[nodiscard]] inline SchemaDescriptor make_video_frame_schema_descriptor() noexcept {
    const std::string data = video_frame_schema_json();
    return make_schema_descriptor(kVideoFrameTypeName, "nexigen.pod.v1", data);
}

} // namespace nexigen::com
