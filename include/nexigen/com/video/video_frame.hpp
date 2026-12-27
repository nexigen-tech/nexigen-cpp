// nexigen::com — video frame payload carried as a bounded variable-size sample
// (change video-as-com-stream; spec com/publish-subscribe "Variable-size
// payload publication", spec recorder/video-storage "Run-scoped video capture").
//
// A video frame travels as one binder/sample: a fixed 48-byte header followed by
// the raw or compressed bitstream bytes. The header is the metadata the recorder
// needs to emit a `VideoFrameRef` and to reconstruct the stream configuration.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>

namespace nexigen::com {

/// @brief Producer-announced payload type name for a video frame sample.
///
/// The variable publisher/service uses this name, the producer's schema
/// descriptor announces it, and the recorder records it, so all three agree
/// (spec `com/publish-subscribe`, "Payload type name identity").
inline constexpr std::string_view kVideoFrameTypeName = "nexigen.recorder.VideoFrame";

/// @brief Size of the fixed video frame header in bytes.
///
/// The header is followed by `frame_bytes` bitstream bytes, so a sample's total
/// length is `kVideoFrameHeaderBytes + frame_bytes`.
inline constexpr std::size_t kVideoFrameHeaderBytes = 48U;

/// @brief Fixed metadata header in front of every video frame bitstream.
///
/// Carries the source capture time, source sequence, configuration epoch,
/// dimensions, and codec/bitstream tags. The tags use the numeric values of the
/// recorder's `VideoCodec` and `BitstreamFormat` enums without depending on the
/// recorder headers. The recorder writes frames verbatim; it never decodes the
/// bitstream.
///
/// @note Spec `recorder/video-storage`, requirements "Video frame references"
///       and "Capture time and source sequence preservation".
struct alignas(8) VideoFrameHeader {
    std::uint64_t capture_mono_ns{0}; ///< Source capture time, monotonic ns.
    std::uint64_t source_sequence{0}; ///< Source sequence, preserved verbatim.
    std::uint64_t config_epoch{0};    ///< Source configuration epoch.
    std::uint32_t width{0};           ///< Coded width in pixels.
    std::uint32_t height{0};          ///< Coded height in pixels.
    std::uint16_t codec{0};           ///< `VideoCodec` tag.
    std::uint16_t bitstream{0};       ///< `BitstreamFormat` tag.
    std::uint32_t frame_bytes{0};     ///< Bitstream bytes following the header.
    std::uint32_t reserved{0};        ///< Reserved; zero in v1.

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable frame-header summary.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VideoFrameHeader(capture_mono_ns={}, source_sequence={}, "
                           "config_epoch={}, width={}, height={}, codec={}, bitstream={}, "
                           "frame_bytes={})",
                           capture_mono_ns, source_sequence, config_epoch, width, height, codec,
                           bitstream, frame_bytes);
    }
};
static_assert(sizeof(VideoFrameHeader) == kVideoFrameHeaderBytes);
static_assert(alignof(VideoFrameHeader) == 8U);
static_assert(std::is_trivially_copyable_v<VideoFrameHeader>);

/// @brief Free helper mirroring `VideoFrameHeader::to_string`.
/// @param header Header to render.
/// @return The diagnostic string.
[[nodiscard]] inline std::string to_string(const VideoFrameHeader& header) {
    return header.to_string();
}

/// @brief Parsed view of one video frame sample.
///
/// `header` is copied out of the sample; `bytes` borrows the bitstream region
/// and is valid as long as the underlying sample view is.
struct VideoFrameView {
    VideoFrameHeader header{};          ///< Copied fixed header.
    std::span<const std::byte> bytes{}; ///< Borrowed bitstream bytes.
};

/// @brief Split a video frame sample into its header and bitstream bytes.
///
/// @param sample Received variable-size sample bytes.
/// @return The parsed view, or `InvalidArgument` when the sample is shorter
///         than the header or its `frame_bytes` does not match the sample
///         length.
/// @note Allocation-free; safe for the video drain hot path.
[[nodiscard]] inline Result<VideoFrameView>
parse_video_frame(std::span<const std::byte> sample) noexcept {
    if (sample.size() < kVideoFrameHeaderBytes) {
        return std::unexpected(Error::InvalidArgument);
    }
    VideoFrameHeader header{};
    std::memcpy(&header, sample.data(), sizeof(header));
    if (header.frame_bytes != sample.size() - kVideoFrameHeaderBytes) {
        return std::unexpected(Error::InvalidArgument);
    }
    return VideoFrameView{header, sample.subspan(kVideoFrameHeaderBytes, header.frame_bytes)};
}

/// @brief Total sample size in bytes for a frame header and its bitstream.
///
/// @param frame_bytes Bitstream byte count.
/// @return `kVideoFrameHeaderBytes + frame_bytes`.
[[nodiscard]] constexpr std::size_t video_frame_sample_bytes(std::size_t frame_bytes) noexcept {
    return kVideoFrameHeaderBytes + frame_bytes;
}

/// @brief Write a header and bitstream into one loaned sample buffer.
///
/// Fills `header.frame_bytes` from `frame.size()` so the sample is
/// self-describing, then copies the header and the bitstream in one pass.
///
/// @param destination Loaned sample buffer; must equal `video_frame_sample_bytes`.
/// @param header Frame metadata; `frame_bytes` is overwritten.
/// @param frame Bitstream bytes.
/// @return Empty `Status`, or `InvalidArgument` on a length mismatch.
/// @note Allocation-free; the publisher's video path uses it after `loan()`.
[[nodiscard]] inline Status write_video_frame(std::span<std::byte> destination,
                                              VideoFrameHeader header,
                                              std::span<const std::byte> frame) noexcept {
    if (destination.size() != video_frame_sample_bytes(frame.size()) ||
        frame.size() > static_cast<std::size_t>(UINT32_MAX)) {
        return std::unexpected(Error::InvalidArgument);
    }
    header.frame_bytes = static_cast<std::uint32_t>(frame.size());
    std::memcpy(destination.data(), &header, sizeof(header));
    if (!frame.empty()) {
        std::memcpy(destination.data() + kVideoFrameHeaderBytes, frame.data(), frame.size());
    }
    return {};
}

} // namespace nexigen::com

/// @brief Formats a video frame header as its diagnostic string.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <>
struct std::formatter<nexigen::com::VideoFrameHeader> : std::formatter<std::string_view> {
    /// @brief Write the header diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param header Header to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(const nexigen::com::VideoFrameHeader& header, Ctx& ctx) const {
        const std::string text = header.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

// nexigen::com — producer-announced schema for the video frame payload
// (change video-as-com-stream; spec com/publish-subscribe "Producer-announced
// payload schema" and "Payload type name identity").
//
// The descriptor names the same `kVideoFrameTypeName` the variable publisher
// uses, and its `nexigen.pod.v1` field layout is derived from
// `VideoFrameHeader`'s actual offsets so a reorder updates the descriptor.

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
