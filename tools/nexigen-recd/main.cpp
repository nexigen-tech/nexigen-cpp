// nexigen-recd — telemetry session recorder (change record-telemetry-sessions).
//
// Subscribes to the suite log, metric, and trace services plus any configured
// event services and writes their frames into one recorder session.
#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/utc_offset.hpp>
#include <nexigen/com/pubsub/callback_progression.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/raw_subscriber.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/pubsub/wait_set_guard.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/recorder/builtin_schemas.hpp>
#include <nexigen/recorder/event_gap_tracker.hpp>
#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/video_drain.hpp>
#include <nexigen/sm/application_state_reporter.hpp>
#include <nexigen/tracing/span_frame.hpp>

namespace {

volatile std::sig_atomic_t g_stop = 0;

void on_signal(int) {
    g_stop = 1;
}

using namespace nexigen;

using Options = recorder::RecorderDaemonConfig;

/// @brief Whether a run id is a safe iceoryx2 service-name segment.
[[nodiscard]] bool safe_run_id(std::string_view id) noexcept {
    if (id.empty()) {
        return true; // no scope: defaults apply
    }
    for (const char c : id) {
        const bool ok =
            std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '.' || c == '-' || c == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/// @brief Effective service name: `Nexigen/<run_id>/<stream>` when run-scoped,
///        otherwise the configured fallback.
[[nodiscard]] std::string scoped_service(const Options& options, std::string_view stream,
                                         const std::string& fallback) {
    if (options.run_id.empty()) {
        return fallback;
    }
    std::string name = "Nexigen/";
    name += options.run_id;
    name += '/';
    name += stream;
    return name;
}

using LogSub = com::Subscriber<logging::LogFrame, com::TransportHeader>;
using MetricSub = com::Subscriber<metrics::MetricFrame, com::TransportHeader>;
using TraceSub = com::Subscriber<tracing::SpanFrame, com::TransportHeader>;
using SchemaSub = com::Subscriber<com::SchemaDescriptor>;

[[nodiscard]] bool take_value(int argc, char** argv, int& index, std::string& out) {
    if (index + 1 >= argc) {
        return false;
    }
    out = argv[++index];
    return true;
}

template <std::size_t N>
std::string*
find_value_option(const std::array<std::pair<std::string_view, std::string*>, N>& options,
                  std::string_view arg) {
    for (const auto& [name, target] : options) {
        if (arg == name) {
            return target;
        }
    }
    return nullptr;
}

struct FlagOption {
    std::string_view name;
    bool* target;
    bool value;
};

template <std::size_t N>
bool apply_flag(const std::array<FlagOption, N>& options, std::string_view arg) {
    for (const auto& option : options) {
        if (arg == option.name) {
            *option.target = option.value;
            return true;
        }
    }
    return false;
}

enum class OptionMatch { NotHandled, Handled, Failed };

/// @brief Apply a repeated string option (`--event-service`, video topics).
[[nodiscard]] OptionMatch handle_repeated_option(std::string_view arg, int argc, char** argv,
                                                 int& index, Options& out) {
    if (arg != "--event-service" && arg != "--video-service" && arg != "--video-raw-service") {
        return OptionMatch::NotHandled;
    }
    std::string value;
    if (!take_value(argc, argv, index, value)) {
        return OptionMatch::Failed;
    }
    if (arg == "--event-service") {
        out.event_services.push_back(std::move(value));
        out.events = true;
    } else if (arg == "--video-service") {
        out.video_services.push_back(std::move(value));
    } else {
        out.video_raw_services.push_back(std::move(value));
    }
    return OptionMatch::Handled;
}

/// @brief Apply a numeric option (`--max-bytes`, retention, video bound).
[[nodiscard]] OptionMatch handle_u64_option(std::string_view arg, int argc, char** argv, int& index,
                                            Options& out) {
    if (arg != "--max-bytes" && arg != "--retention-bytes" && arg != "--video-max-bytes") {
        return OptionMatch::NotHandled;
    }
    std::string value;
    if (!take_value(argc, argv, index, value)) {
        return OptionMatch::Failed;
    }
    const auto parsed = std::strtoull(value.c_str(), nullptr, 10);
    if (arg == "--max-bytes") {
        out.max_segment_bytes = parsed;
    } else if (arg == "--retention-bytes") {
        out.retention_bytes = parsed;
    } else {
        out.video_frame_buffer_bytes = parsed;
    }
    return OptionMatch::Handled;
}

/// @brief Apply a single value option (`--session-root`, services, run id).
[[nodiscard]] bool handle_value_option(std::string_view arg, int argc, char** argv, int& index,
                                       Options& out) {
    const std::array<std::pair<std::string_view, std::string*>, 6> value_options{{
        {"--session-root", &out.session_root},
        {"--service-log", &out.service_log},
        {"--service-metrics", &out.service_metrics},
        {"--service-traces", &out.service_traces},
        {"--run-id", &out.run_id},
        {"--app-name", &out.app_name},
    }};
    std::string* target = find_value_option(value_options, arg);
    if (target == nullptr) {
        return false;
    }
    return take_value(argc, argv, index, *target);
}

using FlagOptions = std::array<FlagOption, 8>;

/// @brief Apply one CLI token through the repeated/numeric/value/flag families.
[[nodiscard]] OptionMatch handle_option(std::string_view arg, int argc, char** argv, int& index,
                                        Options& out, const FlagOptions& flags) {
    const OptionMatch repeated = handle_repeated_option(arg, argc, argv, index, out);
    if (repeated != OptionMatch::NotHandled) {
        return repeated;
    }
    const OptionMatch numeric = handle_u64_option(arg, argc, argv, index, out);
    if (numeric != OptionMatch::NotHandled) {
        return numeric;
    }
    if (handle_value_option(arg, argc, argv, index, out) || apply_flag(flags, arg)) {
        return OptionMatch::Handled;
    }
    return OptionMatch::NotHandled;
}

[[nodiscard]] bool parse_options(int argc, char** argv, Options& out) {
    const FlagOptions flag_options{{
        {"--logs", &out.logs, true},
        {"--metrics", &out.metrics, true},
        {"--traces", &out.traces, true},
        {"--events", &out.events, true},
        {"--video", &out.video, true},
        {"--no-logs", &out.logs, false},
        {"--no-metrics", &out.metrics, false},
        {"--no-traces", &out.traces, false},
    }};

    for (int i = 1; i < argc; ++i) {
        if (handle_option(argv[i], argc, argv, i, out, flag_options) != OptionMatch::Handled) {
            return false;
        }
    }
    if (out.app_name.empty()) {
        if (const char* env = std::getenv("NEXIGEN_APP_NAME"); env != nullptr) {
            out.app_name = env;
        }
    }
    return (out.logs || out.metrics || out.traces || out.events || out.video ||
            !out.video_services.empty() || !out.video_raw_services.empty()) &&
           safe_run_id(out.run_id) && (!out.video || !out.run_id.empty());
}

void usage(std::FILE* out) {
    std::fprintf(out, "usage: nexigen-recd [--session-root DIR] [--service-log NAME] "
                      "[--service-metrics NAME] [--service-traces NAME] [--app-name NAME] "
                      "[--event-service NAME]... [--video-service NAME]... "
                      "[--video-raw-service NAME]... [--video] [--run-id ID] [--logs] "
                      "[--metrics] [--traces] [--events] [--max-bytes N] "
                      "[--retention-bytes N] [--video-max-bytes N]\n");
}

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

class Recorder {
public:
    explicit Recorder(recorder::SessionWriter writer) : writer_{std::move(writer)} {}

    [[nodiscard]] bool initialize() {
        for (const auto& schema : recorder::builtin_schemas()) {
            if (schema.id <= 3U && !writer_.declare_schema(schema).has_value()) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] std::uint32_t event_schema(std::size_t payload_size) {
        for (const auto& [size, id] : event_schemas_) {
            if (size == payload_size) {
                return id;
            }
        }
        const std::uint32_t id = 100U + static_cast<std::uint32_t>(event_schemas_.size());
        recorder::SchemaDeclare schema{};
        schema.id = id;
        schema.name = "nexigen.com.EventEnvelope";
        schema.encoding = "jsonschema";
        const std::size_t count = payload_size == 0U ? 1U : payload_size;
        const std::string fields = std::format(
            R"([{{"name":"sequence_id","type":"u64","offset":0,"element_size":8,"count":1,"stride":8}},)"
            R"({{"name":"timestamp_ns","type":"u64","offset":8,"element_size":8,"count":1,"stride":8}},)"
            R"({{"name":"producer_epoch","type":"u64","offset":16,"element_size":8,"count":1,"stride":8}},)"
            R"({{"name":"ingest_timestamp_ns","type":"u64","offset":24,"element_size":8,"count":1,"stride":8}},)"
            R"({{"name":"domain_epoch","type":"u64","offset":32,"element_size":8,"count":1,"stride":8}},)"
            R"({{"name":"native_ticks","type":"u64","offset":40,"element_size":8,"count":1,"stride":8}},)"
            R"({{"name":"event_code","type":"u32","offset":48,"element_size":4,"count":1,"stride":4}},)"
            R"({{"name":"hardware_event_code","type":"u32","offset":52,"element_size":4,"count":1,"stride":4}},)"
            R"({{"name":"hardware_sequence","type":"u32","offset":56,"element_size":4,"count":1,"stride":4}},)"
            R"({{"name":"domain_id","type":"u16","offset":60,"element_size":2,"count":1,"stride":2}},)"
            R"({{"name":"flags","type":"u16","offset":62,"element_size":2,"count":1,"stride":2}},)"
            R"({{"name":"app_id","type":"char[16]","offset":64,"element_size":1,"count":16,"stride":1}},)"
            R"({{"name":"payload","type":"u8[{}]","offset":80,"element_size":1,"count":{},"stride":1}}])",
            count, count);
        schema.data.assign(fields.begin(), fields.end());
        if (!writer_.declare_schema(schema).has_value()) {
            return 0U;
        }
        event_schemas_.emplace_back(payload_size, id);
        return id;
    }

    [[nodiscard]] std::uint32_t channel_for(std::string_view stream, std::string_view suffix,
                                            std::uint32_t schema_override = 0U) {
        const std::string topic = channel_topic(stream, suffix);
        for (std::size_t i = 0; i < topics_.size(); ++i) {
            if (topics_[i] == topic) {
                return channels_[i];
            }
        }
        const std::uint32_t schema = schema_override != 0U ? schema_override : schema_for(stream);
        const auto channel =
            writer_.declare_channel(topic, schema, recorder::DatasetKind::Telemetry, "nexigen.pod");
        if (!channel.has_value()) {
            return 0U;
        }
        topics_.push_back(topic);
        channels_.push_back(*channel);
        return *channel;
    }

    /// @brief Announce a producer-published payload schema and get its channel.
    ///
    /// Declares the descriptor as a schema and a per-type channel so later
    /// events of that type are schema-decodable (no opaque envelope).
    [[nodiscard]] std::uint32_t announce_event_schema(const com::SchemaDescriptor& descriptor) {
        const std::string type(descriptor.name_view());
        for (const auto& [name, channel] : announced_events_) {
            if (name == type) {
                return channel;
            }
        }
        const std::uint32_t schema_id = 200U + static_cast<std::uint32_t>(announced_events_.size());
        recorder::SchemaDeclare schema{};
        schema.id = schema_id;
        schema.name = type;
        schema.encoding = std::string(descriptor.encoding_view());
        schema.data.assign(descriptor.bytes().begin(), descriptor.bytes().end());
        schema.data_crc32c = descriptor.data_crc32c;
        if (!writer_.declare_schema(schema).has_value()) {
            return 0U;
        }
        const auto channel = writer_.declare_channel("event." + sanitize_topic(type), schema_id,
                                                     recorder::DatasetKind::Telemetry,
                                                     std::string(descriptor.encoding_view()));
        if (!channel.has_value()) {
            return 0U;
        }
        announced_events_.emplace_back(type, *channel);
        return *channel;
    }

    /// @brief Channel for a previously announced payload type, or 0.
    [[nodiscard]] std::uint32_t event_channel_for(std::string_view type) const noexcept {
        for (const auto& [name, channel] : announced_events_) {
            if (name == type) {
                return channel;
            }
        }
        return 0U;
    }

    /// @brief Emit a one-time diagnostic when an event type has no announced
    ///        schema (it is recorded under the generic envelope instead).
    void warn_unannounced_event(std::string_view type) {
        for (const auto& name : warned_types_) {
            if (name == type) {
                return;
            }
        }
        warned_types_.emplace_back(type);
        std::fprintf(stderr,
                     "nexigen-recd: no announced schema for payload type '%.*s' — "
                     "recorded under the generic event envelope\n",
                     static_cast<int>(type.size()), type.data());
    }

    [[nodiscard]] bool gap(std::uint32_t channel, std::uint64_t first, std::uint64_t count,
                           recorder::GapReason reason, std::uint64_t event_ns,
                           std::uint64_t sequence) {
        recorder::GapMarkerPayload marker{};
        marker.first_lost_sequence = first;
        marker.lost_count = count;
        marker.reason = static_cast<std::uint16_t>(reason);
        return writer_
            .append(recorder::RecordType::GapMarker, channel, std::as_bytes(std::span{&marker, 1U}),
                    event_ns, sequence, 0)
            .has_value();
    }

    [[nodiscard]] bool frame(recorder::RecordType type, std::uint32_t channel,
                             std::span<const std::byte> payload, std::uint64_t event_ns,
                             std::uint64_t sequence, std::uint64_t publisher) {
        return writer_.append(type, channel, payload, event_ns, sequence, publisher).has_value();
    }

    [[nodiscard]] bool time_sync() {
        std::int64_t offset = 0;
        return !chrono::sample_utc_offset(offset).has_value() ||
               writer_.append_time_sync(offset).has_value();
    }

    [[nodiscard]] recorder::SessionWriter& writer() noexcept { return writer_; }

private:
    recorder::SessionWriter writer_;
    std::vector<std::string> topics_{};
    std::vector<std::uint32_t> channels_{};
    std::vector<std::pair<std::size_t, std::uint32_t>> event_schemas_{};
    std::vector<std::pair<std::string, std::uint32_t>> announced_events_{};
    std::vector<std::string> warned_types_{};
};

void drain_logs(LogSub& sub, Recorder& rec) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& frame = (*got)->payload();
        if (frame.version != logging::LogFrame::format_version) {
            continue;
        }
        const auto ts = static_cast<std::uint64_t>(frame.timestamp_ns);
        const std::uint32_t channel = rec.channel_for("log", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        const std::uint64_t lost = (*got)->lost_before();
        if (lost > 0U) {
            static_cast<void>(
                rec.gap(channel, ts, lost, recorder::GapReason::IoxRingOverflow, ts, ts));
        }
        if (frame.dropped_counter > 0U) {
            static_cast<void>(rec.gap(channel, 0U, frame.dropped_counter,
                                      recorder::GapReason::StreamDiscontinuity, ts, ts));
        }
        static_cast<void>(rec.frame(recorder::RecordType::LogFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, ts,
                                    (*got)->user_header().publisher_id));
    }
}

void drain_metrics(MetricSub& sub, Recorder& rec) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& frame = (*got)->payload();
        const auto ts = static_cast<std::uint64_t>(frame.timestamp_ns);
        const std::uint32_t channel = rec.channel_for("metric", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        const std::uint64_t lost = (*got)->lost_before();
        if (lost > 0U) {
            static_cast<void>(
                rec.gap(channel, ts, lost, recorder::GapReason::IoxRingOverflow, ts, ts));
        }
        static_cast<void>(rec.frame(recorder::RecordType::MetricFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, ts,
                                    (*got)->user_header().publisher_id));
    }
}

void drain_traces(TraceSub& sub, Recorder& rec) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& frame = (*got)->payload();
        if (frame.version != tracing::SpanFrame::format_version) {
            continue;
        }
        const auto ts = static_cast<std::uint64_t>(frame.start_ns);
        const std::uint32_t channel = rec.channel_for("trace", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        const std::uint64_t lost = (*got)->lost_before();
        if (lost > 0U) {
            static_cast<void>(
                rec.gap(channel, ts, lost, recorder::GapReason::IoxRingOverflow, ts, ts));
        }
        static_cast<void>(rec.frame(recorder::RecordType::SpanFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, ts,
                                    (*got)->user_header().publisher_id));
    }
}

/// @brief Drain producer-announced payload schemas into the session.
///
/// Each descriptor becomes a `SchemaDeclare` plus a per-type channel, so later
/// events of that type are schema-decodable (no opaque envelope).
void drain_schemas(SchemaSub& sub, Recorder& rec,
                   std::optional<recorder::VideoDrain>& video_drain) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& descriptor = (*got)->payload();
        if (video_drain.has_value() && video_drain->adopt_schema(descriptor)) {
            continue;
        }
        static_cast<void>(rec.announce_event_schema(descriptor));
    }
}

void drain_events(std::vector<com::RawSubscriber>& subs,
                  std::vector<recorder::EventGapTracker>& trackers, Recorder& rec) {
    for (std::size_t index = 0; index < subs.size(); ++index) {
        auto& raw = subs[index];
        while (true) {
            const auto got = raw.receive();
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            const auto& sample = **got;
            if (sample.user_header.size() < sizeof(com::EventHeader)) {
                break;
            }
            com::EventHeader header{};
            std::memcpy(&header, sample.user_header.data(), sizeof(header));
            std::string suffix = sanitize_topic(raw.service_name());
            const auto app = header.app_id_text();
            if (!app.empty()) {
                suffix = sanitize_topic(app);
            }
            // An announced schema describes the payload itself, so the sample
            // payload is recorded verbatim. The generic envelope schema only
            // exists for unannounced types and addresses the EventHeader at
            // offset 0 followed by the payload.
            std::uint32_t channel = rec.event_channel_for(sample.payload_type);
            std::vector<std::byte> envelope{};
            std::span<const std::byte> recorded_payload = sample.payload;
            if (channel == 0U) {
                rec.warn_unannounced_event(sample.payload_type);
                channel = rec.channel_for("event", suffix, rec.event_schema(sample.payload.size()));
                envelope.resize(sizeof(header) + sample.payload.size());
                std::memcpy(envelope.data(), &header, sizeof(header));
                std::memcpy(envelope.data() + sizeof(header), sample.payload.data(),
                            sample.payload.size());
                recorded_payload = std::span<const std::byte>(envelope);
            }
            if (const auto gap = trackers[index].observe(header.producer_epoch, header.sequence_id);
                gap.has_value()) {
                static_cast<void>(rec.gap(channel, gap->first_lost_sequence, gap->lost_count,
                                          recorder::GapReason::IoxRingOverflow, header.timestamp_ns,
                                          header.sequence_id));
            }
            static_cast<void>(rec.frame(recorder::RecordType::ComPayload, channel, recorded_payload,
                                        header.timestamp_ns, header.sequence_id,
                                        header.producer_epoch));
        }
    }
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

std::vector<com::RawSubscriber> open_event_subscribers(const Options& options) {
    std::vector<com::RawSubscriber> subs;
    std::vector<std::string> services;
    if (!options.run_id.empty()) {
        services.push_back(scoped_service(options, "Events", ""));
    } else {
        services = options.event_services;
    }
    for (const auto& service : services) {
        const auto name = com::ServiceName::create(service.c_str());
        if (!name) {
            continue;
        }
        auto raw = com::RawSubscriber::create(*name);
        if (raw.has_value()) {
            subs.push_back(std::move(*raw));
        } else {
            std::fprintf(stderr, "nexigen-recd: event service %s not available\n", service.c_str());
        }
    }
    return subs;
}

/// @brief WaitSet, wake-up listeners, and attachment guards in destruction order.
///
/// Guards are destroyed first, then listeners, then the wait set, so no
/// attachment outlives its listener or the wait set.
struct WakeupSources {
    std::optional<com::WaitSet> waitset{};
    std::vector<com::EventListener> listeners{};
    std::vector<com::WaitSetGuard> guards{};

    [[nodiscard]] bool add(com::Node& node, const std::string& service) {
        const auto name = com::ServiceName::create(service.c_str());
        if (!name) {
            return false;
        }
        auto listener = com::EventListener::create(node, *name);
        if (!listener) {
            return false;
        }
        listeners.push_back(std::move(*listener));
        auto guard = waitset->attach_notification(listeners.back());
        if (!guard) {
            return false;
        }
        guards.push_back(std::move(*guard));
        return true;
    }

    void drain_notifications() noexcept {
        for (auto& listener : listeners) {
            static_cast<void>(listener.try_wait([](com::EventId) noexcept {}));
        }
    }
};

/// @brief Attach the event wake-up listeners for the run's event service(s).
[[nodiscard]] bool add_event_wakeups(WakeupSources& out, com::Node& node, const Options& options) {
    if (!options.events) {
        return true;
    }
    if (!options.run_id.empty()) {
        return out.add(node, scoped_service(options, "Events", ""));
    }
    for (const auto& service : options.event_services) {
        if (!out.add(node, service)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::optional<WakeupSources> open_wakeup_sources(const Options& options,
                                                               com::Node& node) {
    WakeupSources out;
    auto created = com::WaitSet::create_without_signal_handling();
    if (!created) {
        return std::nullopt;
    }
    out.waitset.emplace(std::move(*created));

    std::size_t expected = 1U + (options.run_id.empty() ? options.event_services.size() : 1U);
    expected += options.logs ? 1U : 0U;
    expected += options.metrics ? 1U : 0U;
    expected += options.traces ? 1U : 0U;
    out.listeners.reserve(expected);
    out.guards.reserve(expected);

    if (options.logs &&
        !out.add(node, scoped_service(options, "Log", options.service_log) + "Event")) {
        return std::nullopt;
    }
    if (options.metrics &&
        !out.add(node, scoped_service(options, "Metrics", options.service_metrics) + "Event")) {
        return std::nullopt;
    }
    if (options.traces &&
        !out.add(node, scoped_service(options, "Tracing", options.service_traces) + "Event")) {
        return std::nullopt;
    }
    if (!add_event_wakeups(out, node, options)) {
        return std::nullopt;
    }
    auto timer = out.waitset->attach_interval(std::chrono::milliseconds(100));
    if (!timer) {
        return std::nullopt;
    }
    out.guards.push_back(std::move(*timer));
    return out;
}

void drain_streams(const Options& options, LogSub& log_sub, MetricSub& metric_sub,
                   TraceSub& trace_sub, std::optional<SchemaSub>& schema_sub,
                   std::vector<com::RawSubscriber>& event_subs,
                   std::vector<recorder::EventGapTracker>& event_trackers, Recorder& rec,
                   std::optional<recorder::VideoDrain>& video_drain) {
    if (options.logs) drain_logs(log_sub, rec);
    if (options.metrics) drain_metrics(metric_sub, rec);
    if (options.traces) drain_traces(trace_sub, rec);
    if (schema_sub.has_value()) drain_schemas(*schema_sub, rec, video_drain);
    if (options.events) drain_events(event_subs, event_trackers, rec);
    if (video_drain.has_value()) static_cast<void>(video_drain->drain());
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

/// @brief Open the three frame-stream subscribers in one step.
struct FrameServices {
    LogSub log;
    MetricSub metric;
    TraceSub trace;
};

[[nodiscard]] std::optional<FrameServices> open_frame_services(const Options& options,
                                                               com::Node& node) {
    const auto log_name =
        com::ServiceName::create(scoped_service(options, "Log", options.service_log).c_str());
    const auto metric_name = com::ServiceName::create(
        scoped_service(options, "Metrics", options.service_metrics).c_str());
    const auto trace_name = com::ServiceName::create(
        scoped_service(options, "Tracing", options.service_traces).c_str());
    if (!log_name || !metric_name || !trace_name) {
        return std::nullopt;
    }
    auto log_sub = LogSub::create(node, *log_name, logging::log_service_options());
    auto metric_sub = MetricSub::create(node, *metric_name);
    auto trace_sub = TraceSub::create(node, *trace_name);
    if (!log_sub || !metric_sub || !trace_sub) {
        return std::nullopt;
    }
    return FrameServices{std::move(*log_sub), std::move(*metric_sub), std::move(*trace_sub)};
}

int run(const Options& options) {
    auto writer = open_session(options);
    if (!writer.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot create session\n");
        return 1;
    }
    Recorder rec(std::move(*writer));
    if (!rec.initialize() || !rec.time_sync()) {
        std::fprintf(stderr, "nexigen-recd: cannot initialize session\n");
        return 1;
    }

    auto node = com::Node::create();
    if (!node.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot create transport node\n");
        return 1;
    }
    auto frames = open_frame_services(options, *node);
    if (!frames.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot open frame services\n");
        return 1;
    }

    std::vector<com::RawSubscriber> event_subs = open_event_subscribers(options);
    std::optional<SchemaSub> schema_sub = open_schema_subscriber(options, *node);

    std::optional<recorder::VideoDrain> video_drain;
    if (!open_video_drain(options, *node, rec.writer(), video_drain)) {
        std::fprintf(stderr, "nexigen-recd: cannot open video topics\n");
        return 1;
    }

    auto wakeups = open_wakeup_sources(options, *node);
    if (!wakeups.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot open waitset attachments\n");
        return 1;
    }

    // Readiness is reported only after the session, every enabled stream
    // subscription, and the wait set are ready. Without an application name
    // readiness reporting is disabled.
    std::optional<nexigen::sm::ApplicationStateReporter> reporter;
    if (!options.app_name.empty()) {
        auto created = nexigen::sm::ApplicationStateReporter::create(*node, options.app_name);
        if (!created.has_value()) {
            std::fprintf(stderr, "nexigen-recd: cannot create readiness reporter\n");
            return 1;
        }
        const nexigen::com::Status reported =
            created->report(nexigen::contracts::AppState::Running);
        if (!reported.has_value()) {
            std::fprintf(stderr, "nexigen-recd: cannot report readiness\n");
            return 1;
        }
        reporter.emplace(std::move(*created));
    }

    std::vector<recorder::EventGapTracker> event_trackers(event_subs.size());
    auto last_sync = std::chrono::steady_clock::now();
    bool clean = true;
    while (g_stop == 0) {
        const auto status = wakeups->waitset->wait_and_process([&](com::WaitSetAttachmentId) {
            wakeups->drain_notifications();
            drain_streams(options, frames->log, frames->metric, frames->trace, schema_sub,
                          event_subs, event_trackers, rec, video_drain);
            sync_if_due(rec, last_sync);
            return com::CallbackProgression::Continue;
        });
        if (!status.has_value()) {
            std::fprintf(stderr, "nexigen-recd: waitset failed\n");
            clean = false;
            break;
        }
    }
    drain_streams(options, frames->log, frames->metric, frames->trace, schema_sub, event_subs,
                  event_trackers, rec, video_drain);
    static_cast<void>(rec.writer().close());
    return clean ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0)) {
        usage(stdout);
        return 0;
    }
    Options options{};
    if (!parse_options(argc, argv, options)) {
        usage(stderr);
        return 2;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    return run(options);
}
