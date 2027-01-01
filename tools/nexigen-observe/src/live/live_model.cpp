// nexigen::observe — live model implementation (liveness, sources, ingest).
#include "nexigen/observe/live_model.hpp"

#include "live_model_proc.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/metrics/descriptive_statistics.hpp>
#include <nexigen/observe/history.hpp>
#include <nexigen/observe/json_helpers.hpp>

namespace nexigen::observe {

using namespace detail;

namespace {

std::string assessment_suite_state(const exec::SuiteStatusApp& app, bool offline) {
    return offline ? "offline" : std::string(contracts::to_string(app.state));
}

bool assessment_terminal(const exec::SuiteStatusApp& app, bool offline) {
    return !offline &&
           (app.state == contracts::AppState::Exited || app.state == contracts::AppState::Stopped ||
            app.state == contracts::AppState::Failed);
}

std::string assessment_phase(const exec::SuiteStatusApp& app, bool offline) {
    return !offline && app.phase_reported() ? std::string(contracts::to_string(app.phase))
                                            : "unknown";
}

std::string assessment_phm_state(bool present, bool fresh) {
    return !present ? "unavailable" : (fresh ? "ok" : "stale");
}

struct AppAssessmentBase {
    bool offline = false;
    bool em_present = false;
    bool em_fresh = false;
    bool proc_readable = false;
    bool proc_present = false;
    bool phm_present = false;
    bool phm_fresh = false;
};

void fill_app_assessment_base(LivenessAssessment& a, const exec::SuiteStatusApp& app,
                              const AppAssessmentBase& base) {
    a.em_present = base.offline ? false : base.em_present;
    a.em_fresh = base.offline ? false : base.em_fresh;
    a.em_state = assessment_suite_state(app, base.offline);
    a.em_terminal = assessment_terminal(app, base.offline);
    a.pid = app.pid;
    a.start_ticks = app.start_ticks;
    a.proc_readable = base.proc_readable;
    a.proc_present = base.proc_present;
    a.application_phase = assessment_phase(app, base.offline);
    a.phm_present = base.phm_present;
    a.phm_fresh = base.phm_fresh;
    a.phm_state = assessment_phm_state(base.phm_present, base.phm_fresh);
    a.supervision = "not_supervised";
    a.health = "unavailable";
}

void apply_phm_process_fields(LivenessAssessment& a, const phm::PhmProcessStatus& process,
                              std::uint64_t checkpoint_rejections) {
    a.phm_supervised = true;
    a.supervision = std::string(phm::to_string(process.supervision));
    a.health = std::string(phm::to_string(process.health));
    a.health_reported = process.health_reported != 0U;
    a.claim_required = process.claim_required != 0U;
    a.claim_verified = process.claim_verified != 0U;
    a.checkpoint_rejections_total = checkpoint_rejections;
    a.has_checkpoint = process.has_checkpoint != 0U;
    a.suspended = process.suspended != 0U;
    a.checkpoints_accepted_total = process.checkpoints_accepted_total;
    a.last_checkpoint_id = process.last_checkpoint_id;
    a.last_checkpoint_mono_ns = process.last_checkpoint_mono_ns;
    a.phm_state = "supervised";
}

bool record_checkpoint_label(const nlohmann::json& label, std::uint64_t count,
                             std::map<std::string, std::uint64_t>& out) {
    if (!label.is_object()) return false;
    const std::string* key = json_string(label, "key");
    const std::string* name = json_string(label, "value");
    if (key == nullptr || name == nullptr) return false;
    if (*key == "process" || *key == "app" || *key == "app_name" || *key == "app_id" ||
        *key == "name") {
        out[*name] = count;
        return true;
    }
    return false;
}

bool fill_offline_source_summary(SourceSummary& s, const std::string& mode, bool host_any,
                                 std::uint64_t ttl) {
    if (mode != "live" && s.id != "HostL1") {
        s.state = "offline";
        s.fresh = false;
        s.last_update_utc_ns = INT64_MIN;
        s.ttl_ns = ttl;
        s.degradation = "offline";
        return true;
    }
    if (mode != "live" && s.id == "HostL1" && !host_any) {
        s.state = "unavailable";
        s.fresh = false;
        s.ttl_ns = ttl;
        s.degradation = "offline";
        return true;
    }
    return false;
}

} // namespace

std::uint64_t observe_mono_now_ns() noexcept {
    return now_mono_raw();
}

namespace {

bool load_offline_app_row(const nlohmann::json& app, exec::SuiteStatusApp& row) {
    if (!app.is_object()) return false;
    const std::string* name = json_string(app, "name");
    if (name == nullptr) name = json_string(app, "app");
    if (name == nullptr || name->empty()) return false;
    row = exec::SuiteStatusApp{};
    row.set_app(*name);
    const std::string* instance = json_string(app, "instance");
    row.set_instance(instance == nullptr ? *name : *instance);
    const auto pid = app.find("pid");
    if (pid != app.end() && pid->is_number_unsigned()) {
        row.pid = static_cast<std::uint32_t>(pid->get<std::uint64_t>());
    }
    row.state = nexigen::contracts::AppState::Unknown;
    row.set_phase_reported(false);
    return true;
}

void load_offline_apps(const nlohmann::json& doc, exec::SuiteStatusSnapshot& em) {
    if (!doc.is_object()) return;
    const auto apps = doc.find("apps");
    if (apps == doc.end() || !apps->is_array()) return;
    std::uint16_t count = 0U;
    for (const auto& app : *apps) {
        if (count >= exec::kMaxSuiteStatusApps) continue;
        if (!load_offline_app_row(app, em.apps[count])) continue;
        ++count;
    }
    em.app_count = count;
}

} // namespace

LiveModel::LiveModel(const ObserveConfig& config) : config_(config) {
    LiveRingConfig ring_config{};
    ring_config.sample_interval_ms = config.sample_interval_ms;
    ring_config.window_minutes = config.live_window_minutes;
    ring_config.max_series = config.max_series;
    ring_ = std::make_unique<LiveRing>(ring_config);
    series_.resize(config.max_series);
    for (std::uint32_t i = 0; i < config.max_series; ++i) {
        series_[i].id = i;
    }
    refresh(observe_mono_now_ns());
}

LiveModel::~LiveModel() = default;

void LiveModel::configure_context(std::string run_id, std::string suite_id, std::string run_dir,
                                  std::string session_path, std::string mode) {
    std::lock_guard lock(model_mutex_);
    run_id_ = std::move(run_id);
    suite_id_ = std::move(suite_id);
    run_dir_ = std::move(run_dir);
    session_path_ = std::move(session_path);
    mode_ = std::move(mode);
    load_context_files();
    if (mode_ != "live") {
        em_ = exec::SuiteStatusSnapshot{};
        em_.version = exec::kSuiteStatusVersion;
        em_.set_run_id(run_id_);
        em_.suite_state = exec::SuiteState::Unknown;
        em_present_ = false;
        em_state_ = "offline";
        const nlohmann::json doc =
            read_json_file((run_dir_.empty() ? session_path_ : run_dir_) + "/suite.json");
        load_offline_apps(doc, em_);
        if (run_id_.empty()) run_id_ = file_text_field(doc, "run_id");
        if (suite_id_.empty()) suite_id_ = file_text_field(doc, "suite_id");
        load_offline_metrics();
    }
}

void LiveModel::set_time_base_info(const TimeBaseInfo& info) noexcept {
    std::lock_guard lock(model_mutex_);
    time_base_ = info;
}

double LiveModel::time_base_offset_ns() const noexcept {
    if (time_base_.resolved && time_base_.utc_offset_ns.has_value()) {
        return static_cast<double>(*time_base_.utc_offset_ns);
    }
    return 0.0;
}

std::int64_t LiveModel::utc_from_mono(std::uint64_t mono_ns) const noexcept {
    std::lock_guard lock(model_mutex_);
    return saturating_utc(mono_ns, time_base_.resolved,
                          time_base_.utc_offset_ns.has_value() ? *time_base_.utc_offset_ns : 0);
}

void LiveModel::ingest_em(const exec::SuiteStatusSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    em_ = snapshot;
    em_present_ = true;
    em_state_ = std::string(exec::to_string(snapshot.suite_state));
    em_last_mono_ = snapshot.mono_ns != 0U ? snapshot.mono_ns : now_mono_ns;
    if (run_id_.empty()) {
        run_id_ = std::string(snapshot.run_id_text());
    }
}

void LiveModel::ingest_phm(const phm::PhmStatusSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    phm_ = snapshot;
    phm_present_ = true;
    phm_state_ = "ok";
    phm_last_mono_ = snapshot.mono_ns != 0U ? snapshot.mono_ns : now_mono_ns;
}

void LiveModel::ingest_sm(const contracts::SmStatusSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    sm_ = snapshot;
    sm_present_ = true;
    sm_state_ = "ok";
    sm_last_mono_ = snapshot.mono_ns != 0U ? snapshot.mono_ns : now_mono_ns;
}

void LiveModel::ingest_recorder(const recorder::RecorderStatus& status, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    recorder_ = status;
    recorder_present_ = true;
    recorder_state_ = std::string(recorder::to_string(status.state));
    recorder_last_mono_ = now_mono_ns;
}

void LiveModel::ingest_time_base(const chrono::TimeBaseBlock* block, bool available,
                                 std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    time_base_available_ = available && block != nullptr;
    time_base_last_mono_ = now_mono_ns;
    if (!time_base_available_) {
        time_base_.resolved = false;
        time_base_.utc_offset_ns.reset();
        time_base_.status = "unavailable";
        time_base_.sync_mode = "standalone";
        time_base_.generation = 0U;
        return;
    }
    bool fresh = block->status == chrono::TimeBaseStatus::Ready;
    if (fresh && block->heartbeat_ns != 0U && now_mono_ns > block->heartbeat_ns &&
        now_mono_ns - block->heartbeat_ns > 3000000000ULL) {
        fresh = false;
    }
    time_base_.resolved = fresh;
    time_base_.utc_offset_ns =
        fresh ? std::optional<std::int64_t>(block->utc_offset_ns) : std::nullopt;
    time_base_.status = std::string(chrono::to_string(block->status));
    time_base_.sync_mode = std::string(chrono::to_string(block->sync_mode));
    time_base_.generation = block->generation;
}

void LiveModel::ingest_host(const HostSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    host_ = snapshot;
    host_present_ = true;
    host_last_mono_ = now_mono_ns;
}

std::int32_t LiveModel::ensure_series(const metrics::MetricFrame& frame, const std::string& key,
                                      const std::string& app_id) {
    const auto found = series_index_.find(key);
    if (found != series_index_.end()) {
        return static_cast<std::int32_t>(found->second);
    }
    const std::string labels_text = frame.record.identity.labels.to_string();
    const std::int32_t admitted = ring_->admit_series(key, labels_text);
    if (admitted < 0) {
        ++series_overflow_count_;
        return -1;
    }
    series_index_[key] = static_cast<std::uint32_t>(admitted);
    LiveSeriesView& view = series_[static_cast<std::size_t>(admitted)];
    view.key = key;
    view.meter = std::string(metrics::detail::view_name(frame.record.identity.meter_name));
    view.metric = std::string(metrics::detail::view_name(frame.record.identity.metric_name));
    view.unit = std::string(metrics::detail::view_name(frame.record.identity.unit));
    view.app_id = app_id;
    view.kind = std::string(metrics::to_string(frame.record.kind));
    view.labels_text = labels_text;
    view.labels = labels_to_json(frame.record.identity.labels);
    return admitted;
}

void LiveModel::apply_metric_state(LiveSeriesView& view, const metrics::MetricRecord& record,
                                   std::uint64_t stamp) {
    const std::string state(record.state_value().value);
    if (view.metric.find("lifecycle") != std::string::npos) {
        probe_lifecycle_ = state;
        probe_last_mono_ = stamp;
    }
    if (view.metric.find("source.state") != std::string::npos) {
        probe_source_state_ = state;
        probe_last_mono_ = stamp;
    }
    view.last_value = 0.0;
    view.state = "fresh";
}

void LiveModel::apply_metric_gap(std::uint32_t id, LiveSeriesView& view,
                                 const metrics::MetricRecord& record, std::uint64_t stamp) {
    if (record.validity == metrics::MetricValidity::Unavailable) {
        ring_->append_gap(id, GapReason::MetricSourceUnavailable, static_cast<std::int64_t>(stamp),
                          static_cast<std::int64_t>(stamp));
        view.state = "unavailable";
        return;
    }
    const std::int64_t start = record.gap_start_ns != 0U
                                   ? static_cast<std::int64_t>(record.gap_start_ns)
                                   : static_cast<std::int64_t>(stamp);
    const std::int64_t end = record.gap_end_ns != 0U ? static_cast<std::int64_t>(record.gap_end_ns)
                                                     : static_cast<std::int64_t>(stamp);
    ring_->append_gap(id, map_metric_gap(record.gap_reason), start, end);
    view.state = "gap";
}

void LiveModel::apply_metric_sample(std::uint32_t id, LiveSeriesView& view,
                                    const metrics::MetricRecord& record, std::uint64_t stamp) {
    LiveSample sample{};
    sample.t_mono_ns = static_cast<std::int64_t>(stamp);
    sample.t_utc_ns = utc_from_mono(stamp);
    if (record.kind == metrics::MetricKind::DescriptiveStatistics) {
        const metrics::StatisticsSnapshot& stats = record.statistics_value();
        sample.value = stats.last_value;
        sample.has_stats = true;
        sample.min_value = stats.min;
        sample.max_value = stats.max;
        sample.stddev = stats.stddev;
        sample.count = stats.count;
        view.last_value = stats.last_value;
        view.has_statistics = true;
        view.min_value = stats.min;
        view.max_value = stats.max;
        view.mean = stats.mean;
        view.stddev = stats.stddev;
        view.count = stats.count;
    } else {
        const metrics::ScalarValue& scalar = record.scalar_value();
        const bool counter = record.kind == metrics::MetricKind::Counter ||
                             record.kind == metrics::MetricKind::ObservableCounter;
        if (counter) {
            sample.value =
                scalar.is_double ? scalar.gauge_double : static_cast<double>(scalar.counter);
        } else {
            sample.value =
                scalar.is_double ? scalar.gauge_double : static_cast<double>(scalar.gauge_int);
        }
        view.last_value = sample.value;
    }
    ring_->append_point(id, sample);
    view.state = "fresh";
    record_checkpoint_rejections(view, sample.value);
}

void LiveModel::record_checkpoint_rejections(const LiveSeriesView& view, double value) {
    if (view.metric.find("checkpoint_rejections_total") == std::string::npos) return;
    const std::uint64_t count = value >= 0.0 ? static_cast<std::uint64_t>(value) : 0U;
    bool process_scoped = false;
    if (view.labels.is_array()) {
        for (const auto& label : view.labels) {
            if (record_checkpoint_label(label, count, phm_process_checkpoint_rejections_)) {
                process_scoped = true;
            }
        }
    }
    if (!process_scoped) phm_checkpoint_rejections_total_ = count;
}

void LiveModel::ingest_metric_frame(const metrics::MetricFrame& frame, std::uint64_t now_mono_ns) {
    const std::uint64_t stamp =
        frame.timestamp_ns > 0 ? static_cast<std::uint64_t>(frame.timestamp_ns) : now_mono_ns;
    metrics_present_ = true;
    metrics_last_mono_ = stamp;
    const std::string app_id(frame.app_id_text());
    if (app_id == "BRIDGE" || app_id == "bridge") {
        bridge_present_ = true;
        bridge_last_mono_ = stamp;
    }
    const std::string key = metric_key(frame);
    const std::int32_t admitted = ensure_series(frame, key, app_id);
    if (admitted < 0) {
        return;
    }
    const std::uint32_t id = static_cast<std::uint32_t>(admitted);
    LiveSeriesView& view = series_[id];
    view.last_update_mono_ns = stamp;
    view.last_update_utc_ns = utc_from_mono(stamp);
    const metrics::MetricRecord& record = frame.record;
    if (record.kind == metrics::MetricKind::State) {
        apply_metric_state(view, record, stamp);
        return;
    }
    if (record.validity != metrics::MetricValidity::Valid) {
        apply_metric_gap(id, view, record, stamp);
        return;
    }
    apply_metric_sample(id, view, record, stamp);
}

void LiveModel::mark_source_unavailable(std::string_view source_id, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    if (source_id == "EM") {
        em_state_ = "unavailable";
    } else if (source_id == "PHM") {
        phm_state_ = "unavailable";
    } else if (source_id == "SM") {
        sm_state_ = "unavailable";
    } else if (source_id == "Recorder") {
        recorder_state_ = "unavailable";
    } else if (source_id == "TimeBase") {
        time_base_available_ = false;
        time_base_.resolved = false;
        time_base_.utc_offset_ns.reset();
        time_base_.status = "unavailable";
    }
    static_cast<void>(now_mono_ns);
}

bool LiveModel::proc_has_identity(const std::string& proc_root, std::uint32_t pid,
                                  std::uint64_t start_ticks) noexcept {
    if (pid == 0U) {
        return false;
    }
    std::string text;
    if (!read_small(proc_root + "/" + std::to_string(pid) + "/stat", text)) {
        return false;
    }
    const std::size_t close = text.rfind(')');
    if (close == std::string::npos) {
        return false;
    }
    std::istringstream stream(text.substr(close + 1U));
    std::vector<std::string> fields;
    std::string token;
    while (stream >> token) {
        fields.push_back(token);
    }
    if (fields.size() <= 19U) {
        return false;
    }
    const std::uint64_t actual = std::strtoull(fields[19].c_str(), nullptr, 10);
    return start_ticks == 0U || actual == start_ticks;
}

std::string LiveModel::source_state(bool present, bool fresh) const noexcept {
    if (!present) {
        return "unavailable";
    }
    return fresh ? "fresh" : "stale";
}

const phm::PhmProcessStatus*
LiveModel::find_phm_process(const exec::SuiteStatusApp& app) const noexcept {
    if (!phm_present_) {
        return nullptr;
    }
    const std::uint16_t processes = std::min<std::uint16_t>(phm_.process_count, 256U);
    for (std::uint16_t p = 0; p < processes; ++p) {
        if (phm_.processes[p].name_text() == app.app_text() ||
            phm_.processes[p].name_text() == app.instance_text()) {
            return &phm_.processes[p];
        }
    }
    return nullptr;
}

void add_presence_degradation(std::vector<ObserveDegradation>& out, bool present, bool fresh,
                              ObserveDegradation unavailable, ObserveDegradation stale) {
    if (!present) {
        out.push_back(unavailable);
    } else if (!fresh) {
        out.push_back(stale);
    }
}

void LiveModel::recompute_degradations(std::uint64_t now_mono_ns, bool em_fresh, bool phm_fresh,
                                       bool sm_fresh, bool recorder_fresh) {
    degradations_.clear();
    if (mode_ != "live") {
        return;
    }
    add_presence_degradation(degradations_, em_present_, em_fresh,
                             ObserveDegradation::EmUnavailable, ObserveDegradation::EmStale);
    if (!phm_present_ || !phm_fresh) {
        degradations_.push_back(ObserveDegradation::PhmUnavailable);
    }
    add_presence_degradation(degradations_, sm_present_, sm_fresh,
                             ObserveDegradation::SmUnavailable, ObserveDegradation::SmStale);
    if (!recorder_present_ || !recorder_fresh) {
        degradations_.push_back(ObserveDegradation::RecorderUnavailable);
    }
    if (!time_base_.resolved) {
        degradations_.push_back(ObserveDegradation::TimeBaseLost);
        degradations_.push_back(ObserveDegradation::UtcUnresolved);
    }
    const bool probe_fresh = probe_last_mono_ != 0U && now_mono_ns >= probe_last_mono_ &&
                             now_mono_ns - probe_last_mono_ <= bridge_ttl_ns_;
    if (!probe_fresh || probe_lifecycle_ == "unavailable" || probe_lifecycle_ == "absent") {
        degradations_.push_back(ObserveDegradation::ProbeUnavailable);
    }
}

std::uint64_t LiveModel::checkpoint_rejections_for(const std::string& subject,
                                                   bool claim_verified) const {
    const auto rejected = phm_process_checkpoint_rejections_.find(subject);
    if (rejected != phm_process_checkpoint_rejections_.end()) return rejected->second;
    return claim_verified ? 0U : phm_checkpoint_rejections_total_;
}

LivenessAssessment LiveModel::build_app_assessment(const exec::SuiteStatusApp& app, bool em_fresh,
                                                   bool phm_fresh,
                                                   std::uint64_t now_mono_ns) const {
    LivenessAssessment a{};
    a.subject = std::string(app.app_text());
    AppAssessmentBase base{};
    base.offline = mode_ != "live";
    base.em_present = em_present_;
    base.em_fresh = em_fresh;
    base.proc_readable = !base.offline && ::access(proc_root_.c_str(), R_OK) == 0;
    base.proc_present = !base.offline && proc_has_identity(proc_root_, app.pid, app.start_ticks);
    base.phm_present = phm_present_;
    base.phm_fresh = phm_fresh;
    fill_app_assessment_base(a, app, base);
    const phm::PhmProcessStatus* process = find_phm_process(app);
    if (process != nullptr && phm_fresh) {
        apply_phm_process_fields(
            a, *process, checkpoint_rejections_for(a.subject, process->claim_verified != 0U));
    }
    a.degradations = degradations_;
    return derive_liveness(std::move(a), now_mono_ns);
}

void LiveModel::append_daemon_assessment(std::string subject, bool present, bool fresh,
                                         std::string state_text, std::uint32_t pid,
                                         std::uint64_t ticks, std::uint64_t now_mono_ns) {
    LivenessAssessment d{};
    d.subject = std::move(subject);
    d.em_state = std::move(state_text);
    d.em_present = present;
    d.em_fresh = fresh;
    d.pid = pid;
    d.start_ticks = ticks;
    d.proc_readable = true;
    d.proc_present = pid != 0U ? proc_has_identity(proc_root_, pid, ticks) : (present && fresh);
    d.phm_state = phm_present_ ? (phm_last_fresh_ ? "ok" : "stale") : "unavailable";
    d.degradations = degradations_;
    d.application_phase = "unknown";
    daemons_.push_back(derive_liveness(std::move(d), now_mono_ns));
}

void LiveModel::append_recorder_assessment(bool recorder_fresh) {
    LivenessAssessment d{};
    d.subject = "recd";
    d.em_state = recorder_state_;
    d.em_present = recorder_present_;
    d.em_fresh = recorder_fresh;
    d.em_terminal = recorder_present_ && recorder_.state == recorder::RecorderState::Stopped;
    d.proc_readable = false;
    d.proc_present = recorder_fresh;
    d.phm_state = "not_supervised";
    d.supervision = "not_supervised";
    d.health = "unavailable";
    d.degradations = degradations_;
    d.state = recorder_fresh && recorder_.state == recorder::RecorderState::Recording
                  ? LivenessState::Alive
                  : (recorder_present_ ? LivenessState::Stale : LivenessState::Absent);
    d.derived_reason = recorder_present_ ? (recorder_fresh ? "status fresh" : "status stale")
                                         : "optional recorder absent";
    daemons_.push_back(std::move(d));
}

void LiveModel::recompute_apps(std::uint64_t now_mono_ns) {
    assessments_.clear();
    daemons_.clear();
    const auto fresh_within = [&](bool present, std::uint64_t last, std::uint64_t ttl) {
        return present && now_mono_ns >= last && now_mono_ns - last <= ttl;
    };
    const bool em_fresh = fresh_within(em_present_, em_last_mono_, 3000000000ULL);
    const bool phm_fresh = fresh_within(phm_present_, phm_last_mono_, 3000000000ULL);
    const bool sm_fresh = fresh_within(sm_present_, sm_last_mono_, 3000000000ULL);
    const bool recorder_fresh = fresh_within(recorder_present_, recorder_last_mono_, 2000000000ULL);
    phm_last_fresh_ = phm_fresh;
    sm_fresh_ = sm_fresh;
    recompute_degradations(now_mono_ns, em_fresh, phm_fresh, sm_fresh, recorder_fresh);
    const std::uint32_t count = std::min<std::uint32_t>(em_.app_count, 256U);
    for (std::uint32_t i = 0; i < count; ++i) {
        assessments_.push_back(build_app_assessment(em_.apps[i], em_fresh, phm_fresh, now_mono_ns));
    }
    append_daemon_assessment("em", em_present_, em_fresh, em_state_, em_.pid, em_.start_ticks,
                             now_mono_ns);
    append_daemon_assessment("phmd", phm_present_, phm_fresh, phm_state_, 0U, 0U, now_mono_ns);
    append_daemon_assessment("sm", sm_present_, sm_fresh, sm_state_, 0U, 0U, now_mono_ns);
    append_daemon_assessment("chronod", time_base_available_, time_base_.resolved,
                             time_base_.status, 0U, 0U, now_mono_ns);
    append_recorder_assessment(recorder_fresh);
}

SourceSummary LiveModel::build_source_summary(std::string id, bool present, bool fresh,
                                              std::uint64_t last, std::uint64_t ttl,
                                              std::string degradation, std::uint64_t now_mono_ns,
                                              bool host_any) const {
    SourceSummary s{};
    s.id = std::move(id);
    if (fill_offline_source_summary(s, mode_, host_any, ttl)) return s;
    s.state = source_state(present, fresh);
    s.fresh = present && fresh;
    s.last_update_mono_ns = present ? last : 0U;
    s.last_update_utc_ns = present ? utc_from_mono(last) : INT64_MIN;
    s.age_ns = present && now_mono_ns >= last ? now_mono_ns - last : 0U;
    s.ttl_ns = ttl;
    s.degradation = present && fresh ? "" : std::move(degradation);
    return s;
}

SourceSummary LiveModel::build_host_summary(bool host_fresh, bool host_any, bool host_all,
                                            std::uint64_t now_mono_ns) const {
    SourceSummary host_summary{};
    host_summary.id = "HostL1";
    const bool host_ok = host_any && host_fresh;
    if (!host_any) {
        host_summary.state = "unavailable";
    } else if (!host_ok) {
        host_summary.state = "stale";
    } else {
        host_summary.state = host_all ? "fresh" : "degraded";
    }
    host_summary.fresh = host_ok && host_all;
    host_summary.last_update_mono_ns = host_present_ ? host_last_mono_ : 0U;
    host_summary.last_update_utc_ns = host_present_ ? utc_from_mono(host_last_mono_) : INT64_MIN;
    host_summary.age_ns =
        host_present_ && now_mono_ns >= host_last_mono_ ? now_mono_ns - host_last_mono_ : 0U;
    host_summary.ttl_ns = 3000000000ULL;
    if (!host_any) {
        host_summary.degradation = "HostUnavailable";
    }
    return host_summary;
}

void LiveModel::recompute_sources(std::uint64_t now_mono_ns) {
    sources_.clear();
    const auto fresh_within = [&](bool present, std::uint64_t last, std::uint64_t ttl) {
        return present && now_mono_ns >= last && now_mono_ns - last <= ttl;
    };
    const bool em_fresh = fresh_within(em_present_, em_last_mono_, 3000000000ULL);
    const bool phm_fresh = fresh_within(phm_present_, phm_last_mono_, 3000000000ULL);
    const bool sm_fresh = fresh_within(sm_present_, sm_last_mono_, 3000000000ULL);
    const bool recorder_fresh = fresh_within(recorder_present_, recorder_last_mono_, 2000000000ULL);
    const bool metrics_fresh = fresh_within(metrics_present_, metrics_last_mono_, bridge_ttl_ns_);
    const bool bridge_fresh = fresh_within(bridge_present_, bridge_last_mono_, bridge_ttl_ns_);
    const bool probe_fresh = probe_last_mono_ != 0U && now_mono_ns >= probe_last_mono_ &&
                             now_mono_ns - probe_last_mono_ <= bridge_ttl_ns_;
    const bool host_any = !host_.sources.empty();
    const bool host_all =
        host_any && std::all_of(host_.sources.begin(), host_.sources.end(),
                                [](const HostSourceStatus& s) { return s.available; });
    const bool host_fresh = fresh_within(host_present_, host_last_mono_, 3000000000ULL);
    sources_.push_back(build_source_summary("EM", em_present_, em_fresh, em_last_mono_,
                                            3000000000ULL, "EmUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("PHM", phm_present_, phm_fresh, phm_last_mono_,
                                            3000000000ULL, "PhmUnavailable", now_mono_ns,
                                            host_any));
    sources_.push_back(build_source_summary("SM", sm_present_, sm_fresh, sm_last_mono_,
                                            3000000000ULL, "SmUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("Recorder", recorder_present_, recorder_fresh,
                                            recorder_last_mono_, 2000000000ULL,
                                            "RecorderUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("Metrics", metrics_present_, metrics_fresh,
                                            metrics_last_mono_, bridge_ttl_ns_,
                                            "MetricsUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("TimeBase", time_base_available_, time_base_.resolved,
                                            time_base_last_mono_, 3000000000ULL, "TimeBaseLost",
                                            now_mono_ns, host_any));
    sources_.push_back(build_host_summary(host_fresh, host_any, host_all, now_mono_ns));
    sources_.push_back(build_source_summary("Bridge", bridge_present_, bridge_fresh,
                                            bridge_last_mono_, bridge_ttl_ns_, "ProbeUnavailable",
                                            now_mono_ns, host_any));
    const bool probe_ok =
        probe_fresh && probe_lifecycle_ != "unavailable" && probe_lifecycle_ != "absent";
    sources_.push_back(build_source_summary("Probe", probe_last_mono_ != 0U, probe_ok,
                                            probe_last_mono_, bridge_ttl_ns_, "ProbeUnavailable",
                                            now_mono_ns, host_any));
}

void LiveModel::refresh(std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    recompute_apps(now_mono_ns);
    recompute_sources(now_mono_ns);
    for (LiveSeriesView& view : series_) {
        if (view.key.empty()) {
            continue;
        }
        if (view.last_update_mono_ns != 0U && now_mono_ns >= view.last_update_mono_ns &&
            now_mono_ns - view.last_update_mono_ns > bridge_ttl_ns_) {
            if (view.state == "fresh") {
                view.state = "stale";
            }
        }
    }
}

} // namespace nexigen::observe
