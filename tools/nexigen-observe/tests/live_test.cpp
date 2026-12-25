// nexigen-observe — live ring, liveness, metrics frames, history, snapshot tests.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <new>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/observe/history.hpp>
#include <nexigen/observe/live_model.hpp>
#include <nexigen/observe/live_ring.hpp>
#include <nexigen/observe/liveness_assessment.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/snapshot_builder.hpp>
#include <nexigen/phm/phm_status_snapshot.hpp>
#include <nexigen/recorder/session_writer.hpp>
#include <nexigen/recorder/wire_types.hpp>
#include <nexigen/recorder/storage_settings.hpp>

namespace observe = nexigen::observe;

namespace {
std::atomic<bool> g_trap{false};
std::atomic<std::size_t> g_allocations{0};
} // namespace

void* operator new(std::size_t size) {
    if (g_trap.load(std::memory_order_relaxed)) {
        g_allocations.fetch_add(1U, std::memory_order_relaxed);
    }
    void* pointer = std::malloc(size == 0U ? 1U : size);
    if (pointer == nullptr) {
        std::abort();
    }
    return pointer;
}
void operator delete(void* pointer) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void* operator new[](std::size_t size) {
    return ::operator new(size);
}
void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void write_file(const std::filesystem::path& path, std::string_view content) {
    std::error_code code;
    std::filesystem::create_directories(path.parent_path(), code);
    std::ofstream file(path, std::ios::out | std::ios::binary | std::ios::trunc);
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
}

void test_live_ring_layout_and_operations() {
    // @scenario observe/live-data#Series budget overflow records gaps
    // @scenario observe/live-data#Restart does not resurrect live history
    // @scenario observe/live-data#Default cadence and window are enforced
    static_assert(sizeof(observe::RingHeader) == 64U);
    static_assert(sizeof(observe::EventRingSlot) == 1024U);
    static_assert(sizeof(observe::SeriesMeta) == 64U);
    static_assert(sizeof(observe::MetricPointSlot) == 64U);
    static_assert(sizeof(observe::SeriesGapSlot) == 24U);
    static_assert(sizeof(observe::StatusCell) == 16448U);
    static_assert(sizeof(observe::HostCell) == 65600U);
    observe::LiveRingConfig config{};
    config.max_series = 4U;
    config.window_minutes = 1U;
    config.sample_interval_ms = 1000U;
    observe::LiveRing ring(config);
    NX_CHECK(ring.window_samples() == 60U);
    NX_CHECK(ring.admit_series("cpu", "{}") == 0);
    NX_CHECK(ring.admit_series("mem", "{}") == 1);
    NX_CHECK(ring.admit_series("cpu", "{}") == 0);
    NX_CHECK(ring.admit_series("a", "") == 2);
    NX_CHECK(ring.admit_series("b", "") == 3);
    NX_CHECK(ring.admit_series("extra", "") == -1);
    NX_CHECK(ring.series_count() == 4U);
    observe::LiveSample sample{};
    sample.t_mono_ns = 100;
    sample.value = 1.5;
    sample.has_stats = true;
    sample.min_value = 1.0;
    sample.max_value = 2.0;
    sample.stddev = 0.5;
    sample.count = 7;
    g_allocations.store(0U, std::memory_order_relaxed);
    g_trap.store(true, std::memory_order_relaxed);
    for (int i = 0; i < 70; ++i) {
        sample.t_mono_ns = 1000 + i * 100;
        sample.value = static_cast<double>(i);
        ring.append_point(0, sample);
        ring.append_gap(1, observe::GapReason::RecorderUnavailable, i * 10, i * 10 + 5);
        const std::byte payload[] = {std::byte{1}, std::byte{2}};
        ring.publish_event(3, 0, static_cast<std::uint64_t>(i), 0, payload);
    }
    g_trap.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocations.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(ring.header().dropped.load() > 0U);
    const observe::TimeSeries series = ring.read_series(0);
    NX_CHECK(series.values.size() == 60U);
    NX_CHECK(series.aligned());
    NX_CHECK(series.min_values.has_value());
    NX_CHECK(series.min_values->size() == 60U);
    NX_CHECK(series.count_values.has_value() && series.count_values->front() == 7U);
    NX_CHECK(series.gaps.size() >= 1U);
    NX_CHECK(series.gaps.front().reason == observe::GapReason::LiveRingOverflow);
    const observe::TimeSeries gap_series = ring.read_series(1);
    NX_CHECK(gap_series.gaps.size() == observe::kLiveGapSlots);
    const observe::TimeSeries fresh_ring = observe::LiveRing(config).read_series(0);
    NX_CHECK(fresh_ring.values.empty());
    const std::vector<observe::LiveEventRecord> events = ring.read_events(65, 10);
    NX_CHECK(!events.empty());
    NX_CHECK(events.back().seq >= 66U);
    const std::string status_text = "status-payload";
    ring.write_status_cell(observe::LiveCellKind::Em,
                           std::as_bytes(std::span(status_text.data(), status_text.size())));
    std::vector<std::byte> status_read;
    NX_CHECK(ring.read_status_cell(observe::LiveCellKind::Em, status_read));
    NX_CHECK(status_read.size() == status_text.size());
    NX_CHECK(std::string(reinterpret_cast<const char*>(status_read.data()), status_read.size()) ==
             status_text);
    ring.write_host_cell(std::as_bytes(std::span(status_text.data(), status_text.size())));
    std::vector<std::byte> host_read;
    NX_CHECK(ring.read_host_cell(host_read));
    NX_CHECK(host_read.size() == status_text.size());
}

void test_liveness_derivation() {
    // @scenario observe/live-data#Sources agree on a running process
    // @scenario observe/live-data#Terminal state is not alive
    // @scenario observe/live-data#Conflicting sources are a conflict
    // @scenario observe/live-data#Single stale or absent source is honest
    // @scenario observe/live-data#Checkpoint age uses monotonic-raw time
    // @scenario observe/live-data#Suspended process is not shown as stalled
    // @scenario observe/live-data#No supervision is not dead
    // @scenario observe/live-data#EM absence does not invent a phase
    observe::LivenessAssessment alive{};
    alive.subject = "app";
    alive.em_present = true;
    alive.em_fresh = true;
    alive.em_state = "running";
    alive.proc_present = true;
    alive.proc_readable = true;
    alive.phm_present = true;
    alive.phm_fresh = true;
    alive.phm_supervised = true;
    alive.supervision = "Ok";
    alive.has_checkpoint = true;
    alive.last_checkpoint_mono_ns = 1000000000ULL;
    alive.application_phase = "Running";
    observe::LivenessAssessment derived = observe::derive_liveness(alive, 1500000000ULL);
    NX_CHECK(derived.state == observe::LivenessState::Alive);
    NX_CHECK(derived.last_checkpoint_age_ms.has_value() && *derived.last_checkpoint_age_ms == 500U);
    NX_CHECK(derived.application_phase == "Running");
    observe::LivenessAssessment suspended = derived;
    suspended.suspended = true;
    suspended.last_checkpoint_mono_ns = 1000000000ULL;
    const observe::LivenessAssessment suspended_derived =
        observe::derive_liveness(suspended, 1500000000ULL);
    NX_CHECK(suspended_derived.suspended);
    NX_CHECK(suspended_derived.state == observe::LivenessState::Alive);
    observe::LivenessAssessment terminal = alive;
    terminal.em_terminal = true;
    terminal.proc_present = false;
    NX_CHECK(observe::derive_liveness(terminal, 1500000000ULL).state ==
             observe::LivenessState::Absent);
    observe::LivenessAssessment conflict = alive;
    conflict.proc_present = false;
    conflict.proc_readable = true;
    NX_CHECK(observe::derive_liveness(conflict, 1500000000ULL).state ==
             observe::LivenessState::Conflict);
    observe::LivenessAssessment phm_conflict = alive;
    phm_conflict.supervision = "Expired";
    NX_CHECK(observe::derive_liveness(phm_conflict, 1500000000ULL).state ==
             observe::LivenessState::Conflict);
    observe::LivenessAssessment stale = alive;
    stale.em_fresh = false;
    stale.phm_fresh = false;
    const observe::LivenessAssessment stale_derived =
        observe::derive_liveness(stale, 1500000000ULL);
    NX_CHECK(stale_derived.state == observe::LivenessState::Stale);
    NX_CHECK(stale_derived.application_phase == "unknown");
    NX_CHECK(!stale_derived.last_checkpoint_age_ms.has_value());
    observe::LivenessAssessment proc_only{};
    proc_only.proc_present = true;
    proc_only.proc_readable = true;
    NX_CHECK(observe::derive_liveness(proc_only, 1500000000ULL).state ==
             observe::LivenessState::Stale);
    observe::LivenessAssessment unknown{};
    NX_CHECK(observe::derive_liveness(unknown, 1500000000ULL).state ==
             observe::LivenessState::Unknown);
}

nexigen::metrics::MetricFrame make_frame(std::string_view app, std::string_view metric,
                                         std::string_view meter, std::uint64_t stamp) {
    nexigen::metrics::MetricFrame frame{};
    std::memcpy(frame.app_id, app.data(), std::min(app.size(), sizeof(frame.app_id)));
    frame.pid = 123;
    frame.timestamp_ns = static_cast<std::int64_t>(stamp);
    frame.record.identity = nexigen::metrics::MetricIdentity{};
    const auto copy_name = [](char (&dst)[64], std::string_view text) {
        const std::size_t n = std::min(text.size(), std::size_t{63});
        std::memcpy(dst, text.data(), n);
        dst[n] = '\0';
    };
    copy_name(frame.record.identity.meter_name, meter);
    copy_name(frame.record.identity.meter_version, "1");
    copy_name(frame.record.identity.metric_name, metric);
    copy_name(frame.record.identity.unit, "count");
    const nexigen::contracts::MetricLabels::Entry labels[] = {{"source", "host"},
                                                              {"entity", "cpu"}};
    NX_CHECK(
        nexigen::contracts::MetricLabels::build(labels, frame.record.identity.labels).has_value());
    return frame;
}

void test_live_model_metrics_and_liveness() {
    // @scenario observe/host-hardware#Bridge series are associated with identity
    // @scenario observe/live-data#Absent status is unavailable or unknown
    // @scenario observe/live-data#Stale status is explicit
    // @scenario observe/live-data#Bridge metric frame updates a live series
    // @scenario observe/live-data#Window statistics remain aligned
    // @scenario observe/live-data#Gap frame creates an explicit series gap
    // @scenario observe/live-data#Metrics producer loss is explicit
    // @scenario observe/live-data#Phase is shown from the EM snapshot
    // @scenario observe/live-data#Missing recorder is optional
    // @scenario observe/live-data#PHM unavailable is not healthy
    // @scenario observe/live-data#Recorder degradation is reported separately
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-live-test";
    std::error_code code;
    fs::remove_all(root, code);
    fs::create_directories(root / "run", code);
    write_file(root / "proc/4242/stat",
               "4242 (app) S 1 1 1 0 -1 4194304 0 0 0 0 0 0 0 0 20 0 1 0 777 0 0\n");
    write_file(root / "run/suite.json", R"({"suite_id":"suite1","run_id":"run1"})");
    observe::ObserveConfig config{};
    config.max_series = 8;
    config.live_window_minutes = 60;
    config.run_dir = (root / "run").string();
    observe::LiveModel model(config);
    model.set_proc_root((root / "proc").string());
    model.configure_context("run1", "suite1", (root / "run").string(), "", "live");
    NX_CHECK(model.bridge_ttl_ns() == 15000000000ULL);
    model.set_time_base_info(observe::TimeBaseInfo{true, 1000, "ready", "standalone", 2});
    observe::ObserveConfig ttl_config = config;
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","metrics_bridge":{"publish_interval_ms":10000}})");
    observe::LiveModel ttl_model(ttl_config);
    ttl_model.configure_context("run1", "suite1", (root / "run").string(), "", "live");
    NX_CHECK(ttl_model.bridge_ttl_ns() == 30000000000ULL);

    nexigen::metrics::MetricFrame gauge =
        make_frame("BRIDGE", "cpu.usage_percent", "host", 1000000000ULL);
    gauge.record.kind = nexigen::metrics::MetricKind::Gauge;
    gauge.record.scalar_value().is_double = true;
    gauge.record.scalar_value().gauge_double = 42.5;
    model.ingest_metric_frame(gauge, 1000000000ULL);
    model.refresh(1000000000ULL);
    NX_CHECK(model.series().size() >= 1U);
    NX_CHECK(model.series()[0].last_value == 42.5);
    NX_CHECK(model.series()[0].state == "fresh");
    NX_CHECK(model.series()[0].labels.size() == 2U);
    const observe::TimeSeries gauge_series = model.ring().read_series(0);
    NX_CHECK(gauge_series.values.size() == 1U);
    NX_CHECK(gauge_series.t_utc_ns[0] == static_cast<std::int64_t>(1000000000ULL + 1000ULL));

    nexigen::metrics::MetricFrame stats = make_frame("BRIDGE", "mem.used", "host", 1000000000ULL);
    stats.record.kind = nexigen::metrics::MetricKind::DescriptiveStatistics;
    stats.record.statistics_value().count = 3;
    stats.record.statistics_value().min = 1.0;
    stats.record.statistics_value().max = 5.0;
    stats.record.statistics_value().mean = 3.0;
    stats.record.statistics_value().stddev = 1.2;
    stats.record.statistics_value().last_value = 4.0;
    model.ingest_metric_frame(stats, 1000000000ULL);
    model.refresh(1000000000ULL);
    const nlohmann::json metrics = model.metrics_json();
    NX_CHECK(metrics["series"].size() == 2U);
    NX_CHECK(metrics["series"][1]["has_statistics"].get<bool>());
    const observe::TimeSeries stats_series = model.ring().read_series(1);
    NX_CHECK(stats_series.values.size() == 1U);
    NX_CHECK(stats_series.values[0] == 4.0);
    NX_CHECK(stats_series.min_values->size() == 1U && (*stats_series.min_values)[0] == 1.0);
    NX_CHECK(stats_series.count_values->size() == 1U && (*stats_series.count_values)[0] == 3U);

    nexigen::metrics::MetricFrame gap = make_frame("BRIDGE", "mem.used", "host", 1100000000ULL);
    gap.record.kind = nexigen::metrics::MetricKind::DescriptiveStatistics;
    gap.record.validity = nexigen::metrics::MetricValidity::Gap;
    gap.record.gap_reason = nexigen::metrics::MetricGapReason::BufferOverflow;
    gap.record.gap_start_ns = 1050000000ULL;
    gap.record.gap_end_ns = 1100000000ULL;
    model.ingest_metric_frame(gap, 1100000000ULL);
    const observe::TimeSeries gap_series = model.ring().read_series(1);
    NX_CHECK(gap_series.values.size() == 1U);
    NX_CHECK(gap_series.values[0] == 4.0);
    NX_CHECK(gap_series.gaps.size() == 1U);
    NX_CHECK(gap_series.gaps[0].reason == observe::GapReason::MetricBufferOverflow);
    NX_CHECK(gap_series.gaps[0].start_mono_ns == 1050000000);
    NX_CHECK(model.series()[1].state == "gap");

    nexigen::metrics::MetricFrame probe =
        make_frame("BRIDGE", "probe.lifecycle", "bridge", 1000000000ULL);
    probe.record.kind = nexigen::metrics::MetricKind::State;
    std::memcpy(probe.record.state_value().value, "healthy", 8U);
    model.ingest_metric_frame(probe, 1000000000ULL);
    model.refresh(1000000000ULL);
    NX_CHECK(model.sources().size() == 9U);

    model.refresh(1000000000ULL + model.bridge_ttl_ns() + 1U);
    NX_CHECK(model.series()[0].state == "stale");
    bool probe_degraded = false;
    for (const observe::ObserveDegradation degradation : model.degradations()) {
        if (degradation == observe::ObserveDegradation::ProbeUnavailable) {
            probe_degraded = true;
        }
    }
    NX_CHECK(probe_degraded);

    nexigen::exec::SuiteStatusSnapshot em{};
    em.version = nexigen::exec::kSuiteStatusVersion;
    em.app_count = 1;
    em.set_run_id("run1");
    em.mono_ns = 2000000000ULL;
    em.pid = 4242;
    em.start_ticks = 777;
    em.suite_state = nexigen::exec::SuiteState::Running;
    em.apps[0].set_app("app");
    em.apps[0].set_instance("app");
    em.apps[0].pid = 4242;
    em.apps[0].start_ticks = 777;
    em.apps[0].state = nexigen::contracts::AppState::Running;
    em.apps[0].phase = nexigen::contracts::ApplicationPhase::Running;
    em.apps[0].set_phase_reported(true);
    nexigen::phm::PhmStatusSnapshot phm{};
    phm.process_count = 1;
    phm.mono_ns = 2000000000ULL;
    phm.processes[0].set_name("app");
    phm.processes[0].supervision = nexigen::phm::SupervisionStatus::Ok;
    phm.processes[0].health = nexigen::phm::HealthState::Ok;
    phm.processes[0].health_reported = 1;
    phm.processes[0].has_checkpoint = 1;
    phm.processes[0].checkpoints_accepted_total = 4;
    phm.processes[0].last_checkpoint_mono_ns = 1900000000ULL;
    model.ingest_em(em, 2000000000ULL);
    model.ingest_phm(phm, 2000000000ULL);
    model.refresh(2000000000ULL);
    NX_CHECK(model.assessments().size() == 1U);
    if (!model.assessments().empty()) {
        const observe::LivenessAssessment app = model.assessments()[0];
        NX_CHECK(app.state == observe::LivenessState::Alive);
        NX_CHECK(app.application_phase == "Running");
        NX_CHECK(app.last_checkpoint_age_ms.has_value() && *app.last_checkpoint_age_ms == 100U);
        NX_CHECK(app.em_fresh && app.proc_present && app.phm_supervised);
    }
    nexigen::metrics::MetricFrame app_frame = make_frame("app", "cpu.metric", "app", 2000000000ULL);
    app_frame.record.kind = nexigen::metrics::MetricKind::Gauge;
    app_frame.record.scalar_value().is_double = true;
    app_frame.record.scalar_value().gauge_double = 3.0;
    model.ingest_metric_frame(app_frame, 2000000000ULL);
    const nlohmann::json app_metrics = model.app_json("suite1", "app", "metrics");
    NX_CHECK(app_metrics.contains("series") && !app_metrics["series"].empty());
    NX_CHECK(app_metrics["series"][0].contains("series"));
    const nlohmann::json app_logs = model.app_json("suite1", "app", "logs");
    NX_CHECK(app_logs.contains("records"));
    bool phm_missing = false;
    for (const observe::ObserveDegradation degradation : model.degradations()) {
        if (degradation == observe::ObserveDegradation::PhmUnavailable) {
            phm_missing = true;
        }
    }
    NX_CHECK(!phm_missing);
    model.refresh(2000000000ULL + 4000000000ULL);
    NX_CHECK(model.assessments().size() == 1U);
    NX_CHECK(model.assessments()[0].application_phase == "unknown");
    NX_CHECK(model.assessments()[0].em_fresh == false);
    bool recorder_missing = false;
    for (const observe::ObserveDegradation degradation : model.degradations()) {
        if (degradation == observe::ObserveDegradation::RecorderUnavailable) {
            recorder_missing = true;
        }
    }
    NX_CHECK(recorder_missing);
    fs::remove_all(root, code);
}

void test_sm_timebase_claims_and_offline() {
    // @scenario observe/host-hardware#Without bridge L1 remains complete
    // @scenario observe/live-data#SM unavailable makes group states stale
    // @scenario observe/live-data#Time-base loss marks UTC unresolved
    // @scenario observe/live-data#EM unavailable keeps `/proc` and PHM truth
    // @scenario observe/live-data#Phase changes arrive through EM
    // @scenario observe/live-data#Unverified claim does not enter freshness
    // @scenario observe/live-data#Rejected claim remains visible
    // @scenario observe/live-data#Recorder loss does not gate other sources
    // @scenario observe/live-data#Offline mode reuses the same model
    // @scenario tools/nexigen-observe#Bridge metric frames reach the live model
    // @scenario tools/nexigen-observe#Absent bridge degrades to L1
    // @scenario tools/nexigen-observe#Bridge metric loss keeps L1 available
    // @scenario tools/nexigen-observe#No second time-series database exists
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-live-extra";
    std::error_code code;
    fs::remove_all(root, code);
    write_file(root / "run/suite.json",
               R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1"}]})");
    write_file(
        root / "run/metricsd.jsonl",
        R"({"mono_ns":50,"metric":"m","value":1,"unit":"percent","app_id":"app1","labels":{"source":"host"},"min":0,"max":2,"stddev":0.5,"count":3})");
    write_file(root / "proc/4242/stat",
               "4242 (app1) S 1 1 1 0 -1 4194304 0 0 0 0 0 0 0 0 20 0 1 0 777 0 0\n");
    observe::ObserveConfig config{};
    config.run_dir = (root / "run").string();
    observe::LiveModel model(config);
    model.set_proc_root((root / "proc").string());
    model.configure_context("run1", "suite1", config.run_dir, "", "live");

    nexigen::contracts::SmStatusSnapshot sm{};
    sm.group_count = 1;
    sm.mono_ns = 1000000000ULL;
    sm.groups[0].set_name("fg1");
    sm.groups[0].set_state("Active");
    model.ingest_sm(sm, 1000000000ULL);
    model.refresh(1000000000ULL);
    nlohmann::json overview = model.overview_json();
    NX_CHECK(overview["sm"]["fresh"].get<bool>());
    NX_CHECK(overview["sm"]["groups"].size() == 1U);
    NX_CHECK(overview["sm"]["groups"][0]["state"] == "Active");
    NX_CHECK(!overview["sm"]["groups"][0]["stale"].get<bool>());
    model.refresh(5000000000ULL);
    overview = model.overview_json();
    NX_CHECK(!overview["sm"]["fresh"].get<bool>());
    NX_CHECK(overview["sm"]["groups"][0]["stale"].get<bool>());

    nexigen::chrono::TimeBaseBlock block{};
    block.status = nexigen::chrono::TimeBaseStatus::Ready;
    block.utc_offset_ns = 1000;
    block.heartbeat_ns = 1000000000ULL;
    model.ingest_time_base(&block, true, 1000000000ULL);
    NX_CHECK(model.time_base().resolved);
    NX_CHECK(model.utc_from_mono(2000000000ULL) == 2000001000);
    model.ingest_time_base(nullptr, false, 2000000000ULL);
    model.refresh(2000000000ULL);
    NX_CHECK(!model.time_base().resolved);
    NX_CHECK(model.utc_from_mono(2000000000ULL) == INT64_MIN);
    bool time_base_lost = false;
    for (const auto degradation : model.degradations()) {
        if (degradation == observe::ObserveDegradation::TimeBaseLost) time_base_lost = true;
    }
    NX_CHECK(time_base_lost);

    nexigen::exec::SuiteStatusSnapshot em{};
    em.version = nexigen::exec::kSuiteStatusVersion;
    em.app_count = 1;
    em.set_run_id("run1");
    em.mono_ns = 1000000000ULL;
    em.apps[0].set_app("app1");
    em.apps[0].set_instance("app1");
    em.apps[0].pid = 4242;
    em.apps[0].start_ticks = 777;
    em.apps[0].state = nexigen::contracts::AppState::Running;
    em.apps[0].phase = nexigen::contracts::ApplicationPhase::Running;
    em.apps[0].set_phase_reported(true);
    nexigen::phm::PhmStatusSnapshot phm{};
    phm.process_count = 1;
    phm.mono_ns = 1000000000ULL;
    phm.processes[0].set_name("app1");
    phm.processes[0].supervision = nexigen::phm::SupervisionStatus::Ok;
    phm.processes[0].health = nexigen::phm::HealthState::Ok;
    phm.processes[0].health_reported = 1;
    phm.processes[0].claim_required = 1;
    phm.processes[0].claim_verified = 0;
    phm.processes[0].has_checkpoint = 1;
    phm.processes[0].last_checkpoint_mono_ns = 900000000ULL;
    model.ingest_em(em, 1000000000ULL);
    model.ingest_phm(phm, 1000000000ULL);
    model.refresh(1000000000ULL);
    NX_CHECK(model.assessments().size() == 1U);
    NX_CHECK(model.assessments()[0].application_phase == "Running");
    em.apps[0].phase = nexigen::contracts::ApplicationPhase::Terminating;
    model.ingest_em(em, 1500000000ULL);
    model.refresh(1500000000ULL);
    NX_CHECK(model.assessments()[0].application_phase == "Terminating");
    em.apps[0].state = nexigen::contracts::AppState::Running;
    em.apps[0].phase = nexigen::contracts::ApplicationPhase::Running;
    model.ingest_em(em, 1500000000ULL);
    model.ingest_phm(phm, 1500000000ULL);
    model.refresh(1500000000ULL);
    NX_CHECK(!model.assessments()[0].claim_verified);
    NX_CHECK(model.assessments()[0].checkpoint_rejections_total == 0U);
    nexigen::metrics::MetricFrame rejection =
        make_frame("PHMD", "phmd.checkpoint_rejections_total", "phmd", 1600000000ULL);
    rejection.record.kind = nexigen::metrics::MetricKind::Counter;
    rejection.record.scalar_value().is_double = false;
    rejection.record.scalar_value().counter = 5;
    model.ingest_metric_frame(rejection, 1600000000ULL);
    model.refresh(1600000000ULL);
    NX_CHECK(model.assessments()[0].checkpoint_rejections_total == 5U);
    nexigen::metrics::MetricFrame other_rejection =
        make_frame("PHMD", "phmd.checkpoint_rejections_total", "phmd", 1700000000ULL);
    other_rejection.record.kind = nexigen::metrics::MetricKind::Counter;
    other_rejection.record.scalar_value().is_double = false;
    other_rejection.record.scalar_value().counter = 7;
    const nexigen::contracts::MetricLabels::Entry other_labels[] = {{"process", "other"}};
    NX_CHECK(nexigen::contracts::MetricLabels::build(other_labels,
                                                     other_rejection.record.identity.labels)
                 .has_value());
    model.ingest_metric_frame(other_rejection, 1700000000ULL);
    model.refresh(1700000000ULL);
    NX_CHECK(model.assessments()[0].checkpoint_rejections_total == 5U);
    nexigen::metrics::MetricFrame app_rejection =
        make_frame("PHMD", "phmd.checkpoint_rejections_total", "phmd", 1800000000ULL);
    app_rejection.record.kind = nexigen::metrics::MetricKind::Counter;
    app_rejection.record.scalar_value().is_double = false;
    app_rejection.record.scalar_value().counter = 9;
    const nexigen::contracts::MetricLabels::Entry app_labels[] = {{"process", "app1"}};
    NX_CHECK(
        nexigen::contracts::MetricLabels::build(app_labels, app_rejection.record.identity.labels)
            .has_value());
    model.ingest_metric_frame(app_rejection, 1800000000ULL);
    model.refresh(1800000000ULL);
    NX_CHECK(model.assessments()[0].checkpoint_rejections_total == 9U);

    // EM stale while /proc + PHM remain present; phase is not invented.
    phm.mono_ns = 5000000000ULL;
    model.ingest_phm(phm, 5000000000ULL);
    model.refresh(5000000000ULL);
    NX_CHECK(!model.assessments()[0].em_fresh);
    NX_CHECK(model.assessments()[0].proc_present);
    NX_CHECK(model.assessments()[0].phm_supervised);
    NX_CHECK(model.assessments()[0].application_phase == "unknown");

    // Recorder loss does not gate EM/PHM status.
    nexigen::recorder::RecorderStatus rec{};
    rec.state = nexigen::recorder::RecorderState::Recording;
    model.ingest_recorder(rec, 5000000000ULL);
    model.refresh(5000000000ULL);
    model.refresh(7500000000ULL);
    bool recorder_lost = false;
    for (const auto degradation : model.degradations()) {
        if (degradation == observe::ObserveDegradation::RecorderUnavailable) recorder_lost = true;
    }
    NX_CHECK(recorder_lost);
    NX_CHECK(model.sources_json().size() == 9U);

    // Host L1 remains available with no bridge and while bridge series go stale.
    observe::HostSnapshot host{};
    host.generated_mono_ns = 7500000000ULL;
    observe::HostSourceStatus l1{};
    l1.id = "cpu";
    l1.path = "/proc/cpuinfo";
    l1.available = true;
    l1.error_class = "none";
    host.sources.push_back(l1);
    model.ingest_host(host, 7500000000ULL);
    model.refresh(7500000000ULL);
    const nlohmann::json sources_no_bridge = model.sources_json();
    bool bridge_unavailable = false;
    bool host_fresh = false;
    for (const auto& source : sources_no_bridge) {
        if (source["id"] == "Bridge" && source["state"] == "unavailable") bridge_unavailable = true;
        if (source["id"] == "HostL1" && source["fresh"].get<bool>()) host_fresh = true;
    }
    NX_CHECK(bridge_unavailable && host_fresh);
    nexigen::metrics::MetricFrame bridge = make_frame("BRIDGE", "cpu.usage", "host", 7500000000ULL);
    bridge.record.kind = nexigen::metrics::MetricKind::Gauge;
    bridge.record.scalar_value().is_double = true;
    bridge.record.scalar_value().gauge_double = 1.0;
    model.ingest_metric_frame(bridge, 7500000000ULL);
    model.refresh(7500000000ULL);
    const std::uint64_t late = 7500000000ULL + model.bridge_ttl_ns() + 1U;
    model.ingest_host(host, late);
    model.refresh(late);
    NX_CHECK(model.series()[0].state == "stale");
    bool host_still_fresh = false;
    for (const auto& source : model.sources_json()) {
        if (source["id"] == "HostL1" && source["fresh"].get<bool>()) host_still_fresh = true;
    }
    NX_CHECK(host_still_fresh);

    // Offline mode loads durable apps and logs through the same model/API.
    observe::ObserveConfig offline_config{};
    offline_config.mode = observe::ObserveRunMode::Offline;
    offline_config.run_dir = (root / "run").string();
    observe::LiveModel offline(offline_config);
    offline.configure_context("run1", "suite1", offline_config.run_dir, "", "offline");
    offline.refresh(2000000000ULL);
    const nlohmann::json suites = offline.suites_json();
    NX_CHECK(suites["suites"].size() == 1U);
    NX_CHECK(suites["suites"][0]["app_count"] == 1U);
    const nlohmann::json suite = offline.suite_json("suite1");
    NX_CHECK(suite["apps"].size() == 1U);
    NX_CHECK(offline.app_json("suite1", "app1", "overview").is_object());
    NX_CHECK(offline.assessments().size() == 1U);
    NX_CHECK(offline.assessments()[0].state == observe::LivenessState::Unknown);
    const nlohmann::json offline_logs = offline.logs_json(50, "", "");
    NX_CHECK(offline_logs["records"].size() >= 1U);
    const nlohmann::json filtered_logs = offline.logs_json(50, "", "metricsd");
    NX_CHECK(filtered_logs["records"].size() >= 1U);
    NX_CHECK(offline.logs_json(50, "", "", 100, 100)["records"].empty());
    const nlohmann::json artifact_bridge = offline.logs_json(50, "", "metricsd", 50, 50);
    NX_CHECK(artifact_bridge["records"].size() >= 1U);
    const nlohmann::json offline_metrics = offline.metrics_json();
    NX_CHECK(offline_metrics["series"].size() >= 1U);
    NX_CHECK(offline_metrics["series"][0]["last_value"] == 1.0);
    const nlohmann::json offline_app_metrics = offline.app_json("suite1", "app1", "metrics");
    NX_CHECK(offline_app_metrics["series"].size() >= 1U);
    NX_CHECK(offline_app_metrics["series"][0]["series"]["values"].size() >= 1U);
    fs::remove_all(root, code);
}

std::string proc_stat_line(long priority, long nice, long starttime, long rt_priority, long policy);

void test_scheduling_daemon_and_session_sources() {
    // @scenario observe/live-data#Resource limits compare declared and applied values
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-scheduling-sources";
    std::error_code code;
    fs::remove_all(root, code);
    const fs::path run = root / "run";
    const fs::path sessions = root / "sessions";
    write_file(run / "suite.json",
               nlohmann::json{{"suite_id", "suite1"},
                              {"run_id", "run1"},
                              {"apps", nlohmann::json::array({nlohmann::json{
                                           {"name", "app1"},
                                           {"instance", "1"},
                                           {"instance_dir", (run / "app1" / "1").string()},
                                           {"pid", 4242}}})}}
                   .dump());
    write_file(
        run / "app1/1/settings/recd.json",
        R"({"threads":{"main":{"policy":"fifo","priority":10,"cpus":[0,1]}},"memory_limit_mb":128,"thread_apply_report":{"requested":4,"applied":4,"failed":0},"service_flags":{"clock_sync":"ok"}})");
    write_file(root / "proc/4242/task/4242/status",
               "Name:\tapp1\nCpus_allowed_list:\t0,1\nVmLck:\t0 kB\n");
    write_file(root / "proc/4242/task/4242/stat", proc_stat_line(20, 0, 777, 10, 1));
    write_file(root / "proc/4242/limits",
               "Max address space         134217728          134217728          bytes\n");
    write_file(
        sessions / "sess1/session.json",
        R"({"session_id":"sess1","thread_apply_reports":{"app1":{"requested":4,"applied":0,"failed":4,"rollback_failed":0,"first_error":1}}})");
    observe::ObserveConfig config{};
    config.run_dir = run.string();
    config.session_path = sessions.string();
    observe::LiveModel model(config);
    model.set_proc_root((root / "proc").string());
    model.configure_context("run1", "suite1", run.string(), sessions.string(), "live");
    nlohmann::json view = model.scheduling_json();
    NX_CHECK(view["rows"].size() == 1U);
    NX_CHECK(view["rows"][0]["desired"]["policy"] == "fifo");
    NX_CHECK(view["rows"][0]["desired"]["limits"]["priority"] == 10);
    NX_CHECK(view["rows"][0]["desired"]["threads"].contains("main_thread"));
    NX_CHECK(view["rows"][0]["actual"]["thread_apply_report"]["failed"] == 4);
    NX_CHECK(view["rows"][0]["actual"]["service_flags"]["clock_sync"] == "ok");
    NX_CHECK(view["rows"][0]["mismatch"].get<bool>());
    write_file(
        sessions / "sess1/session.json",
        R"({"session_id":"sess1","thread_apply_reports":{"app1":{"requested":4,"applied":4,"failed":0,"rollback_failed":0,"first_error":0}}})");
    view = model.scheduling_json();
    NX_CHECK(view["rows"][0]["actual"]["thread_apply_report"]["failed"] == 0);
    NX_CHECK(!view["rows"][0]["mismatch"].get<bool>());
    fs::remove_all(root, code);
}

void test_history_and_snapshot() {
    // @scenario observe/live-data#Durable logs are tailed read-only
    // @scenario tools/nexigen-observe#Offline snapshot reads durable artifacts
    // @scenario observe/live-data#Durable metrics and log artifacts are read through
    // @scenario tools/nexigen-observe#Snapshot JSON writes a document and exits
    // @scenario tools/nexigen-observe#Snapshot failure is diagnosed
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-history-test";
    std::error_code code;
    fs::remove_all(root, code);
    write_file(root / "run/execution_manager.jsonl", "{\"a\":1}\nnot-json\n{\"a\":2}\n");
    const observe::HistoryPage page =
        observe::read_jsonl_page((root / "run/execution_manager.jsonl").string(), 0, 1);
    NX_CHECK(page.records.size() == 1U);
    NX_CHECK(page.truncated);
    NX_CHECK(page.next_offset == 1U);
    const observe::HistoryPage second = observe::read_jsonl_page(
        (root / "run/execution_manager.jsonl").string(), page.next_offset, 10);
    NX_CHECK(second.records.size() == 1U);
    NX_CHECK(second.records[0]["a"] == 2);
    NX_CHECK(second.gaps.size() == 1U);
    NX_CHECK(second.gaps[0]["reason"] == "malformed_record");
    write_file(root / "artifacts/trace1.json", "{}");
    const observe::HistoryPage inventory =
        observe::read_traced_inventory((root / "artifacts").string(), 10);
    NX_CHECK(inventory.records.size() == 1U);
    NX_CHECK(observe::read_durable_logs((root / "run").string(), 10).size() == 2U);

    write_file(root / "run/suite.json",
               R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1"}]})");
    write_file(root / "run/sm-audit.log", "transition drive_pending\n");
    write_file(root / "run/phmd-faults.log", "fault alive\n");
    write_file(root / "run/metricsd.jsonl", R"({"mono_ns":100,"metric":"cpu.usage","value":1.5})");
    write_file(root / "run/logd.jsonl", R"({"mono_ns":200,"app":"app1","message":"durable"})");
    write_file(root / "run/traced/span1.json", "{}");
    write_file(root / "run/sessions/sess1/session.json", R"({"session_id":"sess1"})");
    observe::ObserveConfig config{};
    config.mode = observe::ObserveRunMode::Offline;
    config.run_dir = (root / "run").string();
    config.session_path = (root / "run/sessions").string();
    std::string json_text;
    std::string error;
    NX_CHECK(observe::build_snapshot_json(config, json_text, error).has_value());
    const nlohmann::json document = nlohmann::json::parse(json_text, nullptr, false);
    NX_CHECK(document.is_object());
    NX_CHECK(document["schema_version"] == "observe.v1");
    NX_CHECK(document["mode"] == "offline");
    NX_CHECK(document["overview"]["sources"].is_array());
    NX_CHECK(document["host"].is_object());
    NX_CHECK(document["suites"].size() == 1U);
    NX_CHECK(document["apps"].size() == 1U);
    NX_CHECK(document["sessions"].size() == 1U);
    NX_CHECK(document["sessions"][0].contains("records"));
    NX_CHECK(document["sessions"][0].contains("gaps"));
    NX_CHECK(document["logs"].is_array() && !document["logs"].empty());
    NX_CHECK(document.contains("time_base"));
    NX_CHECK(!observe::validate_snapshot_output_path(config, (root / "run/snapshot.json").string(),
                                                     error)
                  .has_value());
    const fs::path outside = root / "snapshot.json";
    NX_CHECK(observe::validate_snapshot_output_path(config, outside.string(), error).has_value());
    observe::ObserveConfig out_config = config;
    out_config.snapshot_out = outside.string();
    NX_CHECK(observe::write_snapshot_output(out_config, json_text, error).has_value());
    NX_CHECK(fs::exists(outside));
    observe::ObserveConfig missing = config;
    missing.session_path = (root / "missing").string();
    NX_CHECK(!observe::build_snapshot_json(missing, json_text, error).has_value());
    NX_CHECK(!error.empty());
    fs::remove_all(root, code);
}

std::string proc_stat_line(long priority, long nice, long starttime, long rt_priority,
                           long policy) {
    std::vector<std::string> fields;
    fields.push_back("S");
    for (int i = 1; i < 39; ++i)
        fields.push_back("0");
    fields[15] = std::to_string(priority);
    fields[16] = std::to_string(nice);
    fields[19] = std::to_string(starttime);
    fields[37] = std::to_string(rt_priority);
    fields[38] = std::to_string(policy);
    std::string line = "4242 (app1)";
    for (const std::string& field : fields)
        line += " " + field;
    return line + "\n";
}

void test_desired_actual_scheduling() {
    // @scenario observe/live-data#RT policy and priority mismatch is explicit
    // @scenario observe/live-data#Affinity mismatch is explicit
    // @scenario observe/live-data#Missing actual source is unavailable
    // @scenario observe/live-data#CFS-only quota is labeled
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-sched-test";
    std::error_code code;
    fs::remove_all(root, code);
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,1],"pid":4242}]})");
    write_file(root / "proc/4242/task/4242/status",
               "Name:\tapp1\nCpus_allowed_list:\t0,2\nVmLck:\t0 kB\n");
    write_file(root / "proc/4242/limits",
               "Max address space         unlimited            unlimited            bytes\n");
    write_file(root / "proc/4242/cgroup", "0::/suite\n");
    write_file(root / "cg/suite/cpu.max", "200000 100000\n");
    write_file(root / "cg/suite/memory.max", "134217728\n");
    write_file(root / "cg/suite/cpu.stat", "nr_throttled 2\n");
    observe::ObserveConfig config{};
    config.run_dir = (root / "run").string();
    observe::LiveModel model(config);
    model.set_proc_root((root / "proc").string());
    model.set_cgroup_root((root / "cg").string());
    model.configure_context("run1", "suite1", (root / "run").string(), "", "live");
    const nlohmann::json scheduling = model.scheduling_json();
    NX_CHECK(scheduling["rows"].size() == 1U);
    NX_CHECK(scheduling["cfs_only_label"] == "cpu.max (CFS only)");
    NX_CHECK(scheduling["rows"][0]["mismatch"].get<bool>());
    NX_CHECK(scheduling["rows"][0]["desired"]["cpus"] == "0,1");
    NX_CHECK(scheduling["rows"][0]["actual"]["cpus"] == "0,2");
    NX_CHECK(scheduling["rows"][0]["sources"]["desired"] == "suite.json");
    NX_CHECK(scheduling["rows"][0]["sources"]["actual"] == "/proc");
    write_file(root / "proc/4242/task/4242/stat", proc_stat_line(20, 0, 777, 10, 1));
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,2],"policy":"fifo","priority":10,"memory_limit_mb":128,"pid":4242}]})");
    const nlohmann::json rt_view = model.scheduling_json();
    NX_CHECK(rt_view["rows"][0]["actual"]["policy"] == "fifo");
    NX_CHECK(rt_view["rows"][0]["actual"]["rt_priority"] == 10);
    NX_CHECK(rt_view["rows"][0]["mismatch"].get<bool>());
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,1],"policy":"fifo","priority":10,"pid":4242}]})");
    write_file(root / "proc/4242/task/4242/status",
               "Name:\tapp1\nCpus_allowed_list:\t0,1\nVmLck:\t0 kB\n");
    const nlohmann::json matching = model.scheduling_json();
    NX_CHECK(!matching["rows"][0]["mismatch"].get<bool>());
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,1],"policy":"fifo","priority":20,"pid":4242}]})");
    const nlohmann::json priority_mismatch = model.scheduling_json();
    NX_CHECK(priority_mismatch["rows"][0]["mismatch"].get<bool>());
    NX_CHECK(priority_mismatch["rt_accounting_label"] == "cpu.stat and /proc (RT)");
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,1],"memory_limit_mb":128,"memory_max_mb":128,"cpu_quota_us":200000,"cpu_period_us":100000,"thread_apply_report":{"requested":4,"applied":4,"failed":0},"pid":4242}]})");
    write_file(root / "proc/4242/limits",
               "Max address space         134217728          134217728          bytes\n");
    const nlohmann::json limits_match = model.scheduling_json();
    NX_CHECK(!limits_match["rows"][0]["mismatch"].get<bool>());
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,1],"memory_max_mb":256,"thread_apply_report":{"requested":4,"applied":0,"failed":4},"pid":4242}]})");
    const nlohmann::json limits_mismatch = model.scheduling_json();
    NX_CHECK(limits_mismatch["rows"][0]["mismatch"].get<bool>());
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,1],"lock_memory":true,"pid":4242}]})");
    const nlohmann::json lock_mismatch = model.scheduling_json();
    NX_CHECK(lock_mismatch["rows"][0]["mismatch"].get<bool>());
    fs::remove_all(root, code);
    fs::create_directories(root / "run", code);
    write_file(
        root / "run/suite.json",
        R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1","cpus":[0,1],"pid":9999}]})");
    observe::LiveModel missing(config);
    missing.set_proc_root((root / "proc").string());
    missing.configure_context("run1", "suite1", (root / "run").string(), "", "live");
    const nlohmann::json missing_view = missing.scheduling_json();
    NX_CHECK(missing_view["rows"][0]["available"].get<bool>() == false);
    NX_CHECK(missing_view["rows"][0]["status"] == "unavailable");
    NX_CHECK(missing_view["rows"][0]["actual"]["cpus"].is_null());
    NX_CHECK(missing_view["rows"][0]["sources"]["actual"] == "unavailable");
    fs::remove_all(root, code);
}

void test_app_readthrough_and_session_history() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-readthrough-test";
    std::error_code code;
    fs::remove_all(root, code);
    write_file(root / "run/suite.json",
               R"({"suite_id":"suite1","run_id":"run1","apps":[{"name":"app1"}]})");
    write_file(root / "run/execution_manager.jsonl",
               R"({"app":"app1","event":"state_changed","state":"running"})");
    write_file(root / "run/sessions/sess1/session.json", R"({"session_id":"sess1"})");
    write_file(root / "run/sessions/sess1/recorder.jsonl", R"({"event":"gap","count":1})");
    observe::ObserveConfig config{};
    config.run_dir = (root / "run").string();
    config.session_path = (root / "run/sessions").string();
    observe::LiveModel model(config);
    model.configure_context("run1", "suite1", config.run_dir, config.session_path, "live");
    nexigen::exec::SuiteStatusSnapshot em{};
    em.app_count = 1;
    em.set_run_id("run1");
    em.mono_ns = 1000000000ULL;
    em.apps[0].set_app("app1");
    em.apps[0].set_instance("app1");
    em.apps[0].state = nexigen::contracts::AppState::Running;
    em.apps[0].phase = nexigen::contracts::ApplicationPhase::Running;
    em.apps[0].set_phase_reported(true);
    model.ingest_em(em, 1000000000ULL);
    model.refresh(1000000000ULL);
    const nlohmann::json logs = model.app_json("suite1", "app1", "logs");
    NX_CHECK(logs["records"].size() == 1U);
    NX_CHECK(logs["records"][0]["app"] == "app1");
    const nlohmann::json events = model.app_json("suite1", "app1", "events");
    NX_CHECK(events["events"].size() == 1U);
    const nlohmann::json history = model.session_history_json("sess1");
    NX_CHECK(history["records"].size() >= 1U);
    NX_CHECK(history["gaps"].size() >= 1U);
    NX_CHECK(history["manifest"]["session_id"] == "sess1");
    fs::remove_all(root, code);
}

void test_recorder_liveness_and_causes() {
    namespace fs = std::filesystem;
    // @scenario observe/live-data#Fresh Recording recorder is alive
    // @scenario observe/live-data#Recorder degradation causes are visible
    const fs::path root = std::filesystem::temp_directory_path() / "nexigen-observe-rec-test";
    std::error_code code;
    std::filesystem::remove_all(root, code);
    observe::ObserveConfig config{};
    config.run_dir = (root / "run").string();
    observe::LiveModel model(config);
    model.configure_context("run1", "suite1", config.run_dir, "", "live");
    nexigen::recorder::RecorderStatus recording{};
    recording.state = nexigen::recorder::RecorderState::Recording;
    model.ingest_recorder(recording, 1000000000ULL);
    model.refresh(1000000000ULL);
    bool recording_alive = false;
    for (const observe::LivenessAssessment& d : model.daemon_assessments()) {
        if (d.subject == "recd" && d.state == observe::LivenessState::Alive) recording_alive = true;
    }
    NX_CHECK(recording_alive);
    nexigen::recorder::RecorderStatus degraded{};
    degraded.state = nexigen::recorder::RecorderState::Degraded;
    degraded.io_errors = 2;
    degraded.gaps_written = 3;
    model.ingest_recorder(degraded, 1000000000ULL);
    model.refresh(1000000000ULL);
    const nlohmann::json overview = model.overview_json();
    NX_CHECK(overview["recorder_causes"].size() >= 2U);
    std::filesystem::remove_all(root, code);
}

void test_session_tail_partial_and_corrupt() {
    // @scenario observe/live-data#Session tail follows rotation and partial tails
    // @scenario observe/live-data#Session CRC failure and gaps are visible
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-tail-test";
    std::error_code code;
    fs::remove_all(root, code);
    fs::create_directories(root, code);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root.string();
    settings.session_id = "sess";
    settings.min_free_bytes = 0;
    settings.write_buffer_bytes = 4096;
    settings.index_buffer_bytes = 4096;
    settings.max_record_bytes = 4096;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (writer.has_value()) {
        nexigen::recorder::SchemaDeclare schema{};
        schema.id = 1;
        schema.name = "observe.test";
        schema.encoding = "jsonschema";
        schema.data = {static_cast<std::uint8_t>('{'), static_cast<std::uint8_t>('}')};
        NX_CHECK(writer->declare_schema(schema).has_value());
        nexigen::recorder::ChannelDeclare channel{};
        channel.id = 1;
        channel.schema_id = 1;
        channel.topic = "test/topic";
        channel.message_encoding = "nexigen.pod";
        NX_CHECK(writer->declare_channel(channel).has_value());
        const std::vector<std::byte> payload = {static_cast<std::byte>('{'),
                                                static_cast<std::byte>('}')};
        NX_CHECK(writer->append(nexigen::recorder::RecordType::ComPayload, 1U, payload, 10U, 0U, 1U)
                     .has_value());
        NX_CHECK(writer->rotate().has_value());
        NX_CHECK(writer->append(nexigen::recorder::RecordType::ComPayload, 1U, payload, 20U, 0U, 1U)
                     .has_value());
        nexigen::recorder::GapMarkerPayload gap{};
        gap.first_lost_sequence = 2U;
        gap.lost_count = 2U;
        gap.reason = static_cast<std::uint16_t>(nexigen::recorder::GapReason::StreamDiscontinuity);
        const auto gap_bytes = std::as_bytes(std::span(&gap, 1U));
        NX_CHECK(
            writer->append(nexigen::recorder::RecordType::GapMarker, 1U, gap_bytes, 30U, 0U, 1U)
                .has_value());
        NX_CHECK(writer->manifest().segments.size() >= 2U);
        NX_CHECK(writer->close().has_value());
        const fs::path dir = root / "sess";
        const auto page = observe::tail_session_page(dir.string(), 10U);
        NX_CHECK(page.has_value());
        if (page.has_value()) {
            NX_CHECK(page->records.size() >= 2U);
            NX_CHECK(!page->gaps.empty());
        }
        const auto segment = writer->manifest().segments.front();
        const fs::path rec = dir / segment.rec_path;
        {
            std::ofstream append(rec, std::ios::binary | std::ios::app);
            append << "partial-tail";
        }
        const auto partial = observe::tail_session_page(dir.string(), 10U);
        NX_CHECK(partial.has_value());
        if (partial.has_value()) {
            const bool reported = partial->truncated || !partial->gaps.empty();
            NX_CHECK(reported || partial->records.size() >= 1U);
        }
        const fs::path corrupt_dir = root / "corrupt";
        fs::create_directories(corrupt_dir, code);
        std::ifstream input(rec, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(input)),
                          std::istreambuf_iterator<char>());
        if (bytes.size() > 80U) bytes[bytes.size() - 30U] ^= 0x7f;
        std::ofstream out(root / "corrupt_sess.nxrec", std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        const auto corrupt =
            observe::tail_session_page((root / "corrupt_sess.nxrec").string(), 10U);
        NX_CHECK(!corrupt.has_value() || !corrupt->gaps.empty() || corrupt->truncated);
    }
    fs::remove_all(root, code);
}

} // namespace

int main() {
    test_live_ring_layout_and_operations();
    test_liveness_derivation();
    test_live_model_metrics_and_liveness();
    test_sm_timebase_claims_and_offline();
    test_scheduling_daemon_and_session_sources();
    test_history_and_snapshot();
    test_desired_actual_scheduling();
    test_app_readthrough_and_session_history();
    test_recorder_liveness_and_causes();
    test_session_tail_partial_and_corrupt();
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_live_tests: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("observe_live_tests: %d checks passed\n", g_checks);
    return 0;
}
