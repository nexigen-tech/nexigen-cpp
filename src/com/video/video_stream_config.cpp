// nexigen::com — compiled video stream configuration helpers (change
// com-compiled-units, task 3.3). Cold path only; the header declares the
// surface and keeps the byte-stable layout.
#include <nexigen/com/video/video_stream_config.hpp>

#include <cstring>
#include <format>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/service_naming.hpp>

namespace nexigen::com {

Status VideoStreamConfigDescriptor::set_stream_name(std::string_view name) noexcept {
    if (!is_safe_stream_name(name) || name.size() > stream_name.size()) {
        return std::unexpected(Error::InvalidArgument);
    }
    stream_name.fill('\0');
    std::memcpy(stream_name.data(), name.data(), name.size());
    stream_name_size = static_cast<std::uint16_t>(name.size());
    return {};
}

std::string VideoStreamConfigDescriptor::to_string() const {
    return std::format("VideoStreamConfigDescriptor(stream={}, codec={}, bitstream={}, "
                       "width={}, height={}, timebase={}/{}, extradata_size={}, "
                       "config_epoch={})",
                       stream_name_view(), codec, bitstream, width, height, timebase_num,
                       timebase_den, extradata_size, config_epoch);
}

std::string to_string(const VideoStreamConfigDescriptor& config) {
    return config.to_string();
}

SchemaDescriptor
make_video_stream_config_descriptor(const VideoStreamConfigDescriptor& config) noexcept {
    const auto* bytes = reinterpret_cast<const char*>(&config);
    return make_schema_descriptor(kVideoStreamConfigTypeName, kVideoStreamConfigEncoding,
                                  std::string_view(bytes, sizeof(config)));
}

Result<VideoStreamConfigDescriptor>
parse_video_stream_config_descriptor(const SchemaDescriptor& descriptor) noexcept {
    if (descriptor.name_view() != kVideoStreamConfigTypeName ||
        descriptor.encoding_view() != kVideoStreamConfigEncoding ||
        descriptor.data_size != sizeof(VideoStreamConfigDescriptor)) {
        return std::unexpected(Error::InvalidArgument);
    }
    VideoStreamConfigDescriptor config{};
    std::memcpy(&config, descriptor.data.data(), sizeof(config));
    if (config.extradata_size > kVideoStreamConfigExtradataBytes ||
        config.stream_name_size > kVideoStreamConfigNameBytes ||
        !is_safe_stream_name(config.stream_name_view())) {
        return std::unexpected(Error::InvalidArgument);
    }
    return config;
}

void to_json(nlohmann::json& j, const VideoStreamConfigDescriptor& config) {
    j = nlohmann::json{{"stream_name", config.stream_name_view()},
                       {"codec", config.codec},
                       {"bitstream", config.bitstream},
                       {"width", config.width},
                       {"height", config.height},
                       {"timebase_num", config.timebase_num},
                       {"timebase_den", config.timebase_den},
                       {"extradata_size", config.extradata_size},
                       {"config_epoch", config.config_epoch},
                       {"extradata", config.extradata}};
}

void from_json(const nlohmann::json& j, VideoStreamConfigDescriptor& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read_uint = [&j](const char* key, auto& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_number_unsigned()) {
            out = static_cast<std::remove_reference_t<decltype(out)>>(it->get<std::uint64_t>());
        }
    };
    read_uint("codec", config.codec);
    read_uint("bitstream", config.bitstream);
    read_uint("width", config.width);
    read_uint("height", config.height);
    read_uint("timebase_num", config.timebase_num);
    read_uint("timebase_den", config.timebase_den);
    read_uint("extradata_size", config.extradata_size);
    read_uint("config_epoch", config.config_epoch);
    if (const auto it = j.find("stream_name"); it != j.end() && it->is_string()) {
        static_cast<void>(config.set_stream_name(it->get<std::string>()));
    }
    if (const auto it = j.find("extradata"); it != j.end() && it->is_array()) {
        std::size_t index = 0;
        for (const auto& element : *it) {
            if (index >= config.extradata.size()) {
                break;
            }
            if (element.is_number_unsigned()) {
                config.extradata[index] = static_cast<std::uint8_t>(element.get<unsigned>());
            }
            ++index;
        }
    }
    if (config.extradata_size > kVideoStreamConfigExtradataBytes) {
        config.extradata_size = static_cast<std::uint16_t>(kVideoStreamConfigExtradataBytes);
    }
}

} // namespace nexigen::com
