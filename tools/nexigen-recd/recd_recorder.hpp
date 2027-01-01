// nexigen-recd — private Recorder, session writer and sync helpers.
#pragma once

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
#include <nexigen/chrono/timestamp.hpp>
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
#include <nexigen/recorder/schema_declare.hpp>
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

#include "recd_options.hpp"

namespace nexigen::tools::recd {

using LogSub = com::Subscriber<logging::LogFrame, com::TransportHeader>;
using MetricSub = com::Subscriber<metrics::MetricFrame, com::TransportHeader>;
using TraceSub = com::Subscriber<tracing::SpanFrame, com::TransportHeader>;
using SchemaSub = com::Subscriber<com::SchemaDescriptor>;

[[nodiscard]] std::string channel_topic(std::string_view stream, std::string_view app);
[[nodiscard]] std::uint32_t schema_for(std::string_view stream) noexcept;
[[nodiscard]] std::string sanitize_topic(std::string_view text);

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

[[nodiscard]] std::optional<recorder::SessionWriter> open_session(const Options& options);
void sync_if_due(Recorder& rec, std::chrono::steady_clock::time_point& last_sync);
[[nodiscard]] std::optional<SchemaSub> open_schema_subscriber(const Options& options,
                                                              com::Node& node);
[[nodiscard]] bool open_video_drain(const Options& options, com::Node& node,
                                    recorder::SessionWriter& writer,
                                    std::optional<recorder::VideoDrain>& out);

} // namespace nexigen::tools::recd
