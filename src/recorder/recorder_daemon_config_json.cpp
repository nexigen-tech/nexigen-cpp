// nexigen::recorder — compiled JSON definitions for the daemon configuration.
//
// Declared in `recorder_daemon_config.hpp` with <nlohmann/json_fwd.hpp>
// (ADR 0034); the definition lives here so a consumer that does not serialise
// never compiles the parser.
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/recorder/recorder_daemon_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "generated/json_schema_validation.hpp"

namespace nexigen::recorder {

namespace {

[[nodiscard]] bool safe_run_id_char(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '-' || c == '_';
}

[[nodiscard]] bool safe_run_id(std::string_view id) noexcept {
    if (id.empty()) {
        return true;
    }
    if (id.size() > 128U) {
        return false;
    }
    if (id == "." || id == ".." || id.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : id) {
        if (!safe_run_id_char(c)) {
            return false;
        }
    }
    return true;
}

enum class JsonFieldType { String, Bool, U64, StringArray };

[[nodiscard]] bool json_string_array(const nlohmann::json& value) {
    if (!value.is_array()) {
        return false;
    }
    for (const auto& entry : value) {
        if (!entry.is_string()) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool field_matches_type(const nlohmann::json& value, JsonFieldType type) {
    switch (type) {
        case JsonFieldType::String:      return value.is_string();
        case JsonFieldType::Bool:        return value.is_boolean();
        case JsonFieldType::U64:         return value.is_number_unsigned();
        case JsonFieldType::StringArray: return json_string_array(value);
    }
    return false;
}

[[nodiscard]] bool valid_config_field_types(const nlohmann::json& document) {
    struct FieldSpec {
        const char* key;
        JsonFieldType type;
    };
    static constexpr FieldSpec fields[] = {
        {"session_root", JsonFieldType::String},
        {"service_log", JsonFieldType::String},
        {"service_metrics", JsonFieldType::String},
        {"service_traces", JsonFieldType::String},
        {"app_name", JsonFieldType::String},
        {"run_id", JsonFieldType::String},
        {"time_base_segment", JsonFieldType::String},
        {"event_services", JsonFieldType::StringArray},
        {"video_services", JsonFieldType::StringArray},
        {"video_raw_services", JsonFieldType::StringArray},
        {"video", JsonFieldType::Bool},
        {"logs", JsonFieldType::Bool},
        {"metrics", JsonFieldType::Bool},
        {"traces", JsonFieldType::Bool},
        {"events", JsonFieldType::Bool},
        {"video_frame_buffer_bytes", JsonFieldType::U64},
        {"max_segment_bytes", JsonFieldType::U64},
        {"retention_bytes", JsonFieldType::U64},
        {"lock_memory", JsonFieldType::Bool},
    };
    for (const FieldSpec& field : fields) {
        const auto it = document.find(field.key);
        if (it != document.end() && !field_matches_type(*it, field.type)) {
            return false;
        }
    }
    return true;
}

} // namespace

core::Status RecorderDaemonConfig::validate() const noexcept {
    if (session_root.empty() || max_segment_bytes == 0U || video_frame_buffer_bytes == 0U ||
        !safe_run_id(run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (video && run_id.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (service_log.empty() || service_metrics.empty() || service_traces.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!main_thread.validate().has_value() || !bg_thread.validate().has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

void to_json(nlohmann::json& j, const RecorderDaemonConfig& config) {
    j = nlohmann::json{{"session_root", config.session_root},
                       {"service_log", config.service_log},
                       {"service_metrics", config.service_metrics},
                       {"service_traces", config.service_traces},
                       {"app_name", config.app_name},
                       {"event_services", config.event_services},
                       {"video_services", config.video_services},
                       {"video_raw_services", config.video_raw_services},
                       {"video", config.video},
                       {"video_frame_buffer_bytes", config.video_frame_buffer_bytes},
                       {"run_id", config.run_id},
                       {"time_base_segment", config.time_base_segment},
                       {"logs", config.logs},
                       {"metrics", config.metrics},
                       {"traces", config.traces},
                       {"events", config.events},
                       {"max_segment_bytes", config.max_segment_bytes},
                       {"retention_bytes", config.retention_bytes},
                       {"main_thread", config.main_thread},
                       {"bg_thread", config.bg_thread},
                       {"lock_memory", config.lock_memory}};
}

namespace {

void read_placement_fields(const nlohmann::json& j, RecorderDaemonConfig& config) noexcept {
    if (const auto it = j.find("main_thread"); it != j.end()) {
        nexigen::runtime::from_json(*it, config.main_thread);
    }
    if (const auto it = j.find("bg_thread"); it != j.end()) {
        nexigen::runtime::from_json(*it, config.bg_thread);
    }
    if (const auto it = j.find("lock_memory"); it != j.end() && it->is_boolean()) {
        config.lock_memory = it->get<bool>();
    }
}

} // namespace

void from_json(const nlohmann::json& j, RecorderDaemonConfig& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read_string = [&j](const char* key, std::string& out) {
        if (const auto it = j.find(key); it != j.end() && it->is_string()) {
            out = it->get<std::string>();
        }
    };
    const auto read_bool = [&j](const char* key, bool& out) {
        if (const auto it = j.find(key); it != j.end() && it->is_boolean()) {
            out = it->get<bool>();
        }
    };
    const auto read_u64 = [&j](const char* key, std::uint64_t& out) {
        if (const auto it = j.find(key); it != j.end() && it->is_number_unsigned()) {
            out = it->get<std::uint64_t>();
        }
    };
    read_string("session_root", config.session_root);
    read_string("service_log", config.service_log);
    read_string("service_metrics", config.service_metrics);
    read_string("service_traces", config.service_traces);
    read_string("app_name", config.app_name);
    if (const auto it = j.find("event_services"); it != j.end() && it->is_array()) {
        config.event_services = it->get<std::vector<std::string>>();
    }
    if (const auto it = j.find("video_services"); it != j.end() && it->is_array()) {
        config.video_services = it->get<std::vector<std::string>>();
    }
    if (const auto it = j.find("video_raw_services"); it != j.end() && it->is_array()) {
        config.video_raw_services = it->get<std::vector<std::string>>();
    }
    read_bool("video", config.video);
    read_u64("video_frame_buffer_bytes", config.video_frame_buffer_bytes);
    read_string("run_id", config.run_id);
    read_string("time_base_segment", config.time_base_segment);
    read_bool("logs", config.logs);
    read_bool("metrics", config.metrics);
    read_bool("traces", config.traces);
    read_bool("events", config.events);
    read_u64("max_segment_bytes", config.max_segment_bytes);
    read_u64("retention_bytes", config.retention_bytes);
    read_placement_fields(j, config);
}

core::Status load_recorder_daemon_config(const std::string& path,
                                         RecorderDaemonConfig& config) noexcept {
    std::ifstream input(path);
    if (!input) {
        return std::unexpected(core::ErrorCode::NotFound);
    }
    const auto document = nlohmann::json::parse(input, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!valid_config_field_types(document)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_recorder_config(document, failure)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    RecorderDaemonConfig parsed = config;
    for (const char* key : {"main_thread", "bg_thread"}) {
        if (const auto it = document.find(key); it != document.end()) {
            nexigen::runtime::ThreadSpec staging =
                std::string_view(key) == "main_thread" ? parsed.main_thread : parsed.bg_thread;
            if (!nexigen::runtime::parse_thread_spec_json(*it, staging)) {
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
        }
    }
    from_json(document, parsed);
    const core::Status valid = parsed.validate();
    if (!valid.has_value()) {
        return valid;
    }
    config = std::move(parsed);
    return {};
}

} // namespace nexigen::recorder
