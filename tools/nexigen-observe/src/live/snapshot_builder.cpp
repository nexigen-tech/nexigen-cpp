// nexigen::observe — headless snapshot JSON and offline artifact builder.
#include "nexigen/observe/snapshot_builder.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include <nlohmann/json.hpp>

#include "nexigen/observe/history.hpp"
#include "nexigen/observe/host_collector.hpp"
#include "nexigen/observe/json_helpers.hpp"
#include "nexigen/observe/live_model.hpp"
#include "nexigen/observe/live_ring.hpp"
#include "nexigen/observe/time_base_info.hpp"

namespace nexigen::observe {

namespace {

nlohmann::json read_object(const std::string& path) {
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        return nlohmann::json::object();
    }
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    return parsed.is_object() ? parsed : nlohmann::json::object();
}

bool path_under(const std::filesystem::path& candidate, const std::filesystem::path& base) {
    std::error_code code;
    const std::filesystem::path c = std::filesystem::absolute(candidate, code).lexically_normal();
    if (code) {
        return false;
    }
    const std::filesystem::path b = std::filesystem::absolute(base, code).lexically_normal();
    if (code) {
        return false;
    }
    auto c_it = c.begin();
    for (auto b_it = b.begin(); b_it != b.end(); ++b_it, ++c_it) {
        if (c_it == c.end() || *c_it != *b_it) {
            return false;
        }
    }
    return true;
}

std::vector<std::string> list_sessions(const std::string& base) {
    std::vector<std::string> ids;
    if (base.empty()) {
        return ids;
    }
    std::error_code code;
    if (std::filesystem::is_regular_file(base + "/session.json", code)) {
        ids.push_back(std::filesystem::path(base).filename().string());
        return ids;
    }
    std::filesystem::directory_iterator it(base, code);
    if (code) {
        return ids;
    }
    for (const auto& entry : it) {
        if (entry.is_directory(code)) {
            ids.push_back(entry.path().filename().string());
        }
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

std::string session_root(const ObserveConfig& config) {
    if (!config.session_path.empty()) {
        std::error_code code;
        if (std::filesystem::is_regular_file(config.session_path + "/session.json", code)) {
            return std::filesystem::path(config.session_path).parent_path().string();
        }
        return config.session_path;
    }
    return config.run_dir.empty() ? "" : config.run_dir + "/sessions";
}

nlohmann::json build_overview(const ObserveConfig& config, const nlohmann::json& metadata,
                              const HostSnapshot& host) {
    const std::string mode = config.mode == ObserveRunMode::Offline ? "offline" : "snapshot";
    nlohmann::json sources = nlohmann::json::array();
    for (const char* id :
         {"EM", "PHM", "SM", "Recorder", "Metrics", "TimeBase", "Bridge", "Probe"}) {
        sources.push_back(nlohmann::json{{"id", id},
                                         {"state", "unavailable"},
                                         {"fresh", false},
                                         {"last_update_mono_ns", 0},
                                         {"last_update_utc_ns", nullptr},
                                         {"age_ns", 0},
                                         {"ttl_ns", 0},
                                         {"degradation", "offline"},
                                         {"read_only", true}});
    }
    const bool host_available = !host.sources.empty();
    sources.push_back(nlohmann::json{{"id", "HostL1"},
                                     {"state", host_available ? "fresh" : "unavailable"},
                                     {"fresh", host_available},
                                     {"last_update_mono_ns", host.generated_mono_ns},
                                     {"last_update_utc_ns", nullptr},
                                     {"age_ns", 0},
                                     {"ttl_ns", 3000000000ULL},
                                     {"degradation", host_available ? "" : "offline"},
                                     {"read_only", true}});
    return nlohmann::json{
        {"mode", mode},
        {"run_id", metadata.value("run_id", "")},
        {"suite_id", metadata.value("suite_id", "")},
        {"sources", sources},
        {"degradations", nlohmann::json::array({"EmUnavailable", "PhmUnavailable", "SmUnavailable",
                                                "RecorderUnavailable", "TimeBaseLost",
                                                "UtcUnresolved", "ProbeUnavailable"})},
        {"apps", nlohmann::json::array()},
        {"series_count", 0},
        {"utc_resolved", false}};
}

nlohmann::json build_suites(const nlohmann::json& metadata) {
    nlohmann::json suites = nlohmann::json::array();
    if (metadata.is_object() && !metadata.empty()) {
        suites.push_back(
            nlohmann::json{{"id", metadata.value("suite_id", "")},
                           {"run_id", metadata.value("run_id", "")},
                           {"suite_state", "unknown"},
                           {"app_count", metadata.contains("apps") && metadata["apps"].is_array()
                                             ? metadata["apps"].size()
                                             : 0U}});
    }
    return suites;
}

nlohmann::json build_apps(const nlohmann::json& metadata) {
    nlohmann::json apps = nlohmann::json::array();
    if (!metadata.contains("apps") || !metadata["apps"].is_array()) {
        return apps;
    }
    for (const auto& app : metadata["apps"]) {
        if (!app.is_object()) {
            continue;
        }
        apps.push_back(nlohmann::json{{"name", app.value("name", "")},
                                      {"instance", app.value("instance", "")},
                                      {"phase", "unknown"},
                                      {"state", "unavailable"},
                                      {"derived_liveness", "unavailable"}});
    }
    return apps;
}

nlohmann::json read_session_summary(const std::string& path, std::uint32_t limit) {
    nlohmann::json records = nlohmann::json::array();
    nlohmann::json gaps = nlohmann::json::array();
    bool truncated = false;
    const auto tailed = tail_session_page(path, limit);
    if (tailed.has_value() && (!tailed->records.empty() || !tailed->gaps.empty())) {
        records = tailed->records;
        gaps = tailed->gaps;
        truncated = tailed->truncated;
    } else {
        const auto offline = read_session_offline_page(path, limit);
        if (offline.has_value() && (!offline->records.empty() || !offline->gaps.empty())) {
            records = offline->records;
            gaps = offline->gaps;
            truncated = offline->truncated;
        }
    }
    if (records.empty()) {
        std::error_code code;
        std::vector<std::string> files;
        for (const auto& entry : std::filesystem::directory_iterator(path, code)) {
            if (!code && entry.is_regular_file(code)) {
                files.push_back(entry.path().filename().string());
            }
        }
        std::sort(files.begin(), files.end());
        for (const std::string& file : files) {
            if (records.size() >= limit) break;
            records.push_back(nlohmann::json{{"kind", "artifact"}, {"file", file}});
        }
        if (gaps.empty()) {
            gaps.push_back(
                nlohmann::json{{"reason", "boundary"}, {"detail", "offline session inventory"}});
        }
    }
    return nlohmann::json{{"truncated", truncated}, {"records", records}, {"gaps", gaps}};
}

nlohmann::json build_sessions(const ObserveConfig& config) {
    nlohmann::json sessions = nlohmann::json::array();
    const std::string base = session_root(config);
    for (const std::string& id : list_sessions(base)) {
        std::string path = base + "/" + id;
        std::error_code code;
        if (std::filesystem::is_regular_file(config.session_path + "/session.json", code) &&
            !config.session_path.empty()) {
            path = config.session_path;
        }
        nlohmann::json item{
            {"id", id}, {"path", path}, {"manifest", read_object(path + "/session.json")}};
        const nlohmann::json summary = read_session_summary(path, 200U);
        item["records"] = summary["records"];
        item["gaps"] = summary["gaps"];
        item["truncated"] = summary["truncated"];
        sessions.push_back(std::move(item));
    }
    return sessions;
}

} // namespace

core::Status build_snapshot_json(const ObserveConfig& config, std::string& json_out,
                                 std::string& error) {
    std::error_code code;
    if (!config.run_dir.empty() && !std::filesystem::exists(config.run_dir, code)) {
        error = "snapshot run directory is unreadable";
        return std::unexpected(core::ErrorCode::NotFound);
    }
    if (!config.session_path.empty() && !std::filesystem::exists(config.session_path, code)) {
        error = "snapshot session path is unreadable";
        return std::unexpected(core::ErrorCode::NotFound);
    }
    const std::string metadata_path = !config.run_dir.empty() ? config.run_dir + "/suite.json"
                                                              : config.session_path + "/suite.json";
    const nlohmann::json metadata = read_object(metadata_path);
    HostCollector collector{};
    const HostSnapshot host = collector.collect(observe_mono_now_ns());
    TimeBaseInfo time_base{};
    nlohmann::json time_base_json;
    to_json(time_base_json, time_base);
    const std::string mode = config.mode == ObserveRunMode::Offline ? "offline" : "snapshot";
    nlohmann::json document = nlohmann::json::object();
    document["schema_version"] = std::string(kObserveSchemaVersion);
    document["generated_mono_ns"] = observe_mono_now_ns();
    document["time_base"] = time_base_json;
    document["mode"] = mode;
    document["overview"] = build_overview(config, metadata, host);
    nlohmann::json host_json;
    to_json(host_json, host);
    document["host"] = std::move(host_json);
    document["suites"] = build_suites(metadata);
    document["apps"] = build_apps(metadata);
    document["sessions"] = build_sessions(config);
    const std::string log_base = !config.run_dir.empty() ? config.run_dir : config.session_path;
    document["logs"] = nlohmann::json(read_durable_logs(log_base, 200U));
    json_out = document.dump(2) + "\n";
    return {};
}

core::Status validate_snapshot_output_path(const ObserveConfig& config, const std::string& path,
                                           std::string& error) {
    if (path.empty()) {
        return {};
    }
    const std::filesystem::path output(path);
    for (const std::string& monitored : {config.run_dir, config.session_path}) {
        if (!monitored.empty() && path_under(output, std::filesystem::path(monitored))) {
            error = "snapshot output path lies inside a monitored run/session directory";
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    return {};
}

core::Status write_snapshot_output(const ObserveConfig& config, const std::string& json_text,
                                   std::string& error) {
    if (config.snapshot_out.empty()) {
        return {};
    }
    if (const core::Status valid =
            validate_snapshot_output_path(config, config.snapshot_out, error);
        !valid) {
        return valid;
    }
    std::ofstream file(config.snapshot_out, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!file) {
        error = "cannot open snapshot output path";
        return std::unexpected(core::ErrorCode::SystemError);
    }
    file.write(json_text.data(), static_cast<std::streamsize>(json_text.size()));
    file.flush();
    if (!file) {
        file.close();
        std::error_code code;
        static_cast<void>(std::filesystem::remove(config.snapshot_out, code));
        error = "snapshot output write failed";
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

} // namespace nexigen::observe
