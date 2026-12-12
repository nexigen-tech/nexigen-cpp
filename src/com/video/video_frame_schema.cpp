// nexigen::com — compiled video-frame schema helpers (change com-compiled-units,
// task 3.3). Cold path only.
#include <nexigen/com/video/video_frame_schema.hpp>

#include <cstddef>
#include <format>
#include <string>

namespace nexigen::com {

std::string video_frame_schema_json() {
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

SchemaDescriptor make_video_frame_schema_descriptor() noexcept {
    const std::string data = video_frame_schema_json();
    return make_schema_descriptor(kVideoFrameTypeName, "nexigen.pod.v1", data);
}

} // namespace nexigen::com
