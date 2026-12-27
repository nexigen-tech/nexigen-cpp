// nexigen-recd — video drain path (change video-as-com-stream; spec
// recorder/video-storage "Run-scoped video capture"; change video-streams).
//
// Subscribes to named video streams, parses each sample's fixed
// `com::VideoFrameHeader`, and writes the bitstream bytes into `.nxvid` through
// `SessionWriter::append_video`. A run-scoped drain discovers the streams from
// the producer-announced `VideoStreamConfig` descriptors and opens
// `Nexigen/<run_id>/Video/<stream_name>` on demand; a configured subscription
// list remains supported for explicit topics.
#pragma once

#include <algorithm>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/pubsub/variable_subscriber.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_stream_config.hpp>
#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/wire_types.hpp>

// nexigen-recd — one configured video topic subscription (change
// video-as-com-stream; spec recorder/video-storage "Run-scoped video capture").

namespace nexigen::recorder {

/// @brief One configured video topic subscription.
struct VideoSubscription {
    std::string service{}; ///< iceoryx2 service name of the video topic.
    bool raw{false};       ///< Informational: source carries raw frames.

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable subscription summary.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VideoSubscription(service={}, raw={})", service, raw);
    }
};

/// @brief Free helper mirroring `VideoSubscription::to_string`.
/// @param subscription Subscription to render.
/// @return The diagnostic string.
[[nodiscard]] inline std::string to_string(const VideoSubscription& subscription) {
    return subscription.to_string();
}

} // namespace nexigen::recorder

// nexigen-recd — video drain counters (change video-as-com-stream; spec
// recorder/video-storage "Run-scoped video capture").

namespace nexigen::recorder {

/// @brief Counters for the video drain path.
///
/// Diagnostic only; the drain is single-threaded, so the counters are plain
/// integers. `config_fallbacks` counts epochs written without a matching
/// producer-announced `VideoStreamConfig` descriptor.
struct VideoDrainStats {
    std::uint64_t samples_received{0};   ///< Video samples pulled from the transport.
    std::uint64_t malformed_samples{0};  ///< Samples rejected by `parse_video_frame`.
    std::uint64_t malformed_configs{0};  ///< Rejected `VideoStreamConfig` descriptors.
    std::uint64_t unannounced_frames{0}; ///< Frames seen before the frame schema arrived.
    std::uint64_t config_fallbacks{0};   ///< Epochs configured from the frame header only.
    std::uint64_t write_failures{0};     ///< `append_video` rejections.
    std::uint64_t discovery_failures{0}; ///< Announced streams that could not be opened.
    std::uint64_t unmatched_configs{0};  ///< Configs naming a stream not subscribed.

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable counter summary.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VideoDrainStats(samples={}, malformed={}, malformed_configs={}, "
                           "unannounced={}, config_fallbacks={}, write_failures={}, "
                           "discovery_failures={}, unmatched_configs={})",
                           samples_received, malformed_samples, malformed_configs,
                           unannounced_frames, config_fallbacks, write_failures, discovery_failures,
                           unmatched_configs);
    }
};

/// @brief Free helper mirroring `VideoDrainStats::to_string`.
/// @param stats Counters to render.
/// @return The diagnostic string.
[[nodiscard]] inline std::string to_string(const VideoDrainStats& stats) {
    return stats.to_string();
}

} // namespace nexigen::recorder

/// @brief Formats video drain counters as their diagnostic string.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <>
struct std::formatter<nexigen::recorder::VideoDrainStats> : std::formatter<std::string_view> {
    /// @brief Write the counter diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param stats Counters to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::recorder::VideoDrainStats& stats, Ctx& ctx) const {
        const std::string text = stats.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

namespace nexigen::recorder {

/// @internal
/// @brief Emit one video-drain diagnostic from a compiled unit.
///
/// Cold-path warning sink: the recorder daemon owns the process's stderr
/// policy; a header must not print (spec `app/compile-surface`, requirement
/// "Library headers do not write to stderr"). Defined in
/// `src/recorder/video_drain_warning.cpp`. Not advertised public API.
///
/// @param text Message body.
[[maybe_unused]] void warn_video_drain(const char* text) noexcept;

/// @brief Drains named video topics into one session's `.nxvid`.
///
/// Construction is cold-path: it embeds the video frame schema, opens one
/// variable-size subscriber per configured topic (or, in discovery mode, opens
/// one per announced `Video/<name>` stream), and declares one video channel per
/// stream. `drain()` is the polling path used by the daemon's wait-set loop; it
/// never allocates per frame beyond the pre-declared channel state.
///
/// @note Spec `recorder/video-storage`, requirement "Run-scoped video capture";
///       spec `com/publish-subscribe`, requirement "Named video stream
///       services".
class VideoDrain {
public:
    /// @brief Session-scoped schema id for the video frame payload.
    ///
    /// Built-in recorder schemas occupy 1..7; the daemon's event schemas start
    /// at 100, so 8 is reserved for the com video-frame contract.
    inline static constexpr std::uint32_t kVideoFrameSchemaId = 8U;

    /// @brief Open the configured video topics and declare their channels.
    ///
    /// When `discovery_run_id` is non-empty, the configured list is ignored and
    /// streams are opened as their `VideoStreamConfig` announcements arrive.
    ///
    /// @param node Transport node that outlives the drain.
    /// @param writer Session writer that outlives the drain.
    /// @param subscriptions Configured video topics (explicit mode).
    /// @param max_payload_bytes Largest accepted video sample (header + bytes).
    /// @param discovery_run_id Run id for schema-driven discovery, or empty.
    /// @return The drain, or `std::nullopt` when a topic cannot be opened or
    ///         its channel cannot be declared.
    [[nodiscard]] static std::optional<VideoDrain>
    create(com::Node& node, SessionWriter& writer,
           const std::vector<VideoSubscription>& subscriptions, std::uint64_t max_payload_bytes,
           std::string_view discovery_run_id = {}) {
        VideoDrain drain{node, writer, max_payload_bytes};
        if (!drain.declare_schema()) {
            return std::nullopt;
        }
        if (!discovery_run_id.empty()) {
            drain.discovery_run_id_ = std::string(discovery_run_id);
            return drain;
        }
        drain.streams_.reserve(subscriptions.size());
        for (const auto& subscription : subscriptions) {
            if (!drain.open_stream(subscription.service, stream_name_of(subscription.service))) {
                return std::nullopt;
            }
        }
        return drain;
    }

    VideoDrain(const VideoDrain&) = delete;
    VideoDrain& operator=(const VideoDrain&) = delete;
    VideoDrain(VideoDrain&&) noexcept = default;
    VideoDrain& operator=(VideoDrain&&) noexcept = delete;

    /// @brief Adopt a producer-announced video schema descriptor.
    ///
    /// The daemon calls this when the schema channel delivers a video
    /// descriptor. Both the frame payload schema and the per-epoch stream
    /// configuration are accepted; other descriptors are ignored. In discovery
    /// mode a configuration for an unknown named stream opens its
    /// `Nexigen/<run_id>/Video/<stream_name>` subscription.
    ///
    /// @param descriptor Announced payload descriptor.
    /// @return `true` when it names the video frame or video configuration.
    bool adopt_schema(const com::SchemaDescriptor& descriptor) {
        if (descriptor.name_view() == com::kVideoFrameTypeName) {
            announced_ = true;
            return true;
        }
        if (descriptor.name_view() != com::kVideoStreamConfigTypeName) {
            return false;
        }
        auto parsed = com::parse_video_stream_config_descriptor(descriptor);
        if (!parsed.has_value()) {
            ++stats_.malformed_configs;
            warn_once(warned_malformed_config_, "malformed VideoStreamConfig descriptor skipped");
            return true;
        }
        const std::string stream_name(parsed->stream_name_view());
        Stream* stream = find_stream(stream_name);
        if (stream == nullptr && !discovery_run_id_.empty()) {
            const auto service = com::video_stream_service(discovery_run_id_, stream_name);
            if (!service.has_value()) {
                ++stats_.malformed_configs;
                warn_once(warned_malformed_config_,
                          "VideoStreamConfig names an invalid stream service");
                return true;
            }
            if (!open_stream(*service, stream_name)) {
                ++stats_.discovery_failures;
                warn_once(warned_discovery_, "cannot open an announced Video/<name> service");
                return true;
            }
            stream = &streams_.back();
        }
        if (stream == nullptr) {
            // Explicit mode may have one unnamed topic: the first announcement
            // binds to it when names cannot be matched.
            if (streams_.size() == 1U && streams_.front().stream_name.empty()) {
                stream = &streams_.front();
                stream->stream_name = stream_name;
            } else {
                ++stats_.unmatched_configs;
                return true;
            }
        }
        stream->announced_config = *parsed;
        return true;
    }

    /// @brief Drain every queued video sample from every subscribed topic.
    ///
    /// @return `false` only when a sample cannot be written into the session;
    ///         malformed samples are counted and skipped and do not stop the
    ///         drain.
    bool drain() {
        bool ok = true;
        for (auto& stream : streams_) {
            if (!stream.subscriber.has_value()) {
                continue;
            }
            while (true) {
                auto received = stream.subscriber->receive();
                if (!received.has_value()) {
                    ok = false;
                    break;
                }
                auto& pending = *received;
                if (!pending.has_value()) {
                    break;
                }
                auto sample = std::move(*pending);
                ++stats_.samples_received;
                const auto frame = com::parse_video_frame(sample.payload());
                if (!frame.has_value()) {
                    ++stats_.malformed_samples;
                    warn_once(warned_malformed_,
                              "malformed video sample skipped (header/frame_bytes mismatch)");
                    continue;
                }
                if (!announced_) {
                    ++stats_.unannounced_frames;
                    warn_once(warned_frame_schema_,
                              "video frame received before the frame schema announcement");
                }
                if (!write(stream, *frame)) {
                    ++stats_.write_failures;
                    ok = false;
                }
            }
        }
        return ok;
    }

    /// @brief Whether the producer-announced video frame schema was adopted.
    /// @return `true` once the expected frame descriptor arrived.
    [[nodiscard]] bool schema_announced() const noexcept { return announced_; }

    /// @brief Whether any producer-announced stream configuration was adopted.
    /// @return `true` once a valid `VideoStreamConfig` descriptor arrived.
    [[nodiscard]] bool config_announced() const noexcept {
        return std::any_of(streams_.begin(), streams_.end(), [](const Stream& stream) {
            return stream.announced_config.has_value();
        });
    }

    /// @brief Drain counters.
    /// @return Current diagnostic counters.
    [[nodiscard]] const VideoDrainStats& stats() const noexcept { return stats_; }

    /// @brief Number of subscribed video streams.
    /// @return Stream count.
    [[nodiscard]] std::size_t stream_count() const noexcept { return streams_.size(); }

    /// @brief Render the cold-path diagnostic string.
    /// @return `VideoDrain(streams=..., announced=..., config=..., stats=...)`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VideoDrain(streams={}, announced={}, config={}, stats={})",
                           streams_.size(), announced_, config_announced(), stats_.to_string());
    }

private:
    /// @brief One subscribed topic and its session state.
    struct Stream {
        std::optional<com::VariableSubscriber<>> subscriber{}; ///< Variable subscription.
        std::string service{};                                 ///< Full service name.
        std::string stream_name{};                             ///< Declared stream name.
        std::uint32_t channel{0};                              ///< Declared video channel id.
        std::uint64_t last_epoch{std::numeric_limits<std::uint64_t>::max()};
        VideoStreamConfig config{}; ///< Configuration derived for `last_epoch`.
        std::optional<com::VideoStreamConfigDescriptor> announced_config{}; ///< Latest declaration.
    };

    VideoDrain(com::Node& node, SessionWriter& writer, std::uint64_t max_payload_bytes) noexcept
        : node_(&node), writer_(writer), max_payload_bytes_(max_payload_bytes) {}

    /// @brief Derive the stream name from a service path suffix.
    /// @param service Full `Nexigen/<run>/Video/<name>` service name.
    /// @return Text after the final '/', or the whole service when unsuffixed.
    [[nodiscard]] static std::string stream_name_of(std::string_view service) {
        const auto slash = service.find_last_of('/');
        return slash == std::string_view::npos ? std::string(service)
                                               : std::string(service.substr(slash + 1U));
    }

    /// @brief Find a subscribed stream by its declared name.
    /// @param stream_name Declared stream name.
    /// @return The matching stream, or `nullptr`.
    [[nodiscard]] Stream* find_stream(std::string_view stream_name) noexcept {
        for (auto& stream : streams_) {
            if (stream.stream_name == stream_name) {
                return &stream;
            }
        }
        return nullptr;
    }

    /// @brief Open one service and declare its video channel.
    /// @param service Full service name.
    /// @param stream_name Declared stream name.
    /// @return `true` when both the subscription and the channel exist.
    bool open_stream(std::string_view service, std::string_view stream_name) {
        if (stream_name.empty()) {
            return false;
        }
        const auto name = com::ServiceName::create(std::string(service).c_str());
        if (!name.has_value()) {
            return false;
        }
        const auto channel = writer_.declare_channel(std::string(service), kVideoFrameSchemaId,
                                                     DatasetKind::Video, "nexigen.pod");
        if (!channel.has_value()) {
            return false;
        }
        com::VariablePayloadOptions payload{};
        payload.max_payload_bytes = max_payload_bytes_;
        payload.type_name = com::kVideoFrameTypeName;
        com::PublishSubscribeOptions service_options{};
        service_options.subscriber_max_buffer_size = 8U;
        service_options.subscriber_buffer_size = 8U;
        auto subscriber =
            com::VariableSubscriber<>::create(*node_, *name, payload, service_options);
        if (!subscriber.has_value()) {
            return false;
        }
        Stream stream{};
        stream.subscriber = std::move(*subscriber);
        stream.service = std::string(service);
        stream.stream_name = std::string(stream_name);
        stream.channel = *channel;
        streams_.push_back(std::move(stream));
        return true;
    }

    /// @brief Embed the video frame schema into the session.
    /// @return `true` when the declaration succeeds.
    bool declare_schema() noexcept {
        const com::SchemaDescriptor descriptor = com::make_video_frame_schema_descriptor();
        SchemaDeclare schema{};
        schema.id = kVideoFrameSchemaId;
        schema.name = std::string(descriptor.name_view());
        schema.encoding = std::string(descriptor.encoding_view());
        schema.data.assign(descriptor.bytes().begin(), descriptor.bytes().end());
        schema.data_crc32c = descriptor.data_crc32c;
        return writer_.declare_schema(schema).has_value();
    }

    /// @brief Print a diagnostic once.
    /// @param warned Set when the message is emitted.
    /// @param text Message body.
    static void warn_once(bool& warned, const char* text) {
        if (warned) {
            return;
        }
        warned = true;
        warn_video_drain(text);
    }

    /// @brief Build the stream configuration for one epoch.
    ///
    /// Prefers the producer-announced configuration matching the frame's
    /// `config_epoch`; falls back to the frame header (without extradata) when
    /// the source has not announced that epoch yet.
    ///
    /// @param stream Destination stream.
    /// @param header Frame header that triggered the epoch change.
    /// @return Configuration to store in `VideoStreamConfig`.
    [[nodiscard]] VideoStreamConfig make_config(Stream& stream,
                                                const com::VideoFrameHeader& header) {
        VideoStreamConfig config{};
        config.set_stream_name(stream.stream_name);
        const bool use_announced = stream.announced_config.has_value() &&
                                   stream.announced_config->config_epoch == header.config_epoch;
        if (!use_announced) {
            config.codec = header.codec;
            config.bitstream = header.bitstream;
            config.width = header.width;
            config.height = header.height;
            config.config_epoch = header.config_epoch;
            ++stats_.config_fallbacks;
            warn_once(warned_config_fallback_,
                      "no matching VideoStreamConfig descriptor; storing codec metadata "
                      "without extradata");
            return config;
        }
        const auto& announced = *stream.announced_config;
        config.codec = announced.codec;
        config.bitstream = announced.bitstream;
        config.width = announced.width;
        config.height = announced.height;
        config.timebase_num = announced.timebase_num;
        config.timebase_den = announced.timebase_den;
        config.config_epoch = announced.config_epoch;
        config.extradata_size = announced.extradata_size;
        if (config.extradata_size > 0U) {
            std::copy_n(announced.extradata.begin(), config.extradata_size,
                        config.extradata.begin());
        }
        return config;
    }

    /// @brief Write one parsed frame into the session.
    /// @param stream Destination stream.
    /// @param frame Parsed sample.
    /// @return `true` when `append_video` accepts the frame.
    bool write(Stream& stream, const com::VideoFrameView& frame) {
        if (stream.last_epoch != frame.header.config_epoch) {
            stream.last_epoch = frame.header.config_epoch;
            stream.config = make_config(stream, frame.header);
        }
        VideoFrameRef reference{};
        reference.set_stream_name(stream.stream_name);
        reference.capture_mono_ns = frame.header.capture_mono_ns;
        reference.source_sequence = frame.header.source_sequence;
        reference.config_epoch = frame.header.config_epoch;
        reference.width = frame.header.width;
        reference.height = frame.header.height;
        reference.codec = frame.header.codec;
        reference.bitstream = frame.header.bitstream;
        return writer_.append_video(stream.channel, stream.config, reference, frame.bytes)
            .has_value();
    }

    com::Node* node_{nullptr};            ///< Borrowed transport node.
    SessionWriter& writer_;               ///< Borrowed session writer.
    std::uint64_t max_payload_bytes_{0};  ///< Largest accepted sample.
    std::vector<Stream> streams_{};       ///< Subscribed video streams.
    std::string discovery_run_id_{};      ///< Non-empty enables discovery.
    bool announced_{false};               ///< Frame schema adopted.
    VideoDrainStats stats_{};             ///< Drain counters.
    bool warned_malformed_{false};        ///< Malformed-sample warning emitted.
    bool warned_malformed_config_{false}; ///< Malformed-config warning emitted.
    bool warned_frame_schema_{false};     ///< Missing frame-schema warning emitted.
    bool warned_config_fallback_{false};  ///< Missing config warning emitted.
    bool warned_discovery_{false};        ///< Discovery failure warning emitted.
};

/// @brief Free helper mirroring `VideoDrain::to_string`.
/// @param drain Drain to render.
/// @return The diagnostic string.
[[nodiscard]] inline std::string to_string(const VideoDrain& drain) {
    return drain.to_string();
}

} // namespace nexigen::recorder
