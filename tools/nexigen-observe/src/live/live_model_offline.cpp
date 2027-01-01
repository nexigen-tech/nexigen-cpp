// nexigen::observe — private live-model offline/session/log helpers and loaders.
#include "live_model_offline.hpp"

#include "live_model_proc.hpp"

#include "nexigen/observe/live_model.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/observe/history.hpp>
#include <nexigen/observe/json_helpers.hpp>

namespace nexigen::observe::detail {

std::uint64_t offline_metric_stamp(const nlohmann::json& item) {
    for (const char* key : {"mono_ns", "t_mono_ns", "commit_mono_ns"}) {
        const auto it = item.find(key);
        if (it != item.end() && it->is_number_unsigned()) return it->get<std::uint64_t>();
        if (it != item.end() && it->is_number_integer() && it->get<std::int64_t>() >= 0) {
            return static_cast<std::uint64_t>(it->get<std::int64_t>());
        }
    }
    return 0U;
}

nlohmann::json offline_metric_labels(const nlohmann::json& item) {
    const auto labels = item.find("labels");
    if (labels == item.end()) return nlohmann::json::array();
    if (labels->is_array()) return *labels;
    nlohmann::json out = nlohmann::json::array();
    if (labels->is_object()) {
        for (const auto& [key, value] : labels->items()) {
            out.push_back(nlohmann::json{
                {"key", key},
                {"value", value.is_string() ? value.get<std::string>() : value.dump()}});
        }
    }
    return out;
}

double offline_metric_value(const nlohmann::json& item) {
    const auto value = item.find("value");
    if (value != item.end() && value->is_number()) return value->get<double>();
    const auto last = item.find("last_value");
    if (last != item.end() && last->is_number()) return last->get<double>();
    return 0.0;
}

bool offline_metric_has_stats(const nlohmann::json& item) {
    for (const char* key : {"min", "max", "stddev", "count"}) {
        const auto it = item.find(key);
        if (it == item.end() || !it->is_number()) return false;
    }
    return true;
}

void merge_missing_field(nlohmann::json& app, const nlohmann::json& source, const char* key) {
    if (!app.contains(key) && source.is_object() && source.contains(key)) {
        app[key] = source[key];
    }
}

void merge_app_overrides(nlohmann::json& app, const nlohmann::json& document) {
    if (!document.is_object()) return;
    for (const char* key :
         {"lock_memory", "memory_limit_mb", "memory_max_mb", "memory_limit_bytes", "cpu_quota_us",
          "cpu_period_us", "policy", "priority", "nice", "cpus"}) {
        merge_missing_field(app, document, key);
    }
    const auto threads = document.find("threads");
    if (threads != document.end() && threads->is_object()) {
        const std::pair<const char*, const char*> mappings[] = {{"main", "main_thread"},
                                                                {"main_thread", "main_thread"},
                                                                {"bg", "bg_thread"},
                                                                {"bg_thread", "bg_thread"}};
        for (const auto& [source_key, target_key] : mappings) {
            const auto value = threads->find(source_key);
            if (value != threads->end() && value->is_object() && !app.contains(target_key)) {
                app[target_key] = *value;
            }
        }
    }
    for (const char* key : {"thread_apply_report", "service_flags"}) {
        const auto value = document.find(key);
        if (value != document.end() && value->is_object()) app[key] = *value;
    }
}

std::string daemon_settings_dir(const nlohmann::json& app, const std::string& run_dir) {
    const std::string* explicit_dir = json_string(app, "instance_dir");
    if (explicit_dir != nullptr && !explicit_dir->empty()) {
        return *explicit_dir + "/settings";
    }
    const std::string* name = json_string(app, "name");
    if (name == nullptr) name = json_string(app, "app");
    if (name == nullptr || name->empty() || run_dir.empty()) return {};
    const std::string* instance = json_string(app, "instance");
    const std::string suffix = instance == nullptr || instance->empty() ? "1" : *instance;
    return run_dir + "/" + *name + "/" + suffix + "/settings";
}

void merge_daemon_settings_file(nlohmann::json& app, const std::filesystem::path& path) {
    if (path.extension() != ".json") return;
    merge_app_overrides(app, read_json_file(path.string()));
}

void enrich_app_from_daemon_config(nlohmann::json& app, const std::string& run_dir) {
    const std::string settings = daemon_settings_dir(app, run_dir);
    if (settings.empty()) return;
    std::error_code code;
    std::filesystem::directory_iterator it(settings, code);
    if (code) return;
    int inspected = 0;
    for (const auto& entry : it) {
        if (inspected >= 16) break;
        if (!entry.is_regular_file(code) || code) continue;
        ++inspected;
        merge_daemon_settings_file(app, entry.path());
    }
}

const std::string* report_owner(const nlohmann::json& entry) {
    const std::string* owner = json_string(entry, "app");
    if (owner == nullptr) owner = json_string(entry, "name");
    if (owner == nullptr) owner = json_string(entry, "process");
    return owner;
}

void apply_report_entry(nlohmann::json& app, const nlohmann::json& entry,
                        const std::string& label) {
    if (!entry.is_object()) return;
    const std::string* owner = report_owner(entry);
    if (owner != nullptr && *owner != label) return;
    const auto nested = entry.find("report");
    app["thread_apply_report"] = nested != entry.end() && nested->is_object() ? *nested : entry;
}

std::vector<std::string> session_metadata_files(const std::string& session_path,
                                                const std::string& run_dir) {
    std::vector<std::string> files;
    if (!session_path.empty()) {
        files.push_back(session_path + "/session.json");
        std::error_code code;
        std::filesystem::directory_iterator it(session_path, code);
        if (!code) {
            int seen = 0;
            for (const auto& entry : it) {
                if (seen >= 16) break;
                if (entry.is_directory(code)) {
                    ++seen;
                    files.push_back((entry.path() / "session.json").string());
                }
            }
        }
    }
    if (!run_dir.empty()) files.push_back(run_dir + "/session.json");
    return files;
}

void merge_session_app_entries(nlohmann::json& app, const nlohmann::json& doc,
                               const std::string& label) {
    const auto apps = doc.find("apps");
    if (apps == doc.end() || !apps->is_array()) return;
    for (const auto& entry : *apps) {
        const std::string* entry_name = json_string(entry, "name");
        if (entry_name == nullptr) entry_name = json_string(entry, "app");
        if (entry_name != nullptr && *entry_name == label) {
            merge_app_overrides(app, entry);
            return;
        }
    }
}

void merge_session_reports(nlohmann::json& app, const nlohmann::json& doc,
                           const std::string& label) {
    for (const char* key : {"thread_apply_reports", "apply_reports"}) {
        const auto reports = doc.find(key);
        if (reports == doc.end()) continue;
        if (reports->is_object()) {
            const auto match = reports->find(label);
            if (match != reports->end()) apply_report_entry(app, *match, label);
        } else if (reports->is_array()) {
            for (const auto& entry : *reports)
                apply_report_entry(app, entry, label);
        }
    }
}

void enrich_app_from_session_metadata(nlohmann::json& app, const std::string& session_path,
                                      const std::string& run_dir) {
    const std::string* label_ptr = json_string(app, "name");
    if (label_ptr == nullptr) label_ptr = json_string(app, "app");
    if (label_ptr == nullptr || label_ptr->empty()) return;
    const std::string label = *label_ptr;
    for (const std::string& file : session_metadata_files(session_path, run_dir)) {
        const nlohmann::json doc = read_json_file(file);
        if (!doc.is_object()) continue;
        merge_app_overrides(app, doc);
        merge_session_app_entries(app, doc, label);
        merge_session_reports(app, doc, label);
    }
}

std::uint64_t plain_mono_stamp(const nlohmann::json& object) {
    for (const char* key : {"mono_ns", "t_mono_ns", "commit_mono_ns"}) {
        const auto it = object.find(key);
        if (it != object.end() && it->is_number_unsigned()) return it->get<std::uint64_t>();
        if (it != object.end() && it->is_number_integer() && it->get<std::int64_t>() >= 0) {
            return static_cast<std::uint64_t>(it->get<std::int64_t>());
        }
    }
    return 0U;
}

std::uint64_t log_record_stamp(const nlohmann::json& record) {
    const std::uint64_t stamp = plain_mono_stamp(record);
    if (stamp != 0U) return stamp;
    if (record.contains("record") && record["record"].is_object()) {
        return plain_mono_stamp(record["record"]);
    }
    return 0U;
}
bool log_source_matches(const nlohmann::json& record, std::string_view source) {
    if (source.empty()) return true;
    return record.dump().find(std::string(source)) != std::string::npos;
}

bool log_level_matches(const nlohmann::json& record, std::string_view level) {
    const auto level_it = record.find("level");
    if (!level.empty() && level_it != record.end() && level_it->is_string() &&
        level_it->get<std::string>() < std::string(level)) {
        return false;
    }
    return true;
}

bool log_stamp_in_range(std::uint64_t stamp, std::uint64_t since_ns, std::uint64_t until_ns) {
    if (since_ns != 0U && (stamp == 0U || stamp < since_ns)) return false;
    if (until_ns != 0U && (stamp == 0U || stamp > until_ns)) return false;
    return true;
}

bool log_record_allowed(const nlohmann::json& record, std::string_view source,
                        std::string_view level, std::uint64_t since_ns, std::uint64_t until_ns) {
    if (!log_source_matches(record, source)) return false;
    if (!log_level_matches(record, level)) return false;
    return log_stamp_in_range(log_record_stamp(record), since_ns, until_ns);
}

std::string session_directory(const std::string& session_path, const std::string& run_dir,
                              std::string_view id) {
    const std::string base = session_path.empty() ? run_dir + "/sessions" : session_path;
    return base + "/" + std::string(id);
}

void fallback_session_artifacts(const std::string& dir, nlohmann::json& records,
                                nlohmann::json& gaps) {
    std::error_code code;
    std::vector<std::string> files;
    std::filesystem::directory_iterator it(dir, code);
    if (!code) {
        for (const auto& entry : it) {
            if (entry.is_regular_file(code)) files.push_back(entry.path().filename().string());
        }
    }
    std::sort(files.begin(), files.end());
    for (const std::string& file : files) {
        if (records.size() < 200U) {
            records.push_back(nlohmann::json{{"kind", "artifact"}, {"file", file}});
        }
    }
    if (gaps.empty()) {
        gaps.push_back(
            nlohmann::json{{"reason", "boundary"}, {"detail", "offline session inventory"}});
    }
}

bool collect_session_history(const std::string& dir, nlohmann::json& records, nlohmann::json& gaps,
                             bool& truncated) {
    const auto tailed = tail_session_page(dir, 200U);
    if (tailed.has_value() && (!tailed->records.empty() || !tailed->gaps.empty())) {
        records = tailed->records;
        gaps = tailed->gaps;
        truncated = tailed->truncated;
    } else {
        const auto offline = read_session_offline_page(dir, 200U);
        if (offline.has_value() && (!offline->records.empty() || !offline->gaps.empty())) {
            records = offline->records;
            gaps = offline->gaps;
            truncated = offline->truncated;
        }
    }
    if (records.empty()) {
        fallback_session_artifacts(dir, records, gaps);
        return false;
    }
    return true;
}

} // namespace nexigen::observe::detail

namespace nexigen::observe {

using namespace detail;

void LiveModel::load_offline_metrics() {
    for (const std::string& base : {run_dir_, session_path_}) {
        if (base.empty()) continue;
        for (const nlohmann::json& wrapper : read_artifact_records(base, "metricsd", 200U)) {
            if (wrapper.is_object() && wrapper.contains("record") &&
                wrapper["record"].is_object()) {
                ingest_offline_metric_record(wrapper["record"]);
            } else if (wrapper.is_object()) {
                ingest_offline_metric_record(wrapper);
            }
        }
    }
}

void LiveModel::ingest_offline_metric_record(const nlohmann::json& item) {
    if (!item.is_object()) return;
    const std::string* metric = json_string(item, "metric");
    if (metric == nullptr) metric = json_string(item, "name");
    if (metric == nullptr || metric->empty()) return;
    const std::string* app_id = json_string(item, "app_id");
    if (app_id == nullptr) app_id = json_string(item, "app");
    const std::string app = app_id == nullptr ? std::string{} : *app_id;
    const nlohmann::json labels = offline_metric_labels(item);
    const std::string labels_text = labels.dump();
    const std::int32_t admitted =
        ensure_offline_metric_view(item, *metric, app, labels, labels_text);
    if (admitted >= 0) {
        append_offline_metric_sample(static_cast<std::uint32_t>(admitted), item);
    }
}

std::int32_t LiveModel::ensure_offline_metric_view(const nlohmann::json& item,
                                                   const std::string& metric,
                                                   const std::string& app,
                                                   const nlohmann::json& labels,
                                                   const std::string& labels_text) {
    const std::string key = "metricsd/" + metric + "/" + app + "/" + labels_text;
    const auto found = series_index_.find(key);
    if (found != series_index_.end()) return static_cast<std::int32_t>(found->second);
    const std::int32_t admitted = ring_->admit_series(key, labels_text);
    if (admitted < 0) {
        ++series_overflow_count_;
        return -1;
    }
    series_index_[key] = static_cast<std::uint32_t>(admitted);
    LiveSeriesView& view = series_[static_cast<std::size_t>(admitted)];
    view.key = key;
    view.metric = metric;
    const std::string* meter = json_string(item, "meter");
    view.meter = meter == nullptr ? "metricsd" : *meter;
    const std::string* unit = json_string(item, "unit");
    view.unit = unit == nullptr ? "" : *unit;
    const std::string* kind = json_string(item, "kind");
    view.kind = kind == nullptr ? "offline" : *kind;
    view.app_id = app;
    view.labels_text = labels_text;
    view.labels = labels;
    return admitted;
}

void LiveModel::append_offline_metric_sample(std::uint32_t id, const nlohmann::json& item) {
    if (id >= series_.size()) return;
    LiveSeriesView& view = series_[id];
    LiveSample sample{};
    const std::uint64_t stamp = offline_metric_stamp(item);
    sample.t_mono_ns = static_cast<std::int64_t>(stamp);
    sample.t_utc_ns = utc_from_mono(stamp);
    sample.value = offline_metric_value(item);
    if (offline_metric_has_stats(item)) {
        sample.has_stats = true;
        sample.min_value = item["min"].get<double>();
        sample.max_value = item["max"].get<double>();
        sample.stddev = item["stddev"].get<double>();
        sample.count = item["count"].get<std::uint64_t>();
        view.has_statistics = true;
        view.min_value = sample.min_value;
        view.max_value = sample.max_value;
        view.stddev = sample.stddev;
        view.count = sample.count;
    }
    ring_->append_point(id, sample);
    view.last_value = sample.value;
    view.last_update_mono_ns = stamp;
    view.last_update_utc_ns = sample.t_utc_ns;
    view.state = "offline";
}

void LiveModel::load_context_files() {
    std::uint64_t publish_ms = 0U;
    for (const std::string& base : {run_dir_, session_path_}) {
        if (base.empty()) {
            continue;
        }
        const nlohmann::json doc = read_json_file(base + "/suite.json");
        if (run_id_.empty()) {
            run_id_ = file_text_field(doc, "run_id");
        }
        if (suite_id_.empty()) {
            suite_id_ = file_text_field(doc, "suite_id");
        }
        const auto bridge = doc.find("metrics_bridge");
        if (bridge != doc.end() && bridge->is_object()) {
            const auto interval = bridge->find("publish_interval_ms");
            if (interval != bridge->end() && interval->is_number_unsigned()) {
                publish_ms = std::max(publish_ms, interval->get<std::uint64_t>());
            }
        }
    }
    if (publish_ms == 0U) {
        bridge_ttl_ns_ = 15000000000ULL;
    } else {
        const std::uint64_t derived = std::uint64_t{3} * publish_ms * std::uint64_t{1000000};
        bridge_ttl_ns_ = std::max(derived, std::uint64_t{5000000000});
    }
}

} // namespace nexigen::observe
