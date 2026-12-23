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
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/chrono/utc_offset.hpp>
#include <nlohmann/json.hpp>
#include <nexigen/com/pubsub/callback_progression.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/raw_subscriber.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/pubsub/wait_set_guard.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/recorder/builtin_schemas.hpp>
#include <nexigen/recorder/event_gap_tracker.hpp>
#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/recorder/recorder_state.hpp>
#include <nexigen/recorder/recorder_status.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/time_base_session_bridge.hpp>
#include <nexigen/recorder/video_drain.hpp>
#include <nexigen/sm/application_state_reporter.hpp>
#include <nexigen/tracing/span_frame.hpp>

#include "../detail/daemon_placement.hpp"

namespace {

volatile std::sig_atomic_t g_stop = 0;

void on_signal(int) {
    g_stop = 1;
}

using namespace nexigen;

using Options = recorder::RecorderDaemonConfig;

int g_parse_error_exit = 2;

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
///        otherwise the standalone no-run_id fallback.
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
    const std::array<std::pair<std::string_view, std::string*>, 8> value_options{{
        {"--session-root", &out.session_root},
        {"--service-log", &out.service_log},
        {"--service-metrics", &out.service_metrics},
        {"--service-traces", &out.service_traces},
        {"--run-id", &out.run_id},
        {"--app-name", &out.app_name},
        {"--app-id", &out.app_id},
        {"--time-base-segment", &out.time_base_segment},
    }};
    std::string* target = find_value_option(value_options, arg);
    if (target == nullptr) {
        return false;
    }
    return take_value(argc, argv, index, *target);
}

using FlagOptions = std::array<FlagOption, 10>;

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

[[nodiscard]] bool load_config_argument(int argc, char** argv, Options& out, bool& config_used) {
    // Load --config first so CLI flags parsed below override it field by field.
    config_used = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--config") != 0) {
            continue;
        }
        if (i + 1 >= argc) {
            return false;
        }
        config_used = true;
        const auto loaded = recorder::load_recorder_daemon_config(argv[++i], out);
        if (!loaded.has_value()) {
            std::fprintf(stderr, "OBS-BOOT nexigen-recd: config '%s': %s\n", argv[i],
                         std::string(core::to_string(loaded.error())).c_str());
            g_parse_error_exit = loaded.error() == core::ErrorCode::InvalidArgument ? 1 : 2;
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool merge_environment_run_id(Options& out) {
    if (out.app_name.empty()) {
        if (const char* env = std::getenv("NEXIGEN_APP_NAME"); env != nullptr) {
            out.app_name = env;
        }
    }
    const char* env_run_id = std::getenv("NEXIGEN_RUN_ID");
    if (env_run_id == nullptr) {
        return true;
    }
    if (!com::RunScope::create(env_run_id).has_value()) {
        return false;
    }
    if (!out.run_id.empty() && out.run_id != env_run_id) {
        return false;
    }
    out.run_id = env_run_id;
    return true;
}

[[nodiscard]] bool services_in_scope(const com::RunScope& scope,
                                     const std::vector<std::string>& services) {
    for (const std::string& service : services) {
        if (!service.empty() && !scope.resolve_explicit(service).has_value()) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool validate_configured_service_lists(const Options& out) {
    if (out.run_id.empty()) {
        return true;
    }
    const auto scope = com::RunScope::create(out.run_id);
    if (!scope.has_value()) {
        return false;
    }
    return services_in_scope(*scope, out.event_services) &&
           services_in_scope(*scope, out.video_services) &&
           services_in_scope(*scope, out.video_raw_services);
}

[[nodiscard]] bool validate_parsed_options(Options& out) {
    if (!merge_environment_run_id(out) || !validate_configured_service_lists(out)) {
        return false;
    }
    const bool any_stream = out.logs || out.metrics || out.traces || out.events || out.video ||
                            !out.video_services.empty() || !out.video_raw_services.empty();
    return any_stream && safe_run_id(out.run_id) && out.validate().has_value();
}

[[nodiscard]] bool parse_options(int argc, char** argv, Options& out) {
    g_parse_error_exit = 2;
    bool config_used = false;
    if (!load_config_argument(argc, argv, out, config_used)) {
        return false;
    }
    const FlagOptions flag_options{{
        {"--logs", &out.logs, true},
        {"--metrics", &out.metrics, true},
        {"--traces", &out.traces, true},
        {"--events", &out.events, true},
        {"--video", &out.video, true},
        {"--no-logs", &out.logs, false},
        {"--no-metrics", &out.metrics, false},
        {"--no-traces", &out.traces, false},
        {"--no-events", &out.events, false},
        {"--no-video", &out.video, false},
    }};

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--config") == 0) {
            ++i;
            continue;
        }
        if (handle_option(argv[i], argc, argv, i, out, flag_options) != OptionMatch::Handled) {
            return false;
        }
    }
    return validate_parsed_options(out);
}

void usage(std::FILE* out) {
    std::fprintf(out,
                 "usage: nexigen-recd [--config PATH] [--session-root DIR] [--service-log NAME] "
                 "[--service-metrics NAME] [--service-traces NAME] [--app-name NAME] "
                 "[--app-id ID] [--time-base-segment NAME] [--event-service NAME]... "
                 "[--video-service NAME]... "
                 "[--video-raw-service NAME]... [--video] [--run-id ID] [--logs] "
                 "[--metrics] [--traces] [--events] [--no-logs] [--no-metrics] [--no-traces] "
                 "[--no-events] [--no-video] [--max-bytes N] "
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
    Recorder(recorder::SessionWriter writer, std::uint64_t boot_token, std::string boot_uuid)
        : writer_(std::move(writer)), boot_token_(boot_token), boot_uuid_(std::move(boot_uuid)) {
        const std::string_view dir = writer_.session_directory();
        if (!dir.empty()) {
            std::string path(dir);
            path += "/recorder.jsonl";
            self_log_ = std::fopen(path.c_str(), "a");
            if (self_log_ == nullptr) {
                ++io_errors_;
                std::fprintf(stderr, "OBS-BOOT nexigen-recd: cannot open self-log %s\n",
                             path.c_str());
            }
        }
    }

    ~Recorder() {
        if (self_log_ != nullptr) {
            static_cast<void>(std::fclose(self_log_));
            self_log_ = nullptr;
        }
    }

    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    [[nodiscard]] bool initialize() {
        for (const auto& schema : recorder::builtin_schemas()) {
            if (schema.id <= 3U && !writer_.declare_schema(schema).has_value()) {
                log_error("schema_declare_failed");
                return false;
            }
        }
        log_event("session_created");
        return true;
    }

    void log_event(std::string_view event, std::string_view detail = {}) {
        if (self_log_ == nullptr) {
            return;
        }
        nlohmann::json record;
        record["ts_ns"] =
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                           std::chrono::steady_clock::now().time_since_epoch())
                                           .count());
        record["event"] = std::string(event);
        record["session_id"] = writer_.manifest().session_id;
        record["records_written"] = records_written_;
        record["duplicates_skipped"] = duplicates_skipped_;
        record["gaps_written"] = gaps_written_;
        record["io_errors"] = io_errors_;
        record["time_base_attached"] = time_base_attached_;
        if (!detail.empty()) {
            record["detail"] = std::string(detail);
        }
        const std::string line =
            record.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        if (std::fputs(line.c_str(), self_log_) < 0 || std::fputc('\n', self_log_) < 0 ||
            std::fflush(self_log_) != 0) {
            ++io_errors_;
        }
    }

    void log_error(std::string_view event, std::string_view detail = {}) {
        ++io_errors_;
        log_event(event, detail);
    }

    void log_runtime_placement(const runtime::ThreadApplyReport& report, bool mlock_applied) {
        if (self_log_ == nullptr) {
            return;
        }
        nlohmann::json record;
        record["ts_ns"] =
            static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                           std::chrono::steady_clock::now().time_since_epoch())
                                           .count());
        record["event"] = "runtime_placement";
        record["thread"] = "main";
        record["session_id"] = writer_.manifest().session_id;
        record["rt_sched_applied"] = nexigen::tools::daemon_placement::rt_sched_applied(report);
        record["rt_sched_failed"] = nexigen::tools::daemon_placement::rt_sched_failed(report);
        record["mlock_applied"] = mlock_applied;
        record["requested"] = report.requested();
        record["applied"] = report.applied();
        record["failed"] = report.failed();
        record["rollback_failed"] = report.rollback_failed();
        record["first_error"] = std::string(core::to_string(report.first_error()));
        const std::string line =
            record.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        if (std::fputs(line.c_str(), self_log_) < 0 || std::fputc('\n', self_log_) < 0 ||
            std::fflush(self_log_) != 0) {
            ++io_errors_;
        }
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

    [[nodiscard]] std::uint32_t event_channel_for(std::string_view type) const noexcept {
        for (const auto& [name, channel] : announced_events_) {
            if (name == type) {
                return channel;
            }
        }
        return 0U;
    }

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
        log_event("legacy_envelope_warning", type);
    }

    /// @brief Accept or reject a frame sequence for `(kind, publisher_id)`.
    [[nodiscard]] bool accept_frame_sequence(com::TelemetryStreamKind kind,
                                             std::uint64_t publisher_id, std::uint64_t sequence,
                                             std::uint64_t& first_lost, std::uint64_t& lost_count) {
        first_lost = 0U;
        lost_count = 0U;
        for (auto& entry : frame_sequences_) {
            if (entry.valid && entry.kind == kind && entry.publisher_id == publisher_id) {
                if (sequence <= entry.last_sequence) {
                    ++duplicates_skipped_;
                    return false;
                }
                if (sequence > entry.last_sequence + 1U) {
                    first_lost = entry.last_sequence + 1U;
                    lost_count = sequence - entry.last_sequence - 1U;
                }
                entry.last_sequence = sequence;
                return true;
            }
        }
        for (auto& entry : frame_sequences_) {
            if (!entry.valid) {
                entry.valid = true;
                entry.kind = kind;
                entry.publisher_id = publisher_id;
                entry.last_sequence = sequence;
                return true;
            }
        }
        // Table full: reuse the oldest slot deterministically (cold fallback).
        frame_sequences_[frame_sequence_cursor_++ % frame_sequences_.size()] =
            FrameSequenceEntry{true, kind, publisher_id, sequence};
        return true;
    }

    enum class EventSequenceResult { Accept, Duplicate };

    [[nodiscard]] EventSequenceResult
    accept_event_sequence(std::string_view service, std::string_view app_id, std::uint64_t epoch,
                          std::uint64_t sequence, std::uint64_t& first_lost,
                          std::uint64_t& lost_count) {
        first_lost = 0U;
        lost_count = 0U;
        for (auto& entry : event_sequences_) {
            if (entry.service == service && entry.app_id == app_id && entry.epoch == epoch) {
                if (sequence <= entry.last_sequence) {
                    ++duplicates_skipped_;
                    return EventSequenceResult::Duplicate;
                }
                if (sequence > entry.last_sequence + 1U) {
                    first_lost = entry.last_sequence + 1U;
                    lost_count = sequence - entry.last_sequence - 1U;
                }
                entry.last_sequence = sequence;
                return EventSequenceResult::Accept;
            }
        }
        EventSequenceEntry entry{};
        entry.service = std::string(service);
        entry.app_id = std::string(app_id);
        entry.epoch = epoch;
        entry.last_sequence = sequence;
        event_sequences_.push_back(std::move(entry));
        return EventSequenceResult::Accept;
    }

    [[nodiscard]] bool gap(std::uint32_t channel, std::uint64_t first, std::uint64_t count,
                           recorder::GapReason reason, std::uint64_t event_ns,
                           std::uint64_t sequence) {
        recorder::GapMarkerPayload marker{};
        marker.first_lost_sequence = first;
        marker.lost_count = count;
        marker.reason = static_cast<std::uint16_t>(reason);
        if (!writer_
                 .append(recorder::RecordType::GapMarker, channel,
                         std::as_bytes(std::span{&marker, 1U}), event_ns, sequence, 0)
                 .has_value()) {
            log_error("gap_write_failed");
            return false;
        }
        ++gaps_written_;
        return true;
    }

    [[nodiscard]] bool frame(recorder::RecordType type, std::uint32_t channel,
                             std::span<const std::byte> payload, std::uint64_t event_ns,
                             std::uint64_t sequence, std::uint64_t publisher) {
        if (!writer_.append(type, channel, payload, event_ns, sequence, publisher).has_value()) {
            log_error("frame_write_failed");
            return false;
        }
        ++records_written_;
        return true;
    }

    [[nodiscard]] bool time_sync() {
        std::int64_t offset = 0;
        if (!chrono::sample_utc_offset(offset).has_value() ||
            !writer_.append_time_sync(offset).has_value()) {
            log_error("time_sync_failed");
            return false;
        }
        return true;
    }

    void try_attach_time_base(std::string_view segment_name) {
        if (segment_name.empty()) {
            return;
        }
        if (!time_base_bridge_.has_value()) {
            auto attached = chrono::time_base_access::TimeBaseSegment::attach(segment_name);
            if (!attached.has_value()) {
                return;
            }
            time_base_segment_.emplace(std::move(*attached));
            time_base_bridge_.emplace(writer_, boot_uuid_, boot_token_);
        }
        if (!time_base_segment_.has_value() || !time_base_bridge_.has_value()) {
            return;
        }
        chrono::TimeBaseBlock block{};
        chrono::time_base_access::TimeBaseReader reader{*time_base_segment_->block()};
        if (!reader.read(block) || block.magic != chrono::time_base_magic) {
            return;
        }
        if (!time_base_attached_) {
            time_base_attached_ = true;
            static_cast<void>(writer_.bind_time_base_epoch(block.boot_token));
            log_event("time_base_attached");
        }
        if (!time_base_bridge_->record(block)) {
            log_error("time_base_write_failed");
        }
    }

    [[nodiscard]] recorder::SessionWriter& writer() noexcept { return writer_; }
    [[nodiscard]] std::uint64_t records_written() const noexcept { return records_written_; }
    [[nodiscard]] std::uint64_t duplicates_skipped() const noexcept { return duplicates_skipped_; }
    [[nodiscard]] std::uint64_t gaps_written() const noexcept { return gaps_written_; }
    [[nodiscard]] std::uint64_t io_errors() const noexcept { return io_errors_; }
    [[nodiscard]] bool time_base_attached() const noexcept { return time_base_attached_; }

private:
    struct FrameSequenceEntry {
        bool valid{false};
        com::TelemetryStreamKind kind{com::TelemetryStreamKind::Log};
        std::uint64_t publisher_id{0};
        std::uint64_t last_sequence{0};
    };
    struct EventSequenceEntry {
        std::string service{};
        std::string app_id{};
        std::uint64_t epoch{0};
        std::uint64_t last_sequence{0};
    };

    recorder::SessionWriter writer_;
    std::uint64_t boot_token_{0};
    std::string boot_uuid_{};
    std::FILE* self_log_{nullptr};
    std::uint64_t records_written_{0};
    std::uint64_t duplicates_skipped_{0};
    std::uint64_t gaps_written_{0};
    std::uint64_t io_errors_{0};
    bool time_base_attached_{false};
    std::array<FrameSequenceEntry, 256> frame_sequences_{};
    std::size_t frame_sequence_cursor_{0};
    std::vector<EventSequenceEntry> event_sequences_{};
    std::optional<chrono::time_base_access::TimeBaseSegment> time_base_segment_{};
    std::optional<recorder::TimeBaseSessionBridge> time_base_bridge_{};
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
        const auto& header = (*got)->user_header();
        const auto ts = static_cast<std::uint64_t>(frame.timestamp_ns);
        const std::uint32_t channel = rec.channel_for("log", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        std::uint64_t first_lost = 0;
        std::uint64_t lost_count = 0;
        if (!rec.accept_frame_sequence(com::TelemetryStreamKind::Log, header.publisher_id,
                                       header.sequence, first_lost, lost_count)) {
            continue;
        }
        if (lost_count > 0U) {
            static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                      recorder::GapReason::IoxRingOverflow, ts, header.sequence));
        }
        if (frame.dropped_counter > 0U) {
            static_cast<void>(rec.gap(channel, 0U, frame.dropped_counter,
                                      recorder::GapReason::StreamDiscontinuity, ts,
                                      header.sequence));
        }
        static_cast<void>(rec.frame(recorder::RecordType::LogFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, header.sequence,
                                    header.publisher_id));
    }
}

void drain_metrics(MetricSub& sub, Recorder& rec) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& frame = (*got)->payload();
        const auto& header = (*got)->user_header();
        const auto ts = static_cast<std::uint64_t>(frame.timestamp_ns);
        const std::uint32_t channel = rec.channel_for("metric", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        std::uint64_t first_lost = 0;
        std::uint64_t lost_count = 0;
        if (!rec.accept_frame_sequence(com::TelemetryStreamKind::Metric, header.publisher_id,
                                       header.sequence, first_lost, lost_count)) {
            continue;
        }
        if (lost_count > 0U) {
            static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                      recorder::GapReason::IoxRingOverflow, ts, header.sequence));
        }
        static_cast<void>(rec.frame(recorder::RecordType::MetricFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, header.sequence,
                                    header.publisher_id));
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
        const auto& header = (*got)->user_header();
        const auto ts = static_cast<std::uint64_t>(frame.start_ns);
        const std::uint32_t channel = rec.channel_for("trace", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        std::uint64_t first_lost = 0;
        std::uint64_t lost_count = 0;
        if (!rec.accept_frame_sequence(com::TelemetryStreamKind::Trace, header.publisher_id,
                                       header.sequence, first_lost, lost_count)) {
            continue;
        }
        if (lost_count > 0U) {
            static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                      recorder::GapReason::IoxRingOverflow, ts, header.sequence));
        }
        static_cast<void>(rec.frame(recorder::RecordType::SpanFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, header.sequence,
                                    header.publisher_id));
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

void drain_events(std::vector<com::RawSubscriber>& subs, Recorder& rec) {
    for (std::size_t index = 0; index < subs.size(); ++index) {
        auto& raw = subs[index];
        while (true) {
            const auto got = raw.receive();
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            const auto& sample = **got;
            if (sample.user_header.size() < sizeof(com::EventHeader)) {
                continue; // malformed short header: skip and keep draining
            }
            com::EventHeader header{};
            std::memcpy(&header, sample.user_header.data(), sizeof(header));
            std::string suffix = sanitize_topic(raw.service_name());
            const auto app = header.app_id_text();
            if (!app.empty()) {
                suffix = sanitize_topic(app);
            }
            std::uint64_t first_lost = 0;
            std::uint64_t lost_count = 0;
            if (rec.accept_event_sequence(raw.service_name(), app, header.producer_epoch,
                                          header.sequence_id, first_lost,
                                          lost_count) == Recorder::EventSequenceResult::Duplicate) {
                continue;
            }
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
            const std::uint64_t event_ns = header.has_canonical_projection()
                                               ? header.timestamp_ns
                                               : header.ingest_timestamp_ns;
            if (lost_count > 0U) {
                static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                          recorder::GapReason::IoxRingOverflow, event_ns,
                                          header.sequence_id));
            }
            static_cast<void>(rec.frame(recorder::RecordType::ComPayload, channel, recorded_payload,
                                        event_ns, header.sequence_id, header.producer_epoch));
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
                   std::vector<com::RawSubscriber>& event_subs, Recorder& rec,
                   std::optional<recorder::VideoDrain>& video_drain) {
    if (options.logs) drain_logs(log_sub, rec);
    if (options.metrics) drain_metrics(metric_sub, rec);
    if (options.traces) drain_traces(trace_sub, rec);
    if (schema_sub.has_value()) drain_schemas(*schema_sub, rec, video_drain);
    if (options.events) drain_events(event_subs, rec);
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

struct StatusChannel {
    std::optional<com::Publisher<recorder::RecorderStatus>> publisher;
    std::optional<com::EventNotifier> notifier;
    std::uint64_t stream_mask{0U};
    std::uint64_t started_mono_ns{0U};
    std::uint64_t heartbeat_seq{0U};
    std::chrono::steady_clock::time_point last_heartbeat{};

    void publish(Recorder& rec, recorder::RecorderState state) {
        recorder::RecorderStatus status{};
        status.version = recorder::kRecorderStatusVersion;
        status.state = state;
        status.set_session_id(rec.writer().manifest().session_id);
        status.heartbeat_seq = ++heartbeat_seq;
        status.started_mono_ns = started_mono_ns;
        status.stream_mask = stream_mask;
        status.records_written = rec.records_written();
        status.duplicates_skipped = rec.duplicates_skipped();
        status.gaps_written = rec.gaps_written();
        status.io_errors = rec.io_errors();
        status.time_base_attached = rec.time_base_attached();
        if (publisher.has_value() && !publisher->send_copy(status).has_value()) {
            rec.log_error("status_publish_failed");
        }
        if (notifier.has_value()) {
            static_cast<void>(notifier->notify());
        }
        last_heartbeat = std::chrono::steady_clock::now();
    }

    void publish_if_due(Recorder& rec) {
        if (std::chrono::steady_clock::now() - last_heartbeat >= std::chrono::milliseconds(500)) {
            publish(rec, rec.io_errors() > 0U ? recorder::RecorderState::Degraded
                                              : recorder::RecorderState::Recording);
        }
    }
};

[[nodiscard]] bool open_status_channel(const Options& options, com::Node& node,
                                       StatusChannel& channel) {
    // RecorderStatus publisher + companion notifier (run-scoped or fallback).
    const std::string status_name_text =
        scoped_service(options, "RecorderStatus", "Nexigen/RecorderStatus");
    const std::string status_event_text = status_name_text + "Event";
    const auto status_name = com::ServiceName::create(status_name_text.c_str());
    if (!status_name) {
        std::fprintf(stderr, "nexigen-recd: invalid status service name\n");
        return false;
    }
    com::PublishSubscribeOptions status_options{};
    status_options.max_subscribers = 16U;
    status_options.history_size = 1U;
    auto created =
        com::Publisher<recorder::RecorderStatus>::create(node, *status_name, status_options);
    if (!created) {
        std::fprintf(stderr, "nexigen-recd: cannot open status service\n");
        return false;
    }
    channel.publisher.emplace(std::move(*created));
    const auto event_name = com::ServiceName::create(status_event_text.c_str());
    if (!event_name) {
        std::fprintf(stderr, "nexigen-recd: invalid status event service name\n");
        return false;
    }
    auto notifier = com::EventNotifier::create(node, *event_name);
    if (!notifier) {
        std::fprintf(stderr, "nexigen-recd: cannot open status event service\n");
        return false;
    }
    channel.notifier.emplace(std::move(*notifier));
    return true;
}

[[nodiscard]] std::uint64_t compute_stream_mask(const Options& options) noexcept {
    std::uint64_t stream_mask = 0U;
    if (options.logs) stream_mask |= 1U;
    if (options.metrics) stream_mask |= 2U;
    if (options.traces) stream_mask |= 4U;
    if (options.events) stream_mask |= 8U;
    if (options.video || !options.video_services.empty() || !options.video_raw_services.empty()) {
        stream_mask |= 16U;
    }
    return stream_mask;
}

[[nodiscard]] bool
open_readiness_reporter(const Options& options, com::Node& node,
                        std::optional<nexigen::sm::ApplicationStateReporter>& reporter) {
    // Readiness is reported only after the session, every enabled stream
    // subscription, and the wait set are ready. Without an application name
    // readiness reporting is disabled.
    if (options.app_name.empty()) {
        return true;
    }
    auto created =
        options.run_id.empty()
            ? nexigen::sm::ApplicationStateReporter::create_standalone(
                  node, options.app_name, "Nexigen/EM/State/" + std::string(options.app_name))
            : nexigen::sm::ApplicationStateReporter::create_for_run(node, options.run_id,
                                                                    options.app_name);
    if (!created.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot create readiness reporter\n");
        return false;
    }
    if (!created->report(nexigen::contracts::AppState::Running).has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot report readiness\n");
        return false;
    }
    reporter.emplace(std::move(*created));
    return true;
}

[[nodiscard]] bool apply_recorder_placement(const Options& options,
                                            runtime::ThreadApplyReport& report, bool& mlock_applied,
                                            bool& background_env_invalid) {
    runtime::CpuSet resolved_background_cpus{};
    background_env_invalid = false;
    const runtime::ThreadSpec resolved_background_spec =
        tools::daemon_placement::resolve_background_spec(options.bg_thread, options.main_thread,
                                                         resolved_background_cpus,
                                                         background_env_invalid);
    static_cast<void>(resolved_background_spec);
    if (background_env_invalid) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: event=background_cpus_invalid\n");
    }
    const core::Status thread_status = runtime::apply_thread_spec_self(options.main_thread, report);
    if (!thread_status) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: %s\n",
                     tools::daemon_placement::thread_spec_failed_line(report).c_str());
        return false;
    }
    if (report.failed() != 0U || report.rollback_failed() != 0U) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: %s\n",
                     tools::daemon_placement::thread_spec_warning_line(report).c_str());
    }
    mlock_applied = false;
    if (options.lock_memory) {
        mlock_applied = tools::daemon_placement::try_mlock_memory();
        if (!mlock_applied) {
            std::fprintf(stderr, "OBS-BOOT nexigen-recd: event=mlockall_failed\n");
        }
    }
    return true;
}

[[nodiscard]] bool
open_recorder_status_and_ready(const Options& options, com::Node& node, StatusChannel& status,
                               std::optional<nexigen::sm::ApplicationStateReporter>& reporter) {
    if (!open_status_channel(options, node, status)) {
        return false;
    }
    return open_readiness_reporter(options, node, reporter);
}

void log_recorder_runtime(Recorder& rec, const runtime::ThreadApplyReport& report,
                          bool mlock_applied, bool background_env_invalid) {
    if (background_env_invalid) {
        rec.log_event("background_cpus_invalid");
    }
    rec.log_runtime_placement(report, mlock_applied);
    std::fprintf(stderr, "OBS-BOOT nexigen-recd: %s\n",
                 tools::daemon_placement::runtime_placement_line(report, mlock_applied).c_str());
}

int run(const Options& options) {
    // Resolve/validate configuration and apply main-thread placement before
    // creating any session or reporting readiness.
    runtime::ThreadApplyReport report{};
    bool mlock_applied = false;
    bool background_env_invalid = false;
    if (!apply_recorder_placement(options, report, mlock_applied, background_env_invalid)) {
        return 1;
    }

    auto writer = open_session(options);
    if (!writer.has_value()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: cannot create session\n");
        return 1;
    }
    const chrono::BootIdentity boot_identity = chrono::read_boot_identity();
    const std::string boot_uuid =
        boot_identity.uuid[0] != '\0' ? std::string(boot_identity.uuid.data()) : std::string{};
    Recorder rec(std::move(*writer), boot_identity.token, boot_uuid);
    if (!rec.initialize() || !rec.time_sync()) {
        std::fprintf(stderr, "nexigen-recd: cannot initialize session\n");
        return 1;
    }
    log_recorder_runtime(rec, report, mlock_applied, background_env_invalid);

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

    StatusChannel status;
    std::optional<nexigen::sm::ApplicationStateReporter> reporter;
    if (!open_recorder_status_and_ready(options, *node, status, reporter)) {
        return 1;
    }

    status.stream_mask = compute_stream_mask(options);
    status.started_mono_ns =
        static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                       std::chrono::steady_clock::now().time_since_epoch())
                                       .count());
    status.last_heartbeat = std::chrono::steady_clock::now();

    // First Recording follows session creation, stream subscriptions, WaitSet
    // readiness and initial TimeSync.
    status.publish(rec, recorder::RecorderState::Recording);

    auto last_sync = std::chrono::steady_clock::now();
    bool clean = true;
    while (g_stop == 0) {
        const auto waited = wakeups->waitset->wait_and_process([&](com::WaitSetAttachmentId) {
            wakeups->drain_notifications();
            drain_streams(options, frames->log, frames->metric, frames->trace, schema_sub,
                          event_subs, rec, video_drain);
            sync_if_due(rec, last_sync);
            rec.try_attach_time_base(options.time_base_segment);
            status.publish_if_due(rec);
            return com::CallbackProgression::Continue;
        });
        if (!waited.has_value()) {
            std::fprintf(stderr, "nexigen-recd: waitset failed\n");
            rec.log_error("waitset_failed");
            clean = false;
            break;
        }
    }
    drain_streams(options, frames->log, frames->metric, frames->trace, schema_sub, event_subs, rec,
                  video_drain);
    status.publish(rec, recorder::RecorderState::Stopped);
    rec.log_event("session_stopped");
    if (!rec.writer().close().has_value()) {
        clean = false;
        rec.log_error("session_close_failed");
    }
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
        return g_parse_error_exit;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    return run(options);
}
