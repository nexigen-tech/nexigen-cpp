// nexigen::observe — live-model JSON view definitions.
#include "live_model_views.hpp"

#include "live_model_offline.hpp"
#include "live_model_proc.hpp"
#include "nexigen/observe/live_model.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/observe/history.hpp>
#include <nexigen/observe/json_helpers.hpp>

namespace nexigen::observe {

using namespace detail;

namespace {

bool view_matches_app(const LiveSeriesView& view, std::string_view app) {
    if (view.key.empty()) return false;
    if (view.app_id == app) return true;
    return view.meter.find(app) != std::string::npos;
}

nlohmann::json series_section_entry_json(const LiveSeriesView& view, const TimeSeries& series) {
    return nlohmann::json{{"key", view.key},
                          {"metric", view.metric},
                          {"meter", view.meter},
                          {"unit", view.unit},
                          {"state", view.state},
                          {"labels", view.labels},
                          {"last_value", view.last_value},
                          {"series", series}};
}

const LivenessAssessment* find_assessment_in(const std::vector<LivenessAssessment>& assessments,
                                             std::string_view app) {
    for (const LivenessAssessment& candidate : assessments) {
        if (candidate.subject == app) return &candidate;
    }
    return nullptr;
}

const exec::SuiteStatusApp* find_suite_app_row_in(const exec::SuiteStatusSnapshot& em,
                                                  std::string_view app) {
    const std::uint32_t count = std::min<std::uint32_t>(em.app_count, 256U);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (em.apps[i].app_text() == app) return &em.apps[i];
    }
    return nullptr;
}

} // namespace

nlohmann::json LiveModel::sources_json() const {
    nlohmann::json array = nlohmann::json::array();
    for (const SourceSummary& source : sources_) {
        array.push_back(source);
    }
    return array;
}

nlohmann::json LiveModel::sm_groups_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json groups = nlohmann::json::array();
    const std::uint16_t count = std::min<std::uint16_t>(sm_.group_count, 256U);
    if (sm_present_) {
        for (std::uint16_t i = 0; i < count; ++i) {
            const contracts::SmGroupStatus& group = sm_.groups[i];
            groups.push_back(nlohmann::json{{"name", std::string(group.name_text())},
                                            {"state", std::string(group.state_text())},
                                            {"last_change_mono_ns", group.last_change_mono_ns},
                                            {"stale", !sm_fresh_}});
        }
    }
    return nlohmann::json{{"state", !sm_present_ ? "unavailable" : (sm_fresh_ ? "fresh" : "stale")},
                          {"fresh", sm_fresh_},
                          {"stale", sm_present_ && !sm_fresh_},
                          {"groups", groups}};
}

nlohmann::json LiveModel::overview_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json suites = nlohmann::json::array();
    for (std::uint32_t i = 0; i < std::min<std::uint32_t>(em_.app_count, 256U); ++i) {
        suites.push_back(nlohmann::json::object());
    }
    nlohmann::json apps = nlohmann::json::array();
    for (const LivenessAssessment& a : assessments_) {
        nlohmann::json item = nlohmann::json::object();
        to_json(item, a);
        apps.push_back(std::move(item));
    }
    nlohmann::json degradations = nlohmann::json::array();
    for (const ObserveDegradation d : degradations_) {
        degradations.push_back(to_string(d));
    }
    nlohmann::json recorder_causes = nlohmann::json::array();
    if (recorder_present_ && recorder_.state != recorder::RecorderState::Recording) {
        recorder_causes.push_back("state=" + recorder_state_);
    }
    if (recorder_present_ && recorder_.io_errors > 0U) recorder_causes.push_back("io_errors");
    if (recorder_present_ && recorder_.gaps_written > 0U) recorder_causes.push_back("gaps_written");
    return nlohmann::json{{"mode", mode_},
                          {"run_id", run_id_},
                          {"suite_id", suite_id_},
                          {"sources", sources_json()},
                          {"degradations", degradations},
                          {"apps", apps},
                          {"suite_state", em_state_},
                          {"phm_state", phm_state_},
                          {"sm_state", sm_state_},
                          {"recorder_state", recorder_state_},
                          {"recorder_causes", recorder_causes},
                          {"sm", sm_groups_json()},
                          {"utc_resolved", time_base_.resolved},
                          {"app_count", std::min<std::uint32_t>(em_.app_count, 256U)},
                          {"series_count", ring_->series_count()},
                          {"series_overflow", series_overflow_count_},
                          {"host_warnings", host_.warnings.size()},
                          {"suites", std::move(suites)}};
}

nlohmann::json LiveModel::health_json() const {
    std::lock_guard lock(model_mutex_);
    bool degraded = false;
    nlohmann::json checks = nlohmann::json::object();
    for (const SourceSummary& source : sources_) {
        checks[source.id] = source.state;
        if (!source.fresh && source.id != "Bridge" && source.id != "Probe") {
            degraded = true;
        }
    }
    return nlohmann::json{{"status", degraded ? "degraded" : "healthy"},
                          {"ready", ready_.load(std::memory_order_acquire)},
                          {"mode", mode_},
                          {"checks", std::move(checks)}};
}

nlohmann::json LiveModel::host_json() const {
    std::lock_guard lock(model_mutex_);
    return nlohmann::json(host_);
}

nlohmann::json LiveModel::suites_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json suites = nlohmann::json::array();
    if (!suite_id_.empty() || !run_id_.empty()) {
        suites.push_back(nlohmann::json{{"id", suite_id_.empty() ? run_id_ : suite_id_},
                                        {"run_id", run_id_},
                                        {"suite_state", em_state_},
                                        {"app_count", std::min<std::uint32_t>(em_.app_count, 256U)},
                                        {"module", "exec"}});
    }
    return nlohmann::json{{"suites", suites}, {"count", suites.size()}};
}

nlohmann::json LiveModel::suite_json(std::string_view id) const {
    std::lock_guard lock(model_mutex_);
    const std::string expected = suite_id_.empty() ? run_id_ : suite_id_;
    if (id != expected && id != run_id_) {
        return nlohmann::json::object();
    }
    nlohmann::json apps = nlohmann::json::array();
    for (std::uint32_t i = 0; i < std::min<std::uint32_t>(em_.app_count, 256U); ++i) {
        const exec::SuiteStatusApp& app = em_.apps[i];
        apps.push_back(nlohmann::json{{"name", std::string(app.app_text())},
                                      {"instance", std::string(app.instance_text())},
                                      {"pid", app.pid},
                                      {"attempt", app.attempt},
                                      {"phase", app.phase_reported()
                                                    ? std::string(contracts::to_string(app.phase))
                                                    : "unknown"},
                                      {"state", std::string(contracts::to_string(app.state))}});
    }
    return nlohmann::json{
        {"id", expected}, {"run_id", run_id_}, {"suite_state", em_state_}, {"apps", apps}};
}

nlohmann::json app_log_event_section(std::string_view app, std::string_view section,
                                     const std::string& base, const nlohmann::json& durable) {
    nlohmann::json filtered = nlohmann::json::array();
    for (const auto& record : durable.value("records", nlohmann::json::array())) {
        const std::string text = record.dump();
        if (app.empty() || text.find(std::string(app)) != std::string::npos) {
            filtered.push_back(record);
        }
    }
    if (section == "logs") return nlohmann::json{{"records", filtered}, {"source", base}};
    nlohmann::json events = nlohmann::json::array();
    for (const auto& record : filtered) {
        const std::string text = record.dump();
        if (text.find("event") != std::string::npos || text.find("state") != std::string::npos) {
            events.push_back(record);
        }
    }
    return nlohmann::json{{"events", events}, {"source", base}};
}

nlohmann::json LiveModel::app_section_json(std::string_view app, std::string_view section,
                                           const exec::SuiteStatusApp& row) const {
    if (section == "resources") {
        return nlohmann::json{{"pid", row.pid},
                              {"attempt", row.attempt},
                              {"restarts_used", row.restarts_used},
                              {"resources", nlohmann::json::object()}};
    }
    if (section == "metrics") {
        nlohmann::json metrics = nlohmann::json::array();
        for (const LiveSeriesView& view : series_) {
            if (!view_matches_app(view, app)) continue;
            const TimeSeries time_series = ring_->read_series(view.id);
            metrics.push_back(series_section_entry_json(view, time_series));
        }
        return nlohmann::json{{"series", metrics}};
    }
    if (section == "logs" || section == "events") {
        const std::string base = run_dir_.empty() ? session_path_ : run_dir_;
        return app_log_event_section(app, section, base, logs_json(200, "", ""));
    }
    if (section == "scheduling") {
        return nlohmann::json{{"scheduling", scheduling_json()}};
    }
    if (section == "attempts") {
        return nlohmann::json{
            {"attempts", nlohmann::json::array({nlohmann::json{
                             {"attempt", row.attempt}, {"restarts_used", row.restarts_used}}})}};
    }
    if (section == "manifest") {
        return nlohmann::json{
            {"manifest", nlohmann::json{{"app", std::string(app)},
                                        {"instance", std::string(row.instance_text())}}}};
    }
    return {};
}

nlohmann::json LiveModel::app_json(std::string_view suite, std::string_view app,
                                   std::string_view section) const {
    std::lock_guard lock(model_mutex_);
    const std::string expected = suite_id_.empty() ? run_id_ : suite_id_;
    if (suite != expected && suite != run_id_) {
        return nlohmann::json::object();
    }
    const LivenessAssessment* matched = find_assessment_in(assessments_, app);
    if (matched == nullptr) {
        return nlohmann::json::object();
    }
    nlohmann::json base = nlohmann::json::object();
    to_json(base, *matched);
    base["name"] = std::string(app);
    if (section.empty() || section == "overview") {
        return base;
    }
    const exec::SuiteStatusApp* row = find_suite_app_row_in(em_, app);
    if (row == nullptr) {
        return nlohmann::json::object();
    }
    const nlohmann::json extra = app_section_json(app, section, *row);
    if (extra.empty()) {
        return {};
    }
    for (const auto& [key, value] : extra.items()) {
        base[key] = value;
    }
    return base;
}

nlohmann::json LiveModel::scheduling_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json rows = nlohmann::json::array();
    const nlohmann::json metadata = read_json_file(run_dir_ + "/suite.json");
    for (const char* key : {"apps", "daemons"}) {
        const auto apps = metadata.find(key);
        if (apps == metadata.end() || !apps->is_array()) continue;
        for (const auto& app : *apps) {
            if (!app.is_object()) continue;
            nlohmann::json enriched = app;
            enrich_app_from_daemon_config(enriched, run_dir_);
            enrich_app_from_session_metadata(enriched, session_path_, run_dir_);
            nlohmann::json row =
                build_scheduling_row(proc_root_, cgroup_root_, em_, metadata, enriched);
            if (!row.is_null()) rows.push_back(std::move(row));
        }
    }
    return nlohmann::json{{"rows", rows},
                          {"cfs_only_label", "cpu.max (CFS only)"},
                          {"rt_accounting_label", "cpu.stat and /proc (RT)"}};
}

nlohmann::json LiveModel::logs_json(int limit, std::string_view level, std::string_view source,
                                    std::uint64_t since_ns, std::uint64_t until_ns) const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json records = nlohmann::json::array();
    const std::size_t cap = static_cast<std::size_t>(limit < 0 ? 0 : limit);
    for (const std::string& base : {run_dir_, session_path_}) {
        if (base.empty()) continue;
        for (const nlohmann::json& record :
             read_durable_logs(base, static_cast<std::uint32_t>(cap))) {
            if (records.size() >= cap) break;
            if (log_record_allowed(record, source, level, since_ns, until_ns)) {
                records.push_back(record);
            }
        }
    }
    return nlohmann::json{
        {"records", records}, {"limit", limit}, {"truncated", records.size() >= cap && cap > 0U}};
}

nlohmann::json LiveModel::sessions_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json sessions = nlohmann::json::array();
    const std::string base = session_path_.empty() ? run_dir_ + "/sessions" : session_path_;
    for (const std::string& name : session_directories(base)) {
        sessions.push_back(nlohmann::json{{"id", name}, {"path", base + "/" + name}});
    }
    return nlohmann::json{{"sessions", sessions}, {"offline", mode_ == "offline"}};
}

nlohmann::json LiveModel::session_json(std::string_view id) const {
    std::lock_guard lock(model_mutex_);
    const std::string base = session_path_.empty() ? run_dir_ + "/sessions" : session_path_;
    const std::string dir = base + "/" + std::string(id);
    std::error_code code;
    if (!std::filesystem::is_directory(dir, code)) {
        return nlohmann::json::object();
    }
    return nlohmann::json{{"id", std::string(id)},
                          {"path", dir},
                          {"manifest", read_json_file(dir + "/session.json")}};
}

nlohmann::json LiveModel::session_history_json(std::string_view id) const {
    std::lock_guard lock(model_mutex_);
    const std::string dir = session_directory(session_path_, run_dir_, id);
    std::error_code code;
    if (!std::filesystem::is_directory(dir, code)) {
        return nlohmann::json::object();
    }
    nlohmann::json records = nlohmann::json::array();
    nlohmann::json gaps = nlohmann::json::array();
    bool truncated = false;
    static_cast<void>(collect_session_history(dir, records, gaps, truncated));
    return nlohmann::json{{"id", std::string(id)},
                          {"path", dir},
                          {"manifest", read_json_file(dir + "/session.json")},
                          {"truncated", truncated},
                          {"records", records},
                          {"gaps", gaps}};
}

nlohmann::json LiveModel::metrics_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json series = nlohmann::json::array();
    for (const LiveSeriesView& view : series_) {
        if (view.key.empty()) {
            continue;
        }
        series.push_back(nlohmann::json{{"key", view.key},
                                        {"meter", view.meter},
                                        {"metric", view.metric},
                                        {"unit", view.unit},
                                        {"app_id", view.app_id},
                                        {"kind", view.kind},
                                        {"state", view.state},
                                        {"labels", view.labels},
                                        {"last_value", view.last_value},
                                        {"has_statistics", view.has_statistics},
                                        {"min", view.min_value},
                                        {"max", view.max_value},
                                        {"mean", view.mean},
                                        {"stddev", view.stddev},
                                        {"count", view.count}});
    }
    return nlohmann::json{{"series", series}, {"overflow", series_overflow_count_}};
}

nlohmann::json LiveModel::metric_series_json(std::string_view name) const {
    std::lock_guard lock(model_mutex_);
    for (const LiveSeriesView& view : series_) {
        if (view.key.empty() || (view.key != name && view.metric != name)) {
            continue;
        }
        nlohmann::json payload =
            nlohmann::json{{"key", view.key},       {"meter", view.meter},
                           {"metric", view.metric}, {"unit", view.unit},
                           {"kind", view.kind},     {"state", view.state},
                           {"labels", view.labels}, {"has_statistics", view.has_statistics},
                           {"min", view.min_value}, {"max", view.max_value},
                           {"mean", view.mean},     {"stddev", view.stddev},
                           {"count", view.count}};
        TimeSeries series = ring_->read_series(view.id);
        payload["series"] = series;
        return payload;
    }
    return nlohmann::json::object();
}

nlohmann::json LiveModel::observe_logs_json(const ObserveLog& log, std::uint64_t after_seq,
                                            core::LogLevel min_level, std::uint32_t limit) const {
    std::lock_guard lock(model_mutex_);
    const ObserveConsoleBatch batch = log.read_after(after_seq, min_level, limit);
    nlohmann::json records = nlohmann::json::array();
    for (const ObserveLogRecord& record : batch.records) {
        records.push_back(record);
    }
    nlohmann::json payload{{"records", records},
                           {"next_seq", batch.next_seq},
                           {"dropped", batch.dropped},
                           {"gap", batch.gap}};
    if (batch.gap) {
        SeriesGap gap{};
        gap.reason = GapReason::ClientResync;
        gap.start_mono_ns = 0;
        gap.end_mono_ns = 0;
        payload["gap_detail"] = gap;
    }
    return payload;
}

} // namespace nexigen::observe
