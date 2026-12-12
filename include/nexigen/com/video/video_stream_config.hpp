// nexigen::com — producer-announced video stream configuration (change
// video-as-com-stream; spec recorder/video-storage "Self-contained video codec
// configuration").
//
// A video source announces one configuration descriptor per `config_epoch` on
// the schema channel. The descriptor carries the values the recorder writes into
// `VideoStreamConfig`, including codec extradata, so a remux does not need the
// source, an encoder SDK, or an external configuration file.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>

namespace nexigen::com {

/// @brief Producer-announced payload type name for the video stream config.
inline constexpr std::string_view kVideoStreamConfigTypeName = "nexigen.recorder.VideoStreamConfig";

/// @brief Encoding tag of the raw `VideoStreamConfigDescriptor` bytes.
///
/// Version 2 adds the producer-declared `stream_name`; a v1 descriptor is
/// rejected explicitly instead of being misread.
inline constexpr std::string_view kVideoStreamConfigEncoding = "nexigen.video.config.v2";

/// @brief Capacity of `VideoStreamConfigDescriptor::stream_name`.
inline constexpr std::size_t kVideoStreamConfigNameBytes = 64U;

/// @brief Codec extradata capacity inside one config descriptor.
///
/// The descriptor must fit the schema channel's bounded `data` buffer (1024
/// bytes). The fixed fields and the bounded stream name occupy the rest, so 926
/// bytes remain for extradata.
inline constexpr std::size_t kVideoStreamConfigExtradataBytes = 926U;

/// @brief Fixed-size video stream configuration announced by a producer.
///
/// Carries the same values the recorder writes into a `VideoStreamConfig`
/// record: the producer-declared stream name, codec, bitstream format,
/// dimensions, timebase, configuration epoch, and codec extradata. The layout
/// is a byte-stable POD so it can travel inside a `SchemaDescriptor` without
/// JSON or serialization dependencies.
///
/// @note Spec `recorder/video-storage`, requirements "Video stream
///       declarations" and "Self-contained video codec configuration"; spec
///       `com/publish-subscribe`, requirement "Named video stream services".
struct alignas(8) VideoStreamConfigDescriptor {
    std::uint16_t codec{0};                                      ///< `VideoCodec` tag.
    std::uint16_t bitstream{0};                                  ///< `BitstreamFormat` tag.
    std::uint32_t width{0};                                      ///< Coded width in pixels.
    std::uint32_t height{0};                                     ///< Coded height in pixels.
    std::uint32_t timebase_num{1};                               ///< Timebase numerator.
    std::uint32_t timebase_den{1'000'000'000};                   ///< Timebase denominator (ns).
    std::uint16_t extradata_size{0};                             ///< Valid bytes in `extradata`.
    std::uint16_t stream_name_size{0};                           ///< Valid bytes in `stream_name`.
    std::uint64_t config_epoch{0};                               ///< Source configuration epoch.
    std::array<char, kVideoStreamConfigNameBytes> stream_name{}; ///< `safe_id` stream name.
    std::uint16_t reserved{0};                                   ///< Reserved; zero in v2.
    std::array<std::uint8_t, kVideoStreamConfigExtradataBytes> extradata{}; ///< Codec extradata.

    /// @brief Borrow the stream name as a view.
    /// @return Text up to `stream_name_size`, clamped to the array capacity.
    [[nodiscard]] std::string_view stream_name_view() const noexcept {
        const std::size_t size =
            stream_name_size < stream_name.size() ? stream_name_size : stream_name.size();
        return std::string_view(stream_name.data(), size);
    }

    /// @brief Copy a `safe_id` stream name into the bounded array.
    ///
    /// @param name Stream name to store.
    /// @return `Ok`, or `Error::InvalidArgument` when the name is not a valid
    ///         `safe_id` or does not fit the descriptor's bound.
    /// @note Defined in `src/com/video/video_stream_config.cpp`.
    [[nodiscard]] Status set_stream_name(std::string_view name) noexcept;

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable configuration summary.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    ///       Defined in `src/com/video/video_stream_config.cpp`.
    [[nodiscard]] std::string to_string() const;
};
static_assert(sizeof(VideoStreamConfigDescriptor) == kSchemaDescriptorDataBytes);
static_assert(alignof(VideoStreamConfigDescriptor) == 8U);
static_assert(std::is_trivially_copyable_v<VideoStreamConfigDescriptor>);

/// @brief Free helper mirroring `VideoStreamConfigDescriptor::to_string`.
/// @param config Configuration to render.
/// @return The diagnostic string.
/// @note Defined in `src/com/video/video_stream_config.cpp`.
[[nodiscard]] std::string to_string(const VideoStreamConfigDescriptor& config);

/// @brief Build the schema descriptor a producer announces per `config_epoch`.
///
/// @param config Configuration values, including codec extradata.
/// @return A descriptor named `kVideoStreamConfigTypeName` with the raw
///         configuration bytes as its document.
/// @note Cold path. The descriptor is bounded and never throws. Defined in
///       `src/com/video/video_stream_config.cpp`.
[[nodiscard]] SchemaDescriptor
make_video_stream_config_descriptor(const VideoStreamConfigDescriptor& config) noexcept;

/// @brief Parse and validate a producer-announced video stream configuration.
///
/// @param descriptor Descriptor received on the schema channel.
/// @return The parsed configuration, or `InvalidArgument` when the name,
///         encoding, or document size does not match the video config contract.
/// @note Allocation-free; safe on the recorder's cold schema path. Defined in
///       `src/com/video/video_stream_config.cpp`.
[[nodiscard]] Result<VideoStreamConfigDescriptor>
parse_video_stream_config_descriptor(const SchemaDescriptor& descriptor) noexcept;

/// @brief Serialize a video stream configuration to diagnostic JSON.
/// @param j Destination JSON object.
/// @param config Configuration to serialize.
/// @note Mandate 10; defined in `src/com/video/video_stream_config.cpp`.
void to_json(nlohmann::json& j, const VideoStreamConfigDescriptor& config);

/// @brief Parse a video stream configuration from JSON, non-throwing.
///
/// Wrong-typed fields are ignored and leave the target unchanged.
/// @param j Source JSON object.
/// @param config Destination configuration.
/// @note Mandate 10; defined in `src/com/video/video_stream_config.cpp`.
void from_json(const nlohmann::json& j, VideoStreamConfigDescriptor& config) noexcept;

} // namespace nexigen::com

/// @brief Formats a video stream configuration as its diagnostic string.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <>
struct std::formatter<nexigen::com::VideoStreamConfigDescriptor>
    : std::formatter<std::string_view> {
    /// @brief Write the configuration diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param config Configuration to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::VideoStreamConfigDescriptor& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
