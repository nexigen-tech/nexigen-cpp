// nexigen-recd — private Recorder, session writer and sync helpers.
#include "recd_recorder.hpp"

namespace nexigen::tools::recd {

[[nodiscard]] std::string channel_topic(std::string_view stream, std::string_view app) {
    std::string topic(stream);
    topic.push_back('.');
    topic.append(app);
    return topic;
}

[[nodiscard]] std::uint32_t schema_for(std::string_view stream) noexcept {
    if (stream == "log") return 1U;
    if (stream == "metric") return 2U;
    if (stream == "trace") return 3U;
    return 1U;
}

[[nodiscard]] std::string sanitize_topic(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        out.push_back(std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '.' || c == '-' ||
                              c == '_'
                          ? c
                          : '_');
    }
    return out;
}

[[nodiscard]] std::optional<recorder::SessionWriter> open_session(const Options& options) {
    recorder::StorageSettings settings{};
    settings.session_root = options.session_root;
    settings.session_id =
        "recd-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    settings.max_segment_bytes = options.max_segment_bytes;
    settings.retention_max_bytes = options.retention_bytes;
    settings.video_frame_buffer_bytes = options.video_frame_buffer_bytes;
    settings.run_id = options.run_id;
    char boot_text[17]{};
    const chrono::BootIdentity identity = chrono::read_boot_identity();
    settings.boot_token = std::string(chrono::format_boot_token(identity.token, boot_text));
    if (identity.uuid[0] != '\0') {
        settings.boot_uuid = std::string(identity.uuid.data());
    }
    auto writer = recorder::SessionWriter::create(settings);
    if (!writer.has_value()) {
        return std::nullopt;
    }
    return std::optional<recorder::SessionWriter>(std::move(*writer));
}

void sync_if_due(Recorder& rec, std::chrono::steady_clock::time_point& last_sync) {
    const auto now = std::chrono::steady_clock::now();
    if (now - last_sync >= std::chrono::seconds(1)) {
        static_cast<void>(rec.time_sync());
        last_sync = now;
    }
}

/// @brief Open the run's schema channel subscriber, or nullopt when unscoped.
[[nodiscard]] std::optional<SchemaSub> open_schema_subscriber(const Options& options,
                                                              com::Node& node) {
    if (options.run_id.empty() ||
        (!options.events && !options.video && options.video_services.empty() &&
         options.video_raw_services.empty())) {
        return std::nullopt;
    }
    const auto name = com::ServiceName::create(scoped_service(options, "Schema", "").c_str());
    if (!name) {
        return std::nullopt;
    }
    com::PublishSubscribeOptions schema_options{};
    schema_options.max_publishers = com::kSchemaMaxPublishers;
    auto sub = SchemaSub::create(node, *name, schema_options);
    if (!sub.has_value()) {
        // A producer may have created the service first with the transport's
        // default one-publisher slot; open it with that layout instead.
        sub = SchemaSub::create(node, *name);
    }
    if (!sub.has_value()) {
        std::fprintf(stderr, "nexigen-recd: schema service not available\n");
        return std::nullopt;
    }
    return std::optional<SchemaSub>(std::move(*sub));
}

/// @brief Open every configured video topic, or leave `out` empty.
/// @return `false` when a configured topic cannot be subscribed.
[[nodiscard]] bool open_video_drain(const Options& options, com::Node& node,
                                    recorder::SessionWriter& writer,
                                    std::optional<recorder::VideoDrain>& out) {
    if (!options.video && options.video_services.empty() && options.video_raw_services.empty()) {
        return true;
    }
    std::vector<recorder::VideoSubscription> subscriptions;
    subscriptions.reserve(options.video_services.size() + options.video_raw_services.size());
    for (const auto& service : options.video_services) {
        subscriptions.push_back(recorder::VideoSubscription{service, false});
    }
    for (const auto& service : options.video_raw_services) {
        subscriptions.push_back(recorder::VideoSubscription{service, true});
    }
    // Run-scoped discovery enumerates `Video/<name>` from schema announcements;
    // an explicit topic list keeps working for ad-hoc recordings.
    const std::string_view discovery_run_id =
        options.video ? std::string_view(options.run_id) : std::string_view{};
    auto created = recorder::VideoDrain::create(node, writer, subscriptions,
                                                options.video_frame_buffer_bytes, discovery_run_id);
    if (!created.has_value()) {
        return false;
    }
    out.emplace(std::move(*created));
    return true;
}

} // namespace nexigen::tools::recd
