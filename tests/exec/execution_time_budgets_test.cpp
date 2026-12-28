// nexigen::exec execution-time budget tests — cpu.stat parsing, throttled-state
// tracking, the per-group meter, and the edge-triggered supervisor tick
// (change execution-time-budgets; spec exec/execution-time-supervision).
//
// Cgroup verification uses a manifest-declared cgroup root instead of
// /sys/fs/cgroup: the suite already treats that root as a plain filesystem path
// (see test_cgroup_budgets in app_suite_test.cpp), which lets an unprivileged
// test exercise cpu.max and cpu.stat without creating a real kernel cgroup.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/resource/detail/cpu_stat.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/control/detail/execution_time_monitor.hpp>
#include <nexigen/exec/control/detail/start_report.hpp>
#include <nexigen/exec/process/child_process.hpp>
#include <nexigen/exec/resource/detail/throttle_tracker.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/exec/control/execution_manager_metrics.hpp>
#include <nexigen/exec/suite/detail/suite_runtime_state.hpp>
#include <nexigen/exec/suite/detail/suite_supervisor.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/histogram_snapshot.hpp>
#include <nexigen/metrics/metric_record.hpp>

namespace app = nexigen::app;
namespace core = nexigen::core;
namespace exec = nexigen::exec;
namespace detail = nexigen::exec::detail;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;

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

void run_suite(const char* name, void (*body)()) {
    const int before_checks = g_checks;
    const int before_failures = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

std::string unique_dir(std::string_view tag) {
    static int counter = 0;
    ++counter;
    return "/tmp/opencode/nexigen_exec_time_" + std::string(tag) + "_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" + std::to_string(counter);
}

void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

void write_text(const std::string& path, std::string_view text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

std::string read_text(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

int count_occurrences(std::string_view text, std::string_view needle) {
    int count = 0;
    for (std::size_t position = text.find(needle); position != std::string_view::npos;
         position = text.find(needle, position + needle.size())) {
        ++count;
    }
    return count;
}

std::size_t heap_in_use() noexcept {
    return static_cast<std::size_t>(mallinfo2().uordblks);
}

std::string g_control_marker_path{};

std::unique_ptr<exec::ControlHost> make_marking_control_host(const exec::SuiteManifest&,
                                                             const app::RunIdentity&) {
    if (!g_control_marker_path.empty()) {
        const int fd = ::open(g_control_marker_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            static_cast<void>(::close(fd));
        }
    }
    return nullptr;
}

exec::ResourceGroupConfig cpu_group(std::string name, std::uint64_t quota_us) {
    exec::ResourceGroupConfig group{};
    group.name = std::move(name);
    group.cpu_quota_us = quota_us;
    group.cpu_period_us = 100000U;
    return group;
}

exec::SuiteManifest manifest_with(const std::string& cgroup_root) {
    exec::SuiteManifest manifest{};
    manifest.version = 1U;
    manifest.run_id = "run-timing";
    manifest.suite_id = "timing";
    manifest.cgroup_root = cgroup_root;
    return manifest;
}

void write_stat(const std::string& cgroup_path, std::uint64_t nr_throttled,
                std::uint64_t throttled_usec) {
    std::error_code error;
    std::filesystem::create_directories(cgroup_path, error);
    write_text(cgroup_path + "/cpu.stat", "usage_usec 1000\n"
                                          "user_usec 600\n"
                                          "system_usec 400\n"
                                          "nr_periods 20\n"
                                          "nr_throttled " +
                                              std::to_string(nr_throttled) + "\nthrottled_usec " +
                                              std::to_string(throttled_usec) + "\n");
}

// --- 1.1: cpu.stat reader ---------------------------------------------------

void test_cpu_stat_parsing() {
    detail::CpuStat stat{};
    NX_CHECK(detail::parse_cpu_stat("usage_usec 1000\n"
                                    "nr_periods 3\n"
                                    "nr_throttled 7\n"
                                    "throttled_usec 1234\n",
                                    stat)
                 .has_value());
    NX_CHECK(stat.nr_throttled == 7U);
    NX_CHECK(stat.throttled_usec == 1234U);
    NX_CHECK(contains(stat.to_string(), "nr_throttled=7"));
    NX_CHECK(std::format("{}", stat) == stat.to_string());

    // Missing keys and malformed values are rejected.
    detail::CpuStat untouched{};
    NX_CHECK(!detail::parse_cpu_stat("nr_throttled 1\n", untouched).has_value());
    NX_CHECK(
        !detail::parse_cpu_stat("nr_throttled 1\nthrottled_usec fast\n", untouched).has_value());
    NX_CHECK(!detail::parse_cpu_stat("nr_throttled 1x\nthrottled_usec 2\n", untouched).has_value());
    NX_CHECK(untouched.nr_throttled == 0U && untouched.throttled_usec == 0U);
}

void test_cpu_stat_file_and_zero_diff() {
    const std::string root = unique_dir("stat");
    exec::SuiteManifest manifest = manifest_with(root + "/cg");
    manifest.resource_groups.push_back(cpu_group("budgeted", 50000U));
    const std::string cgroup =
        exec::resource_group_cgroup_path(manifest, manifest.resource_groups[0]);
    write_stat(cgroup, 4U, 900U);

    detail::CpuStat first{};
    detail::CpuStat second{};
    NX_CHECK(detail::read_cpu_stat(cgroup, first).has_value());
    NX_CHECK(detail::read_cpu_stat(cgroup, second).has_value());
    NX_CHECK(first.nr_throttled == 4U);
    NX_CHECK(first.throttled_usec == 900U);
    NX_CHECK(second.nr_throttled == first.nr_throttled);
    NX_CHECK(second.throttled_usec == first.throttled_usec);

    // A repeated read reports a zero diff through the tracker.
    detail::ThrottleTracker tracker = detail::ThrottleTracker::from_manifest(manifest);
    NX_CHECK(!tracker.observe("budgeted", first).advanced);
    const detail::ThrottleTracker::Delta repeated = tracker.observe("budgeted", second);
    NX_CHECK(repeated.tracked);
    NX_CHECK(!repeated.advanced);
    NX_CHECK(repeated.advance_usec == 0U);

    // A missing file is a status error, not an empty sample.
    detail::CpuStat missing{};
    NX_CHECK(!detail::read_cpu_stat(root + "/cg/absent", missing).has_value());
    NX_CHECK(!detail::read_cpu_stat("", missing).has_value());

    remove_tree(root);
}

// --- 1.2: throttled-state tracking ------------------------------------------

void test_throttle_tracker() {
    exec::SuiteManifest manifest = manifest_with("/sys/fs/cgroup");
    manifest.resource_groups.push_back(cpu_group("budgeted", 50000U));
    exec::ResourceGroupConfig memory_only{};
    memory_only.name = "memory_only";
    memory_only.memory_max_mb = 16U;
    manifest.resource_groups.push_back(memory_only);

    detail::ThrottleTracker tracker = detail::ThrottleTracker::from_manifest(manifest);
    NX_CHECK(tracker.tracked_group_count() == 1U);
    NX_CHECK(tracker.tracks("budgeted"));
    NX_CHECK(!tracker.tracks("memory_only"));
    NX_CHECK(!tracker.tracks("absent"));

    // A non-budgeted group is skipped and never gains state.
    const detail::ThrottleTracker::Delta skipped =
        tracker.observe("memory_only", detail::CpuStat{5U, 1000U});
    NX_CHECK(!skipped.tracked);
    NX_CHECK(!skipped.advanced);
    NX_CHECK(!tracker.tracks("memory_only"));

    // First sample is a baseline, the next advance is the entering edge.
    NX_CHECK(!tracker.observe("budgeted", detail::CpuStat{0U, 0U}).advanced);
    const detail::ThrottleTracker::Delta entered =
        tracker.observe("budgeted", detail::CpuStat{1U, 250U});
    NX_CHECK(entered.advanced);
    NX_CHECK(entered.entered);
    NX_CHECK(!entered.recovered);
    NX_CHECK(entered.advance_usec == 250U);
    NX_CHECK(tracker.throttled("budgeted"));

    // Sustained throttling: still advancing, but not a new edge.
    const detail::ThrottleTracker::Delta sustained =
        tracker.observe("budgeted", detail::CpuStat{2U, 400U});
    NX_CHECK(sustained.advanced);
    NX_CHECK(!sustained.entered);
    NX_CHECK(sustained.advance_usec == 150U);

    // Recovery clears the edge without reporting an advance.
    const detail::ThrottleTracker::Delta recovered =
        tracker.observe("budgeted", detail::CpuStat{2U, 400U});
    NX_CHECK(!recovered.advanced);
    NX_CHECK(recovered.recovered);
    NX_CHECK(!tracker.throttled("budgeted"));

    // A later advance logs again.
    const detail::ThrottleTracker::Delta reentered =
        tracker.observe("budgeted", detail::CpuStat{3U, 700U});
    NX_CHECK(reentered.entered);
    NX_CHECK(reentered.advance_usec == 300U);
    NX_CHECK(contains(tracker.to_string(), "groups=1"));
}

// --- 2.1: execution-manager meter -------------------------------------------

void test_metrics_surface() {
    exec::ExecutionManagerMetrics metrics{4U};
    NX_CHECK(!metrics.has_group("budgeted"));
    NX_CHECK(metrics.throttled_usec("budgeted") == 0U);
    NX_CHECK(exec::ExecutionManagerMetrics::metric_name("motion") ==
             "exec.cpu.throttled_usec.motion");

    NX_CHECK(metrics.register_group("budgeted").has_value());
    NX_CHECK(metrics.has_group("budgeted"));
    NX_CHECK(metrics.throttled_usec("budgeted") == 0U);

    metrics.add_throttled_usec("budgeted", 300U);
    metrics.add_throttled_usec("budgeted", 200U);
    NX_CHECK(metrics.throttled_usec("budgeted") == 500U);
    NX_CHECK(contains(metrics.to_string(), "budgeted=500"));
    NX_CHECK(std::format("{}", metrics) == metrics.to_string());

    // Unknown groups are ignored, duplicates and invalid names are rejected.
    metrics.add_throttled_usec("absent", 100U);
    NX_CHECK(metrics.throttled_usec("absent") == 0U);
    const auto duplicate = metrics.register_group("budgeted");
    NX_CHECK(!duplicate.has_value());
    NX_CHECK(duplicate.error().code == core::ErrorCode::InvalidArgument);
    NX_CHECK(duplicate.error().group == "budgeted");
    NX_CHECK(!metrics.register_group("").has_value());
    NX_CHECK(metrics.register_group(std::string(39U, 'a')).has_value());
    NX_CHECK(!metrics.register_group(std::string(40U, 'a')).has_value());
    NX_CHECK(!metrics.register_group(std::string(64U, 'a')).has_value());
}

// --- 2.1: transport sink publishing -----------------------------------------

class RecordingMetricSink final : public exec::ExecutionManagerMetricSink {
public:
    [[nodiscard]] core::Status start() noexcept override {
        ++starts;
        started_ = true;
        return {};
    }

    [[nodiscard]] core::Status
    on_event(const metrics::MetricBatchSnapshot& batch) noexcept override {
        ++batches;
        last_records = batch.record_count;
        if (batch.records != nullptr && batch.record_count > 0U) {
            last_counter = batch.records[0].scalar.counter;
        }
        return {};
    }

    [[nodiscard]] core::Status flush() noexcept override { return {}; }

    [[nodiscard]] bool active() const noexcept override { return started_; }

    int starts{0};
    int batches{0};
    std::uint32_t last_records{0};
    std::uint64_t last_counter{0};

private:
    bool started_{false};
};

RecordingMetricSink* g_recording_sink = nullptr;

std::unique_ptr<exec::ExecutionManagerMetricSink> make_recording_sink(std::string_view /*run_id*/) {
    auto sink = std::make_unique<RecordingMetricSink>();
    g_recording_sink = sink.get();
    return sink;
}

struct RecordingSinkGuard {
    RecordingSinkGuard() { exec::set_execution_manager_metric_sink_factory(&make_recording_sink); }
    ~RecordingSinkGuard() {
        exec::set_execution_manager_metric_sink_factory(nullptr);
        g_recording_sink = nullptr;
    }
    [[nodiscard]] RecordingMetricSink* sink() const noexcept { return g_recording_sink; }
};

void test_metric_sink_publish() {
    RecordingSinkGuard guard;
    exec::ExecutionManagerMetrics metrics{1U, "run-42"};
    NX_CHECK(metrics.register_group("g").has_value());
    metrics.add_throttled_usec("g", 700U);
    // The sink stays unstarted until the registrar calls start(); publishing
    // before that is a no-op.
    NX_CHECK(contains(metrics.to_string(), "sink_active=false"));
    NX_CHECK(metrics.publish().has_value());
    NX_CHECK(guard.sink() != nullptr);
    NX_CHECK(guard.sink()->batches == 0);
    NX_CHECK(metrics.start().has_value());
    NX_CHECK(guard.sink()->starts == 1);
    NX_CHECK(contains(metrics.to_string(), "sink_active=true"));
    NX_CHECK(metrics.publish().has_value());
    NX_CHECK(guard.sink()->batches == 1);
    NX_CHECK(guard.sink()->last_records == 1U);
    NX_CHECK(guard.sink()->last_counter == 700U);
}

void test_monitor_publishes_on_tick() {
    const std::string root = unique_dir("sink_tick");
    const std::string cgroup_root = root + "/cg";
    exec::SuiteManifest manifest = manifest_with(cgroup_root);
    manifest.resource_groups.push_back(cpu_group("budgeted", 50000U));
    const std::string cgroup_path =
        exec::resource_group_cgroup_path(manifest, manifest.resource_groups[0]);
    write_stat(cgroup_path, 0U, 0U);

    RecordingSinkGuard guard;
    detail::ExecutionTimeMonitor monitor{};
    NX_CHECK(monitor.initialize(manifest).has_value());
    NX_CHECK(guard.sink() != nullptr);
    NX_CHECK(guard.sink()->starts == 1);
    // Initialization primes the baseline and starts the transport without
    // publishing a zero batch.
    NX_CHECK(guard.sink()->batches == 0);

    write_stat(cgroup_path, 1U, 500U);
    monitor.sample();
    NX_CHECK(monitor.throttled_usec("budgeted") == 500U);
    NX_CHECK(guard.sink()->batches == 1);
    NX_CHECK(guard.sink()->last_counter == 500U);

    remove_tree(root);
}

void test_no_budgeted_groups_no_transport() {
    RecordingSinkGuard guard;
    exec::SuiteManifest manifest = manifest_with("/tmp/opencode/unused-cgroup");
    detail::ExecutionTimeMonitor monitor{};
    NX_CHECK(monitor.initialize(manifest).has_value());
    NX_CHECK(guard.sink() != nullptr);
    // The supervisor-tick histogram is always registered, so the transport
    // opens even without budgeted groups; no counter is created.
    NX_CHECK(monitor.has_tick_jitter());
    NX_CHECK(guard.sink()->starts == 1);
    NX_CHECK(guard.sink()->batches == 0);
}

void test_tick_jitter_histogram() {
    exec::ExecutionManagerMetrics metrics{1U};
    NX_CHECK(!metrics.has_tick_jitter());
    metrics.record_tick_jitter_us(1.0);
    NX_CHECK(metrics.tick_jitter_snapshot().count == 0U);
    NX_CHECK(!metrics.tick_jitter_record().has_value());
    NX_CHECK(metrics.register_tick_jitter().has_value());
    NX_CHECK(metrics.has_tick_jitter());
    const auto duplicate = metrics.register_tick_jitter();
    NX_CHECK(!duplicate.has_value());
    NX_CHECK(duplicate.error().code == core::ErrorCode::InvalidArgument);
    NX_CHECK(duplicate.error().group == exec::tick_jitter_metric_name);

    // An exhausted explicit-histogram pool fails registration too, naming the
    // instrument with the provider's error code.
    exec::ExecutionManagerMetrics no_histogram{1U, std::string_view{}, 0U};
    const auto failed = no_histogram.register_tick_jitter();
    NX_CHECK(!failed.has_value());
    NX_CHECK(failed.error().code == core::ErrorCode::BufferFull);
    NX_CHECK(failed.error().group == exec::tick_jitter_metric_name);

    // Record outside the trap first (first-use thread slot assignment is still
    // allocation-free, but warm it explicitly), then prove recording is clean.
    metrics.record_tick_jitter_us(0.2);
    const std::size_t before = heap_in_use();
    for (std::size_t index = 0; index < 20'000U; ++index) {
        metrics.record_tick_jitter_us(0.2 + static_cast<double>(index % 1000U) * 0.001);
    }
    const std::size_t after = heap_in_use();
    // @scenario exec/execution-time-supervision#Recording is wait-free and allocation-free
    NX_CHECK(after == before);

    const auto record = metrics.tick_jitter_record();
    NX_CHECK(record.has_value());
    if (record.has_value()) {
        NX_CHECK(std::string_view{record->identity.meter_name} == "exec");
        NX_CHECK(std::string_view{record->identity.meter_version} == "1.0.0");
        NX_CHECK(std::string_view{record->identity.metric_name} == exec::tick_jitter_metric_name);
        NX_CHECK(std::string_view{record->identity.unit} == "us");
        NX_CHECK(record->kind == metrics::MetricKind::ExplicitHistogram);
        NX_CHECK(record->concurrency == metrics::ConcurrencyPolicy::MultiThreaded);
        NX_CHECK(record->access == metrics::AccessPolicy::Readable);
        NX_CHECK(record->reset == metrics::ResetPolicy::Cumulative);
        const metrics::HistogramSnapshot& snapshot = record->histogram;
        NX_CHECK(snapshot.count == 20'001U);
        // @scenario exec/execution-time-supervision#Tick snapshots expose p99.9
        NX_CHECK(snapshot.bucket_count ==
                 static_cast<std::uint32_t>(exec::tick_jitter_bounds.size() + 1U));
        NX_CHECK(snapshot.buckets_lower[0] == 0.0);
        NX_CHECK(snapshot.p50 > 0.0);
        NX_CHECK(snapshot.p90 >= snapshot.p50);
        NX_CHECK(snapshot.p99 >= snapshot.p90);
        NX_CHECK(snapshot.p999 >= snapshot.p99);
        NX_CHECK(snapshot.min >= 0.2);
        NX_CHECK(snapshot.max <= 2.0);
    }
    NX_CHECK(contains(metrics.to_string(), "tick_jitter=true"));
}

void test_supervisor_tick_records_histogram() {
    exec::SuiteManifest manifest = manifest_with("/tmp/opencode/unused-cgroup");
    detail::RuntimeSuite suite{};
    suite.manifest = &manifest;
    suite.stop_path = "/tmp/opencode/nexigen-latency-no-such-stop-file";
    NX_CHECK(suite.execution_time.initialize(manifest).has_value());
    NX_CHECK(suite.execution_time.has_tick_jitter());
    detail::supervisor_tick(suite, manifest, 1'000'000U);
    NX_CHECK(suite.execution_time.tick_jitter_snapshot().count == 1U);
}

void test_supervisor_tick_publishes_counter() {
    const std::string root = unique_dir("tick_publish");
    const std::string cgroup_root = root + "/cg";
    exec::SuiteManifest manifest = manifest_with(cgroup_root);
    manifest.resource_groups.push_back(cpu_group("budgeted", 50000U));
    const std::string cgroup_path =
        exec::resource_group_cgroup_path(manifest, manifest.resource_groups[0]);
    write_stat(cgroup_path, 0U, 0U);

    RecordingSinkGuard guard;
    detail::RuntimeSuite suite{};
    suite.manifest = &manifest;
    suite.stop_path = root + "/missing-stop";
    NX_CHECK(suite.execution_time.initialize(manifest).has_value());
    NX_CHECK(guard.sink() != nullptr);
    NX_CHECK(guard.sink()->batches == 0);

    write_stat(cgroup_path, 1U, 650U);
    detail::supervisor_tick(suite, manifest, 1'000'000U);
    // @scenario exec/execution-time-supervision#The counter is published on the supervisor tick
    NX_CHECK(suite.execution_time.throttled_usec("budgeted") == 650U);
    NX_CHECK(guard.sink()->batches == 1);
    NX_CHECK(guard.sink()->last_counter == 650U);
    remove_tree(root);
}

void test_benchmark_harness_does_not_duplicate_metric() {
    const std::string root = unique_dir("benchmark_no_metric");
    exec::SuiteManifest manifest = manifest_with(root + "/cg");
    detail::RuntimeSuite suite{};
    suite.manifest = &manifest;
    suite.stop_path = root + "/missing-stop";
    // The benchmark harness builds the same minimal RuntimeSuite and never
    // initializes ExecutionTimeMonitor, so no histogram is registered.
    NX_CHECK(!suite.execution_time.has_tick_jitter());
    detail::supervisor_tick(suite, manifest, 1'000'000U);
    NX_CHECK(!suite.execution_time.has_tick_jitter());
    NX_CHECK(suite.execution_time.tick_jitter_snapshot().count == 0U);

    const std::filesystem::path repo =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    const std::string harness =
        read_text((repo / "benchmarks/latency/suite_tick_benchmark.cpp").string());
    const std::string header =
        read_text((repo / "benchmarks/latency/suite_tick_benchmark.hpp").string());
    const std::string scenario =
        read_text((repo / "benchmarks/latency/supervisor_scenario.cpp").string());
    NX_CHECK(!harness.empty() && !header.empty() && !scenario.empty());
    // @scenario exec/execution-time-supervision#The benchmark harness does not duplicate the metric
    NX_CHECK(!contains(harness, "tick_jitter") && !contains(header, "tick_jitter") &&
             !contains(scenario, "tick_jitter"));
    NX_CHECK(!contains(harness, "ExecutionManagerMetrics") &&
             !contains(harness, "execution_time.initialize"));
    NX_CHECK(!contains(harness, "NEXIGEN_LATENCY_INJECT") &&
             contains(scenario, "NEXIGEN_LATENCY_INJECT_NS"));

    std::error_code error;
    bool production_hook_free = true;
    for (const char* directory : {"src/exec", "include/nexigen/exec"}) {
        const std::filesystem::path base = repo / directory;
        NX_CHECK(std::filesystem::is_directory(base));
        for (const auto& entry : std::filesystem::recursive_directory_iterator(base, error)) {
            if (!entry.is_regular_file()) {
                continue;
            }
            const std::string text = read_text(entry.path().string());
            if (contains(text, "NEXIGEN_LATENCY_INJECT")) {
                production_hook_free = false;
            }
        }
    }
    NX_CHECK(production_hook_free);
    remove_tree(root);
}

void test_startup_failure_names_instrument() {
    const std::string root = unique_dir("tickfail");
    const std::string suite_dir = root + "/.suite/tickfail";
    std::error_code error;
    std::filesystem::create_directories(suite_dir, error);
    NX_CHECK(!error);
    exec::SuiteManifest manifest = manifest_with(root);
    manifest.suite_id = "tickfail";
    manifest.run_id = "run-tickfail";
    manifest.run_dir = root;
    manifest.artifacts_path = root;
    const std::string stderr_path = root + "/stderr.txt";
    const std::string marker_path = root + "/control_opened";

    int report_pipe[2] = {-1, -1};
    NX_CHECK(::pipe(report_pipe) == 0);
    const pid_t child = ::fork();
    NX_CHECK(child >= 0);
    if (child == 0) {
        static_cast<void>(::close(report_pipe[0]));
        const int err_fd = ::open(stderr_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (err_fd >= 0) {
            static_cast<void>(::dup2(err_fd, STDERR_FILENO));
            static_cast<void>(::close(err_fd));
        }
        g_control_marker_path = marker_path;
        exec::set_control_host_factory(&make_marking_control_host);
        detail::run_suite_supervisor(manifest, suite_dir, report_pipe[1], 0U);
        ::_exit(2);
    }
    if (child > 0) {
        static_cast<void>(::close(report_pipe[1]));
        detail::StartReport report{};
        ssize_t received = 0;
        while (received < static_cast<ssize_t>(sizeof(report))) {
            const ssize_t count =
                ::read(report_pipe[0], reinterpret_cast<char*>(&report) + received,
                       sizeof(report) - static_cast<std::size_t>(received));
            if (count <= 0) {
                break;
            }
            received += count;
        }
        static_cast<void>(::close(report_pipe[0]));
        int status = 0;
        NX_CHECK(::waitpid(child, &status, 0) == child);
        NX_CHECK(received == static_cast<ssize_t>(sizeof(report)));
        NX_CHECK(report.pid == 0);
        NX_CHECK(report.error == static_cast<std::int32_t>(core::ErrorCode::SystemError));
        NX_CHECK(WIFEXITED(status));
        NX_CHECK(WEXITSTATUS(status) == 1);
        const std::string err_text = read_text(stderr_path);
        // @scenario exec/execution-time-supervision#Duplicate or failed registration fails startup
        NX_CHECK(contains(err_text, "exec.supervisor.tick_jitter_us"));
        NX_CHECK(contains(err_text, "event=execution_time_meter_unavailable"));
        NX_CHECK(!std::filesystem::exists(marker_path));
    }
    remove_tree(root);
}

// --- 2.2 + 3.1: edge-triggered log while the counter grows ------------------

void test_tick_detection_with_budgeted_suite() {
    const std::string root = unique_dir("tick");
    const std::string cgroup_root = root + "/cg";
    const std::string log_dir = root + "/logs";
    std::error_code error;
    std::filesystem::create_directories(log_dir, error);

    exec::SuiteManifest manifest = manifest_with(cgroup_root);
    manifest.resource_groups.push_back(cpu_group("budgeted", 50000U));
    exec::ResourceGroupConfig plain{};
    plain.name = "plain";
    manifest.resource_groups.push_back(plain);

    // A real suite start prepares the same cgroup shape from cpu_quota_us.
    NX_CHECK(exec::prepare_resource_groups(manifest).has_value());
    const std::string cgroup_path =
        exec::resource_group_cgroup_path(manifest, manifest.resource_groups[0]);
    NX_CHECK(std::filesystem::exists(cgroup_path + "/cpu.max"));

    // The non-budgeted group has a cpu.stat but must never be read or counted.
    write_stat(exec::resource_group_cgroup_path(manifest, manifest.resource_groups[1]), 9U, 9000U);
    // The budgeted cgroup starts at zero; initialization primes the baseline.
    write_stat(cgroup_path, 0U, 0U);

    logging::Settings settings{};
    NX_CHECK(
        exec::init_execution_manager_logging(log_dir, settings, core::LogLevel::Info).has_value());
    NX_CHECK(exec::execution_manager_logging_active());

    detail::ExecutionTimeMonitor monitor{};
    NX_CHECK(monitor.initialize(manifest).has_value());
    NX_CHECK(monitor.group_count() == 1U);
    NX_CHECK(monitor.tracks("budgeted"));
    // @scenario exec/execution-time-supervision#A non-budgeted group is not read
    NX_CHECK(!monitor.tracks("plain"));
    NX_CHECK(monitor.throttled_usec("plain") == 0U);

    const std::string log_path = exec::execution_manager_logging_path();
    const auto flush = [&] {
        NX_CHECK(exec::flush_execution_manager_logging().has_value());
        return read_text(log_path);
    };

    // The baseline was taken during initialization: cumulative zero counters
    // are not a violation and no record exists yet.
    // clang-format off
    // @scenario exec/execution-time-supervision#Initialization primes the baseline without reporting a violation
    // clang-format on
    NX_CHECK(monitor.throttled_usec("budgeted") == 0U);
    NX_CHECK(count_occurrences(flush(), "event=execution_time_budget_violation") == 0);

    // Entering throttling: counter grows and exactly one record appears. This
    // first post-initialization sample diffs against the startup baseline.
    write_stat(cgroup_path, 1U, 500U);
    monitor.sample();
    // @scenario exec/execution-time-supervision#A throttled budgeted group is detected
    // clang-format off
    // @scenario exec/execution-time-supervision#Startup throttling is counted from the initial baseline
    // clang-format on
    NX_CHECK(monitor.throttled_usec("budgeted") == 500U);
    NX_CHECK(monitor.throttled("budgeted"));
    // @scenario exec/execution-time-supervision#Entering throttling logs once
    NX_CHECK(count_occurrences(flush(), "event=execution_time_budget_violation") == 1);

    // Sustained throttling: the counter keeps growing, the log does not.
    write_stat(cgroup_path, 2U, 900U);
    monitor.sample();
    // @scenario exec/execution-time-supervision#Sustained throttling does not flood the log
    NX_CHECK(monitor.throttled_usec("budgeted") == 900U);
    NX_CHECK(count_occurrences(flush(), "event=execution_time_budget_violation") == 1);

    // Recovery clears the edge and stays silent.
    monitor.sample();
    NX_CHECK(monitor.throttled_usec("budgeted") == 900U);
    NX_CHECK(!monitor.throttled("budgeted"));
    NX_CHECK(count_occurrences(flush(), "event=execution_time_budget_violation") == 1);

    // Throttling again produces the second record.
    write_stat(cgroup_path, 3U, 1500U);
    monitor.sample();
    NX_CHECK(monitor.throttled_usec("budgeted") == 1500U);
    const std::string log_text = flush();
    // @scenario exec/execution-time-supervision#Recovery re-arms the edge
    NX_CHECK(count_occurrences(log_text, "event=execution_time_budget_violation") == 2);
    NX_CHECK(contains(log_text, "group=budgeted"));
    NX_CHECK(contains(log_text, "advance_usec=600"));

    exec::shutdown_execution_manager_logging();
    remove_tree(root);
}

// --- 3.1: a real delegated cgroup throttles a budgeted group ---------------

/// @brief Pick a writable cgroup v2 base with the CPU controller available.
///
/// Prefers the caller's systemd user-service subtree (delegated to the user)
/// and falls back to the cgroup root. Returns an empty string when no candidate
/// exposes `cpu` or accepts a child cgroup, which is the normal case in a
/// container without cgroup delegation.
std::string delegated_cgroup_base() {
    const std::string uid = std::to_string(static_cast<long long>(::getuid()));
    const std::vector<std::string> candidates{
        "/sys/fs/cgroup/user.slice/user-" + uid + ".slice/user@" + uid + ".service",
        "/sys/fs/cgroup",
    };
    for (const std::string& candidate : candidates) {
        std::error_code error;
        if (!std::filesystem::is_directory(candidate, error)) {
            continue;
        }
        if (!contains(read_text(candidate + "/cgroup.controllers"), "cpu")) {
            continue;
        }
        write_text(candidate + "/cgroup.subtree_control", "+cpu");
        const std::string probe =
            candidate + "/nexigen-cg-probe-" + std::to_string(static_cast<long long>(::getpid()));
        std::filesystem::create_directory(probe, error);
        if (error) {
            continue;
        }
        std::filesystem::remove(probe, error);
        return candidate;
    }
    return {};
}

/// @brief Whether the opt-in real-cgroup CI run must not skip.
///
/// @return `true` when `NEXIGEN_REQUIRE_REAL_CGROUP` is set.
[[nodiscard]] bool real_cgroup_required() noexcept {
    return std::getenv("NEXIGEN_REQUIRE_REAL_CGROUP") != nullptr;
}

/// @brief Report an unavailable real cgroup, failing the opt-in run.
///
/// @param reason Why the real hierarchy is unavailable.
void report_missing_real_cgroup(const char* reason) {
    if (real_cgroup_required()) {
        std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, reason);
        ++g_checks;
        ++g_failures;
        return;
    }
    std::printf("(%s: skipped)\n", reason);
}

void test_real_cgroup_throttling() {
    const std::string base = delegated_cgroup_base();
    if (base.empty()) {
        report_missing_real_cgroup("no delegated cgroup with cpu controller");
        return;
    }

    const std::string suite_id = "nx" + std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    exec::SuiteManifest manifest = manifest_with(base);
    manifest.suite_id = suite_id;
    manifest.resource_groups.push_back(cpu_group("budgeted", 1000U));
    std::filesystem::create_directories(base + "/nexigen", error);
    // The leaf's cpu.max exists only when every ancestor has the controller
    // enabled; prepare_resource_groups enables each ancestor along the path.
    write_text(base + "/nexigen/cgroup.subtree_control", "+cpu");
    const std::string cgroup_path =
        exec::resource_group_cgroup_path(manifest, manifest.resource_groups[0]);
    const bool prepared = exec::prepare_resource_groups(manifest).has_value() &&
                          std::filesystem::exists(cgroup_path + "/cpu.max", error);
    if (!prepared) {
        report_missing_real_cgroup("cpu controller is not writable");
        static_cast<void>(exec::cleanup_suite_cgroups(manifest));
        std::filesystem::remove(base + "/nexigen", error);
        return;
    }

    const std::string log_dir = unique_dir("real_logs");
    std::filesystem::create_directories(log_dir, error);
    logging::Settings settings{};
    NX_CHECK(
        exec::init_execution_manager_logging(log_dir, settings, core::LogLevel::Info).has_value());

    detail::ExecutionTimeMonitor monitor{};
    NX_CHECK(monitor.initialize(manifest).has_value());
    // Initialization primed the baseline from the fresh cgroup.
    NX_CHECK(monitor.throttled_usec("budgeted") == 0U);

    const pid_t child = ::fork();
    if (child == 0) {
        ::execl("/bin/sh", "sh", "-c", "while :; do :; done", static_cast<char*>(nullptr));
        ::_exit(127);
    }
    NX_CHECK(child > 0);
    if (child > 0) {
        write_text(cgroup_path + "/cgroup.procs", std::to_string(static_cast<long long>(child)));
        ::usleep(300'000U);
        monitor.sample();
        NX_CHECK(monitor.throttled_usec("budgeted") > 0U);
        NX_CHECK(monitor.throttled("budgeted"));
        NX_CHECK(exec::flush_execution_manager_logging().has_value());
        const std::string log_text = read_text(exec::execution_manager_logging_path());
        NX_CHECK(count_occurrences(log_text, "event=execution_time_budget_violation") == 1);
        NX_CHECK(contains(log_text, "group=budgeted"));

        static_cast<void>(::kill(child, SIGKILL));
        int status = 0;
        while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    }

    // Empty the cgroup before removing it from the hierarchy.
    write_text(cgroup_path + "/cgroup.kill", "1");
    exec::shutdown_execution_manager_logging();
    static_cast<void>(exec::cleanup_suite_cgroups(manifest));
    std::filesystem::remove(base + "/nexigen", error);
    remove_tree(log_dir);
}

} // namespace

int main() {
    run_suite("cpu_stat_parse", test_cpu_stat_parsing);
    run_suite("cpu_stat_file", test_cpu_stat_file_and_zero_diff);
    run_suite("throttle_tracker", test_throttle_tracker);
    run_suite("metrics_surface", test_metrics_surface);
    run_suite("tick_jitter", test_tick_jitter_histogram);
    run_suite("tick_wiring", test_supervisor_tick_records_histogram);
    run_suite("supervisor_tick_publish", test_supervisor_tick_publishes_counter);
    run_suite("benchmark_no_duplicate", test_benchmark_harness_does_not_duplicate_metric);
    run_suite("startup_failure", test_startup_failure_names_instrument);
    run_suite("metric_sink", test_metric_sink_publish);
    run_suite("monitor_sink", test_monitor_publishes_on_tick);
    run_suite("no_groups_sink", test_no_budgeted_groups_no_transport);
    run_suite("tick_detection", test_tick_detection_with_budgeted_suite);
    run_suite("real_cgroup", test_real_cgroup_throttling);

    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
