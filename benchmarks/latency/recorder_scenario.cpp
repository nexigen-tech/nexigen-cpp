// nexigen latency benchmark — `recorder_capture_pwrite`.
//
// Appends records through the production `SessionWriter` into a session under
// the configured build directory. The writer copies into its preallocated
// segment buffer and writes the buffer with `::write` when it fills, so the
// measured distribution contains both the memcpy capture and the segment
// write. The session tree is removed after the run (change latency-baseline,
// scenario 2.4).
#include "scenarios.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>
#include <vector>

#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/recorder/channel_declare.hpp>
#include <nexigen/recorder/record_shard.hpp>
#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/storage_settings.hpp>

#include "clock.hpp"
#include "scenario_support.hpp"

namespace nexigen::latency {

namespace {

constexpr std::uint32_t schema_id = 1;
constexpr std::uint32_t channel_id = 1;
constexpr std::uint64_t publisher_id = 7;
constexpr std::size_t payload_bytes = 256;
constexpr std::uint64_t write_buffer_bytes = 64ULL * 1024ULL;

[[nodiscard]] std::filesystem::path session_root(const RunConfig& config) {
    std::error_code error;
    const std::filesystem::path base = std::filesystem::absolute(config.file_dir, error);
    return (error ? std::filesystem::path{config.file_dir} : base) / "latency-bench-session";
}

[[nodiscard]] recorder::StorageSettings make_settings(const std::filesystem::path& root) {
    recorder::StorageSettings settings{};
    settings.session_root = root.string();
    settings.session_id = "run";
    settings.max_segment_bytes = 1ULL << 30U;
    settings.index_stride_bytes = 64ULL * 1024ULL * 1024ULL;
    settings.index_interval_ns = 1'000'000'000ULL;
    settings.write_buffer_bytes = write_buffer_bytes;
    settings.index_buffer_bytes = 4ULL * 1024ULL;
    settings.max_record_bytes = payload_bytes * 4U;
    settings.min_free_bytes = 0;
    return settings;
}

[[nodiscard]] bool declare_stream(recorder::SessionWriter& writer) {
    recorder::SchemaDeclare schema{};
    schema.id = schema_id;
    schema.name = "nexigen.latency.Payload";
    schema.encoding = "jsonschema";
    schema.data = {0x7B, 0x7D}; // {}
    if (!writer.declare_schema(schema).has_value()) {
        return false;
    }
    recorder::ChannelDeclare channel{};
    channel.id = channel_id;
    channel.schema_id = schema_id;
    channel.topic = "latency/payload";
    channel.kind = recorder::DatasetKind::Telemetry;
    channel.message_encoding = "nexigen.pod";
    return writer.declare_channel(channel).has_value();
}

} // namespace

ScenarioOutcome run_recorder_capture_pwrite(const RunConfig& config, ScenarioStats& stats) {
    const std::filesystem::path root = session_root(config);
    std::error_code cleanup_error;
    std::filesystem::remove_all(root, cleanup_error);
    std::filesystem::create_directories(root, cleanup_error);
    if (cleanup_error) {
        return {false, "cannot create the benchmark session root"};
    }

    ScenarioOutcome outcome{false, "session writer was not created"};
    {
        auto writer = recorder::SessionWriter::create(make_settings(root));
        if (!writer.has_value()) {
            outcome = {false, "SessionWriter::create failed"};
        } else if (!declare_stream(*writer)) {
            outcome = {false, "schema/channel declaration failed"};
        } else {
            std::vector<std::byte> payload(payload_bytes);
            for (std::size_t index = 0; index < payload.size(); ++index) {
                payload[index] = static_cast<std::byte>(index & 0xFFU);
            }
            std::uint64_t event_ns = 0;
            std::uint64_t sequence = 0;
            outcome = collect_repeats(
                config, stats,
                [&](std::size_t warmup, std::uint64_t* samples, std::size_t measured) {
                    for (std::size_t index = 0; index < warmup; ++index) {
                        if (!writer
                                 ->append(recorder::RecordType::LogFrame, channel_id, payload,
                                          event_ns++, sequence++, publisher_id)
                                 .has_value()) {
                            return false;
                        }
                    }
                    for (std::size_t index = 0; index < measured; ++index) {
                        const std::uint64_t start = raw_monotonic_ns();
                        const core::Status appended =
                            writer->append(recorder::RecordType::LogFrame, channel_id, payload,
                                           event_ns++, sequence++, publisher_id);
                        const std::uint64_t end = raw_monotonic_ns();
                        samples[index] = end >= start ? end - start : 0U;
                        if (!appended.has_value()) {
                            return false;
                        }
                    }
                    return true;
                });
        }
    }

    std::filesystem::remove_all(root, cleanup_error);
    return outcome;
}

} // namespace nexigen::latency
