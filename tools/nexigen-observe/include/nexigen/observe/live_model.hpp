// nexigen::observe — live model: snapshots, liveness, series, API views.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/observe/host_collector.hpp>
#include <nexigen/observe/host_snapshot.hpp>
#include <nexigen/observe/live_ring.hpp>
#include <nexigen/observe/live_series_view.hpp>
#include <nexigen/observe/liveness_assessment.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_degradation.hpp>
#include <nexigen/observe/observe_log.hpp>
#include <nexigen/observe/source_summary.hpp>
#include <nexigen/observe/time_base_info.hpp>
#include <nexigen/phm/phm_status_snapshot.hpp>
#include <nexigen/recorder/recorder_status.hpp>

namespace nexigen::observe {

/// @brief Live observer model shared by the collector, HTTP API, and snapshot.
class LiveModel {
public:
    explicit LiveModel(const ObserveConfig& config);
    ~LiveModel();
    LiveModel(const LiveModel&) = delete;
    LiveModel& operator=(const LiveModel&) = delete;

    /// @brief Configure run/session context and read suite metadata/bridge TTL.
    void configure_context(std::string run_id, std::string suite_id, std::string run_dir,
                           std::string session_path, std::string mode);
    /// @brief Override monotonic time base offset (tests/offline).
    void set_time_base_info(const TimeBaseInfo& info) noexcept;

    /// @brief Ingest EM status snapshot.
    void ingest_em(const exec::SuiteStatusSnapshot& snapshot, std::uint64_t now_mono_ns);
    /// @brief Ingest PHM status snapshot.
    void ingest_phm(const phm::PhmStatusSnapshot& snapshot, std::uint64_t now_mono_ns);
    /// @brief Ingest SM status snapshot.
    void ingest_sm(const contracts::SmStatusSnapshot& snapshot, std::uint64_t now_mono_ns);
    /// @brief Ingest recorder status snapshot.
    void ingest_recorder(const recorder::RecorderStatus& status, std::uint64_t now_mono_ns);
    /// @brief Ingest read-only bridge/system metric frame.
    void ingest_metric_frame(const metrics::MetricFrame& frame, std::uint64_t now_mono_ns);
    /// @brief Ingest time-base block read through `TimeBaseReader`.
    void ingest_time_base(const chrono::TimeBaseBlock* block, bool available,
                          std::uint64_t now_mono_ns);
    /// @brief Ingest host L1 snapshot.
    void ingest_host(const HostSnapshot& snapshot, std::uint64_t now_mono_ns);
    /// @brief Mark a source unavailable (collector open failure).
    void mark_source_unavailable(std::string_view source_id, std::uint64_t now_mono_ns);

    /// @brief Recompute liveness/sources/degradations at `now_mono_ns`.
    void refresh(std::uint64_t now_mono_ns);

    /// @brief Test-only proc root override (fixture `/proc` trees).
    void set_proc_root(std::string root) { proc_root_ = std::move(root); }
    /// @brief Test-only cgroup root override (fixture cgroup trees).
    void set_cgroup_root(std::string root) { cgroup_root_ = std::move(root); }
    /// @brief Current proc root.
    [[nodiscard]] const std::string& proc_root() const noexcept { return proc_root_; }

    /// @brief Current time-base info.
    [[nodiscard]] TimeBaseInfo time_base() const {
        std::lock_guard lock(model_mutex_);
        return time_base_;
    }
    /// @brief Whether UTC is currently resolved.
    [[nodiscard]] bool utc_resolved() const noexcept { return time_base_.resolved; }
    /// @brief Convert monotonic ns to nullable UTC timestamp.
    [[nodiscard]] std::int64_t utc_from_mono(std::uint64_t mono_ns) const noexcept;
    /// @brief Convert resolved UTC to monotonic when possible.
    [[nodiscard]] double time_base_offset_ns() const noexcept;
    /// @brief Whether model is initialized/ready.
    [[nodiscard]] bool ready() const noexcept { return ready_.load(std::memory_order_acquire); }
    /// @brief Mark ready (called after collector start).
    void set_ready(bool value) noexcept { ready_.store(value, std::memory_order_release); }

    /// @brief Underlying bounded ring (tests/history).
    [[nodiscard]] LiveRing& ring() noexcept { return *ring_; }
    /// @brief Underlying bounded ring const view.
    [[nodiscard]] const LiveRing& ring() const noexcept { return *ring_; }
    /// @brief Configured mode string (`live`/`offline`/`snapshot`).
    [[nodiscard]] const std::string& mode() const noexcept { return mode_; }
    /// @brief Monitored run directory.
    [[nodiscard]] const std::string& run_dir() const noexcept { return run_dir_; }
    /// @brief Monitored session path.
    [[nodiscard]] const std::string& session_path() const noexcept { return session_path_; }
    /// @brief Generated run id (`run_id_`).
    [[nodiscard]] const std::string& run_id() const noexcept { return run_id_; }
    /// @brief Suite id.
    [[nodiscard]] const std::string& suite_id() const noexcept { return suite_id_; }

    /// @brief Derived app assessments.
    [[nodiscard]] std::vector<LivenessAssessment> assessments() const {
        std::lock_guard lock(model_mutex_);
        return assessments_;
    }
    /// @brief Derived daemon assessments.
    [[nodiscard]] std::vector<LivenessAssessment> daemon_assessments() const {
        std::lock_guard lock(model_mutex_);
        return daemons_;
    }
    /// @brief Source summaries.
    [[nodiscard]] std::vector<SourceSummary> sources() const {
        std::lock_guard lock(model_mutex_);
        return sources_;
    }
    /// @brief Global degradations.
    [[nodiscard]] std::vector<ObserveDegradation> degradations() const {
        std::lock_guard lock(model_mutex_);
        return degradations_;
    }
    /// @brief Host snapshot.
    [[nodiscard]] HostSnapshot host() const {
        std::lock_guard lock(model_mutex_);
        return host_;
    }
    /// @brief Bridge freshness TTL in nanoseconds.
    [[nodiscard]] std::uint64_t bridge_ttl_ns() const noexcept { return bridge_ttl_ns_; }
    /// @brief Series view list.
    [[nodiscard]] std::vector<LiveSeriesView> series() const {
        std::lock_guard lock(model_mutex_);
        return series_;
    }
    /// @brief Execution manager snapshot present flag.
    [[nodiscard]] bool em_present() const noexcept { return em_present_; }
    /// @brief PHM snapshot present flag.
    [[nodiscard]] bool phm_present() const noexcept { return phm_present_; }
    /// @brief SM snapshot present flag.
    [[nodiscard]] bool sm_present() const noexcept { return sm_present_; }
    /// @brief Recorder status present flag.
    [[nodiscard]] bool recorder_present() const noexcept { return recorder_present_; }
    /// @brief Stored EM snapshot.
    [[nodiscard]] exec::SuiteStatusSnapshot em_snapshot() const {
        std::lock_guard lock(model_mutex_);
        return em_;
    }
    /// @brief Stored PHM snapshot.
    [[nodiscard]] phm::PhmStatusSnapshot phm_snapshot() const {
        std::lock_guard lock(model_mutex_);
        return phm_;
    }
    /// @brief Stored SM snapshot.
    [[nodiscard]] contracts::SmStatusSnapshot sm_snapshot() const {
        std::lock_guard lock(model_mutex_);
        return sm_;
    }
    /// @brief Stored recorder status.
    [[nodiscard]] recorder::RecorderStatus recorder_status() const {
        std::lock_guard lock(model_mutex_);
        return recorder_;
    }

    /// @brief Source summaries payload.
    [[nodiscard]] nlohmann::json sources_json() const;
    /// @brief Overview payload (read-only, includes sources summary).
    [[nodiscard]] nlohmann::json overview_json() const;
    /// @brief SM group-state payload with explicit stale/unavailable marking.
    [[nodiscard]] nlohmann::json sm_groups_json() const;
    /// @brief Health payload.
    [[nodiscard]] nlohmann::json health_json() const;
    /// @brief Host section payload.
    [[nodiscard]] nlohmann::json host_json() const;
    /// @brief Suites list payload.
    [[nodiscard]] nlohmann::json suites_json() const;
    /// @brief Single suite payload.
    [[nodiscard]] nlohmann::json suite_json(std::string_view id) const;
    /// @brief Single app payload including section/tab.
    [[nodiscard]] nlohmann::json app_json(std::string_view suite, std::string_view app,
                                          std::string_view section) const;
    /// @brief Scheduling/affinity payload.
    [[nodiscard]] nlohmann::json scheduling_json() const;
    /// @brief Logs/timeline payload from durable files and model events.
    [[nodiscard]] nlohmann::json logs_json(int limit, std::string_view level,
                                           std::string_view source, std::uint64_t since_ns = 0U,
                                           std::uint64_t until_ns = 0U) const;
    /// @brief Sessions list payload.
    [[nodiscard]] nlohmann::json sessions_json() const;
    /// @brief Single session payload.
    [[nodiscard]] nlohmann::json session_json(std::string_view id) const;
    /// @brief Session history payload.
    [[nodiscard]] nlohmann::json session_history_json(std::string_view id) const;
    /// @brief Metrics series list payload.
    [[nodiscard]] nlohmann::json metrics_json() const;
    /// @brief Single metric series payload.
    [[nodiscard]] nlohmann::json metric_series_json(std::string_view name) const;
    /// @brief Observe-own logs payload (delegates ring through provided log).
    [[nodiscard]] nlohmann::json observe_logs_json(const ObserveLog& log, std::uint64_t after_seq,
                                                   core::LogLevel min_level,
                                                   std::uint32_t limit) const;

private:
    struct SeriesState;
    void load_context_files();
    void load_offline_metrics();
    void ingest_offline_metric_record(const nlohmann::json& item);
    std::int32_t ensure_offline_metric_view(const nlohmann::json& item, const std::string& metric,
                                            const std::string& app, const nlohmann::json& labels,
                                            const std::string& labels_text);
    void append_offline_metric_sample(std::uint32_t id, const nlohmann::json& item);
    void record_checkpoint_rejections(const LiveSeriesView& view, double value);
    [[nodiscard]] std::uint64_t checkpoint_rejections_for(const std::string& subject,
                                                          bool claim_verified) const;
    void recompute_apps(std::uint64_t now_mono_ns);
    void recompute_sources(std::uint64_t now_mono_ns);
    void recompute_degradations(std::uint64_t now_mono_ns, bool em_fresh, bool phm_fresh,
                                bool sm_fresh, bool recorder_fresh);
    [[nodiscard]] const phm::PhmProcessStatus*
    find_phm_process(const exec::SuiteStatusApp& app) const noexcept;
    [[nodiscard]] LivenessAssessment build_app_assessment(const exec::SuiteStatusApp& app,
                                                          bool em_fresh, bool phm_fresh,
                                                          std::uint64_t now_mono_ns) const;
    void append_daemon_assessment(std::string subject, bool present, bool fresh,
                                  std::string state_text, std::uint32_t pid, std::uint64_t ticks,
                                  std::uint64_t now_mono_ns);
    void append_recorder_assessment(bool recorder_fresh);
    [[nodiscard]] SourceSummary build_source_summary(std::string id, bool present, bool fresh,
                                                     std::uint64_t last, std::uint64_t ttl,
                                                     std::string degradation,
                                                     std::uint64_t now_mono_ns,
                                                     bool host_any) const;
    [[nodiscard]] SourceSummary build_host_summary(bool host_fresh, bool host_any, bool host_all,
                                                   std::uint64_t now_mono_ns) const;
    [[nodiscard]] std::int32_t ensure_series(const metrics::MetricFrame& frame,
                                             const std::string& key, const std::string& app_id);
    void apply_metric_state(LiveSeriesView& view, const metrics::MetricRecord& record,
                            std::uint64_t stamp);
    void apply_metric_gap(std::uint32_t id, LiveSeriesView& view,
                          const metrics::MetricRecord& record, std::uint64_t stamp);
    void apply_metric_sample(std::uint32_t id, LiveSeriesView& view,
                             const metrics::MetricRecord& record, std::uint64_t stamp);
    [[nodiscard]] nlohmann::json app_section_json(std::string_view app, std::string_view section,
                                                  const exec::SuiteStatusApp& row) const;
    static bool proc_has_identity(const std::string& proc_root, std::uint32_t pid,
                                  std::uint64_t start_ticks) noexcept;
    [[nodiscard]] std::string source_state(bool present, bool fresh) const noexcept;

    ObserveConfig config_{};
    std::unique_ptr<LiveRing> ring_{};
    std::string proc_root_{"/proc"};
    std::string cgroup_root_{"/sys/fs/cgroup"};
    std::string run_id_{};
    std::string suite_id_{};
    std::string run_dir_{};
    std::string session_path_{};
    std::string mode_{"live"};
    std::uint64_t bridge_ttl_ns_{15000000000ULL};
    std::atomic<bool> ready_{false};
    mutable std::recursive_mutex model_mutex_{};

    bool em_present_{false};
    bool phm_present_{false};
    bool sm_present_{false};
    bool recorder_present_{false};
    bool time_base_available_{false};
    bool host_present_{false};
    bool metrics_present_{false};
    bool phm_last_fresh_{false};
    bool sm_fresh_{false};
    bool bridge_present_{false};
    std::string probe_lifecycle_{};
    std::string probe_source_state_{};

    exec::SuiteStatusSnapshot em_{};
    phm::PhmStatusSnapshot phm_{};
    contracts::SmStatusSnapshot sm_{};
    recorder::RecorderStatus recorder_{};
    TimeBaseInfo time_base_{};
    HostSnapshot host_{};
    std::string em_state_{"unavailable"};
    std::string phm_state_{"unavailable"};
    std::string sm_state_{"unavailable"};
    std::string recorder_state_{"unavailable"};
    std::uint64_t em_last_mono_{0};
    std::uint64_t phm_last_mono_{0};
    std::uint64_t sm_last_mono_{0};
    std::uint64_t recorder_last_mono_{0};
    std::uint64_t time_base_last_mono_{0};
    std::uint64_t host_last_mono_{0};
    std::uint64_t metrics_last_mono_{0};
    std::uint64_t bridge_last_mono_{0};
    std::uint64_t probe_last_mono_{0};
    std::uint64_t phm_checkpoint_rejections_total_{0};
    std::map<std::string, std::uint64_t> phm_process_checkpoint_rejections_{};
    std::uint64_t series_overflow_count_{0};

    std::vector<LivenessAssessment> assessments_{};
    std::vector<LivenessAssessment> daemons_{};
    std::vector<SourceSummary> sources_{};
    std::vector<ObserveDegradation> degradations_{};
    std::vector<LiveSeriesView> series_{};
    std::map<std::string, std::uint32_t> series_index_{};
};

/// @brief Current monotonic-raw nanoseconds.
[[nodiscard]] std::uint64_t observe_mono_now_ns() noexcept;

} // namespace nexigen::observe
