// nexigen::recorder — compiled JSON definitions for the daemon configuration.
//
// Declared in `recorder_daemon_config.hpp` with <nlohmann/json_fwd.hpp>
// (ADR 0034); the definition lives here so a consumer that does not serialise
// never compiles the parser.
#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/recorder/recorder_daemon_config.hpp>

namespace nexigen::recorder {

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
                       {"logs", config.logs},
                       {"metrics", config.metrics},
                       {"traces", config.traces},
                       {"events", config.events},
                       {"max_segment_bytes", config.max_segment_bytes},
                       {"retention_bytes", config.retention_bytes}};
}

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
    read_bool("logs", config.logs);
    read_bool("metrics", config.metrics);
    read_bool("traces", config.traces);
    read_bool("events", config.events);
    read_u64("max_segment_bytes", config.max_segment_bytes);
    read_u64("retention_bytes", config.retention_bytes);
}

} // namespace nexigen::recorder
