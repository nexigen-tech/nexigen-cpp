// nexigen-videoview — live capture thread (change video-streams).
#pragma once

#include <atomic>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <thread>

#include <nlohmann/json.hpp>

#include <nexigen/recorder/recorder_types.hpp>

#include "capture_stats.hpp"
#include "frame_handoff.hpp"

namespace nexigen::com {
struct VideoFrameView;
}

namespace nexigen::videoview {

/// @brief Static stream description used to open live capture.
struct CaptureConfig {
    std::string service{};                                     ///< `Nexigen/<run>/Video/<name>`.
    recorder::VideoCodec codec{recorder::VideoCodec::Unknown}; ///< Declared codec.
    recorder::BitstreamFormat bitstream{recorder::BitstreamFormat::Unknown}; ///< Framing.
    std::uint32_t width{0};                                                  ///< Declared width.
    std::uint32_t height{0};                                                 ///< Declared height.
    std::uint64_t max_payload_bytes{4ULL << 20U}; ///< Largest accepted sample.

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable stream description.
    [[nodiscard]] std::string to_string() const {
        return std::format("CaptureConfig(service={}, codec={}, bitstream={}, {}x{}, "
                           "max_payload_bytes={})",
                           service, recorder::to_string(codec), recorder::to_string(bitstream),
                           width, height, max_payload_bytes);
    }
};

/// @brief Free diagnostic mirror of `CaptureConfig::to_string`.
/// @param config Configuration to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const CaptureConfig& config) {
    return config.to_string();
}

/// @brief ADL JSON writer.
/// @param j Destination object.
/// @param config Configuration to serialize.
inline void to_json(nlohmann::json& j, const CaptureConfig& config) {
    j = nlohmann::json{
        {"service", config.service},     {"codec", config.codec},
        {"bitstream", config.bitstream}, {"width", config.width},
        {"height", config.height},       {"max_payload_bytes", config.max_payload_bytes}};
}

/// @brief Read the enum-valued capture fields, ignoring wrong types.
/// @param j Source object.
/// @param config Destination.
inline void read_capture_enums(const nlohmann::json& j, CaptureConfig& config) noexcept {
    if (const auto it = j.find("codec"); it != j.end() && it->is_string()) {
        static_cast<void>(recorder::from_string(it->get_ref<const std::string&>(), config.codec));
    }
    if (const auto it = j.find("bitstream"); it != j.end() && it->is_string()) {
        static_cast<void>(
            recorder::from_string(it->get_ref<const std::string&>(), config.bitstream));
    }
}

/// @brief Read the numeric-valued capture fields, ignoring wrong types.
/// @param j Source object.
/// @param config Destination.
inline void read_capture_sizes(const nlohmann::json& j, CaptureConfig& config) noexcept {
    if (const auto it = j.find("width"); it != j.end() && it->is_number_unsigned()) {
        config.width = it->get<std::uint32_t>();
    }
    if (const auto it = j.find("height"); it != j.end() && it->is_number_unsigned()) {
        config.height = it->get<std::uint32_t>();
    }
    if (const auto it = j.find("max_payload_bytes"); it != j.end() && it->is_number_unsigned()) {
        config.max_payload_bytes = it->get<std::uint64_t>();
    }
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source object.
/// @param config Destination; ill-typed fields remain unchanged.
inline void from_json(const nlohmann::json& j, CaptureConfig& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    if (const auto it = j.find("service"); it != j.end() && it->is_string()) {
        config.service = it->get<std::string>();
    }
    read_capture_enums(j, config);
    read_capture_sizes(j, config);
}

/// @brief Opens one `Video/<name>` service, decodes, and publishes latest frames.
class LiveCaptureThread {
public:
    /// @brief Create a stopped capture thread.
    /// @param handoff Destination hand-off owned by the caller.
    /// @param config Stream description.
    LiveCaptureThread(FrameHandoff& handoff, CaptureConfig config);

    LiveCaptureThread(const LiveCaptureThread&) = delete;
    LiveCaptureThread& operator=(const LiveCaptureThread&) = delete;
    ~LiveCaptureThread();

    /// @brief Start the transport thread.
    /// @return `true` when the thread was started.
    bool start();

    /// @brief Stop and join the transport thread.
    void stop() noexcept;

    /// @brief Whether the thread is running.
    /// @return `true` between start and stop.
    [[nodiscard]] bool running() const noexcept { return running_.load(std::memory_order_relaxed); }

    /// @brief Adopt a newly announced stream configuration.
    /// @param codec Declared codec tag.
    /// @param width Declared width.
    /// @param height Declared height.
    void update_config(recorder::VideoCodec codec, std::uint32_t width,
                       std::uint32_t height) noexcept;

    /// @brief Snapshot of the capture counters.
    /// @return Current counters.
    [[nodiscard]] CaptureStats stats() const noexcept;

    /// @brief Hand-off that receives decoded frames.
    /// @return The borrowed hand-off.
    [[nodiscard]] FrameHandoff& handoff() noexcept { return handoff_; }

private:
    /// @brief Thread body: open, receive, decode, publish.
    void run();

    /// @brief Decode one parsed sample into `decoded` and publish it.
    void process(const com::VideoFrameView& frame, DecodedFrame& decoded) noexcept;

    /// @brief Publish one decoded frame and update counters.
    void publish(const DecodedFrame& frame, std::uint64_t decode_ns) noexcept;

    FrameHandoff& handoff_; ///< Destination hand-off.
    CaptureConfig config_;  ///< Stream description.
    std::thread thread_{};  ///< Transport thread.
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
    std::atomic<std::uint64_t> frames_received_{0U};
    std::atomic<std::uint64_t> frames_decoded_{0U};
    std::atomic<std::uint64_t> decode_rejections_{0U};
    std::atomic<std::uint64_t> transport_errors_{0U};
    std::atomic<std::uint64_t> last_decode_ns_{0U};
    std::atomic<std::uint64_t> total_decode_ns_{0U};
    std::atomic<std::uint16_t> config_codec_{0U};
    std::atomic<std::uint32_t> config_width_{0U};
    std::atomic<std::uint32_t> config_height_{0U};
};

} // namespace nexigen::videoview

/// @brief `std::formatter` for `CaptureConfig`.
template <>
struct std::formatter<nexigen::videoview::CaptureConfig> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::CaptureConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
