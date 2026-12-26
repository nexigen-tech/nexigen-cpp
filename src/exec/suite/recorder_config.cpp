// nexigen::exec — recorder section value helpers.
#include <nexigen/exec/suite/recorder_config.hpp>

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "../generated/json_schema_validation.hpp"

namespace nexigen::exec {

namespace {

[[nodiscard]] bool read_string_field(const nlohmann::json& j, const char* key, std::string& out) {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
}

[[nodiscard]] bool read_u64_field(const nlohmann::json& j, const char* key, std::uint64_t& out) {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_number_unsigned()) {
        return false;
    }
    out = it->get<std::uint64_t>();
    return true;
}

[[nodiscard]] bool read_bool_field(const nlohmann::json& j, const char* key, bool& out) {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        return false;
    }
    out = it->get<bool>();
    return true;
}

[[nodiscard]] bool read_string_array_field(const nlohmann::json& j, const char* key,
                                           std::vector<std::string>& out) {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_array()) {
        return false;
    }
    std::vector<std::string> values;
    for (const auto& entry : *it) {
        if (!entry.is_string()) {
            return false;
        }
        values.push_back(entry.get<std::string>());
    }
    out = std::move(values);
    return true;
}

[[nodiscard]] bool read_recorder_strings(const nlohmann::json& j, RecorderConfig& parsed) {
    return read_string_field(j, "process", parsed.process) &&
           read_string_field(j, "session_root", parsed.session_root) &&
           read_string_field(j, "time_base_segment", parsed.time_base_segment);
}

[[nodiscard]] bool read_recorder_numbers(const nlohmann::json& j, RecorderConfig& parsed) {
    return read_u64_field(j, "max_segment_bytes", parsed.max_segment_bytes) &&
           read_u64_field(j, "retention_bytes", parsed.retention_bytes) &&
           read_u64_field(j, "video_frame_buffer_bytes", parsed.video_frame_buffer_bytes);
}

[[nodiscard]] bool read_recorder_bools(const nlohmann::json& j, RecorderConfig& parsed) {
    return read_bool_field(j, "logs", parsed.logs) &&
           read_bool_field(j, "metrics", parsed.metrics) &&
           read_bool_field(j, "traces", parsed.traces) &&
           read_bool_field(j, "events", parsed.events) && read_bool_field(j, "video", parsed.video);
}

[[nodiscard]] bool read_recorder_lists(const nlohmann::json& j, RecorderConfig& parsed) {
    return read_string_array_field(j, "video_services", parsed.video_services) &&
           read_string_array_field(j, "video_raw_services", parsed.video_raw_services);
}

} // namespace

core::Status RecorderConfig::validate() const noexcept {
    if (process.empty() || max_segment_bytes == 0U || video_frame_buffer_bytes == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (session_root.find('\0') != std::string::npos ||
        time_base_segment.find('\0') != std::string::npos ||
        process.find('\0') != std::string::npos) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string RecorderConfig::to_string() const {
    return std::format(
        "RecorderConfig(process={}, session_root={}, max_segment_bytes={}, retention_bytes={}, "
        "logs={}, metrics={}, traces={}, events={}, video={}, video_services={}, "
        "video_raw_services={}, video_frame_buffer_bytes={}, time_base_segment={})",
        process, session_root, max_segment_bytes, retention_bytes, logs, metrics, traces, events,
        video, video_services.size(), video_raw_services.size(), video_frame_buffer_bytes,
        time_base_segment);
}

void to_json(nlohmann::json& j, const RecorderConfig& config) {
    j = nlohmann::json{
        {"process", config.process},
        {"session_root", config.session_root},
        {"max_segment_bytes", config.max_segment_bytes},
        {"retention_bytes", config.retention_bytes},
        {"logs", config.logs},
        {"metrics", config.metrics},
        {"traces", config.traces},
        {"events", config.events},
        {"video", config.video},
        {"video_services", config.video_services},
        {"video_raw_services", config.video_raw_services},
        {"video_frame_buffer_bytes", config.video_frame_buffer_bytes},
        {"time_base_segment", config.time_base_segment},
    };
}

void from_json(const nlohmann::json& j, RecorderConfig& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    RecorderConfig parsed = config;
    if (!read_recorder_strings(j, parsed) || !read_recorder_numbers(j, parsed) ||
        !read_recorder_bools(j, parsed) || !read_recorder_lists(j, parsed)) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_recorder_config(j, failure)) {
        // Empty session_root is accepted here so SuiteManifest can derive the
        // per-suite default after projection; the daemon loader enforces the
        // schema minLength before startup.
        const bool empty_session_root = std::string_view(failure.path) == "session_root" &&
                                        std::string_view(failure.keyword) == "minLength";
        if (!empty_session_root) {
            return;
        }
    }
    config = std::move(parsed);
}

} // namespace nexigen::exec
