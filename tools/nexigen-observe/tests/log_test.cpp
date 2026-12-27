// nexigen-observe — own-log facade, console ring, log-dir, placement tests.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <string_view>
#include <sys/resource.h>
#include <thread>
#include <vector>

#include <nexigen/observe/live_ring_config.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_console_ring.hpp>
#include <nexigen/observe/observe_log.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/observe/observe_placement.hpp>
#include <nexigen/runtime/worker_thread.hpp>

namespace observe = nexigen::observe;

struct WaitBody {
    nexigen::core::Status on_start() noexcept { return {}; }
    void run(std::stop_token stop) noexcept {
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
};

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

void test_console_ring() {
    // @scenario tools/nexigen-observe#Runtime records reach both file and ring
    // @scenario tools/nexigen-observe#Ring overflow is bounded and explicit
    // @scenario tools/nexigen-observe#Message truncation preserves valid UTF-8
    // @scenario tools/nexigen-observe#Logging paths allocate nothing after startup
    NX_CHECK(observe::ObserveConsoleRing::storage_bytes() == 2097664U);
    NX_CHECK(sizeof(observe::ObserveLogSlot) == 1024U);
    NX_CHECK(sizeof(observe::ObserveConsoleShard) == 262208U);
    observe::ObserveConsoleRing ring{};
    ring.publish(observe::ObserveRole::Main, 100, INT64_MIN, nexigen::core::LogLevel::Info, 10,
                 "main record");
    ring.publish(observe::ObserveRole::Collector, 200, 1000, nexigen::core::LogLevel::Warning, 20,
                 "collector record");
    ring.publish(observe::ObserveRole::Http, 300, INT64_MIN, nexigen::core::LogLevel::Debug, 30,
                 "http record");
    NX_CHECK(ring.latest_seq() == 3U);
    observe::ObserveConsoleBatch all = ring.read_after(0, nexigen::core::LogLevel::Verbose, 10);
    NX_CHECK(all.records.size() == 3U);
    NX_CHECK(all.records[0].message == "main record");
    NX_CHECK(all.records[0].shard == 0U);
    NX_CHECK(all.records[1].shard == 1U);
    NX_CHECK(all.records[1].utc_ns == 1000);
    NX_CHECK(all.records[2].level == nexigen::core::LogLevel::Debug);
    observe::ObserveConsoleBatch filtered =
        ring.read_after(0, nexigen::core::LogLevel::Warning, 10);
    NX_CHECK(filtered.records.size() == 1U);
    NX_CHECK(filtered.records[0].message == "collector record");
    observe::ObserveConsoleBatch after = ring.read_after(2, nexigen::core::LogLevel::Verbose, 10);
    NX_CHECK(after.records.size() == 1U);
    NX_CHECK(after.records[0].seq == 3U);

    std::string long_message(959U, 'a');
    long_message += "\xC3\xA9tail";
    ring.publish(observe::ObserveRole::Main, 400, INT64_MIN, nexigen::core::LogLevel::Info, 40,
                 long_message);
    observe::ObserveConsoleBatch truncated =
        ring.read_after(3, nexigen::core::LogLevel::Verbose, 10);
    NX_CHECK(truncated.records.size() == 1U);
    NX_CHECK(truncated.records[0].message.size() <= observe::kObserveConsoleMessageBytes);
    NX_CHECK(truncated.records[0].message.size() == 959U);
    NX_CHECK(truncated.records[0].message.back() == 'a');

    g_allocations.store(0U, std::memory_order_relaxed);
    g_trap.store(true, std::memory_order_relaxed);
    for (int i = 0; i < 300; ++i) {
        ring.publish(observe::ObserveRole::Main, static_cast<std::uint64_t>(500 + i), INT64_MIN,
                     nexigen::core::LogLevel::Info, 50, "bounded record");
    }
    g_trap.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocations.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(ring.dropped_total() >= 40U);
    observe::ObserveConsoleBatch overflow =
        ring.read_after(0, nexigen::core::LogLevel::Verbose, 1000);
    NX_CHECK(overflow.records.size() >= 256U);
    NX_CHECK(overflow.records.size() <= 258U);
    NX_CHECK(!overflow.gap);
    observe::ObserveConsoleBatch old_cursor =
        ring.read_after(1, nexigen::core::LogLevel::Verbose, 1000);
    NX_CHECK(old_cursor.gap);
    observe::ObserveConsoleBatch newest =
        ring.read_after(ring.latest_seq() - 1, nexigen::core::LogLevel::Verbose, 10);
    NX_CHECK(newest.records.size() == 1U);
    NX_CHECK(newest.records[0].seq == ring.latest_seq());
}

void test_observe_log_file_and_ring() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-log-test";
    std::error_code code;
    fs::remove_all(root, code);
    observe::ObserveLoggingConfig config{};
    config.directory = (root / "logs").string();
    config.file_name = "observe.jsonl";
    config.level = nexigen::core::LogLevel::Info;
    observe::ObserveThreadsConfig threads{};
    observe::ObserveLog log;
    std::string error;
    NX_CHECK(log.initialize(config, threads, "", "", true, error).has_value());
    log.set_time_base(false, 0);
    log.log(observe::ObserveRole::Main, nexigen::core::LogLevel::Info, 11, "info message");
    log.log(observe::ObserveRole::Collector, nexigen::core::LogLevel::Warning, 22,
            "warning message");
    log.log(observe::ObserveRole::Http, nexigen::core::LogLevel::Debug, 33, "debug filtered");
    NX_CHECK(log.latest_seq() == 2U);
    NX_CHECK(log.read_after(0, nexigen::core::LogLevel::Info, 10).records.size() == 2U);
    NX_CHECK(log.read_after(0, nexigen::core::LogLevel::Warning, 10).records.size() == 1U);
    NX_CHECK(log.shutdown().has_value());
    const fs::path file = root / "logs" / "observe.jsonl";
    NX_CHECK(fs::exists(file));
    std::string content;
    {
        std::ifstream input(file);
        std::string line;
        while (std::getline(input, line)) {
            content += line;
            content += "\n";
        }
    }
    NX_CHECK(content.find("info message") != std::string::npos);
    NX_CHECK(content.find("warning message") != std::string::npos);
    NX_CHECK(content.find("debug filtered") == std::string::npos);
    NX_CHECK(content.find("app") != std::string::npos);
    fs::remove_all(root, code);
}

void test_log_directory_safety() {
    // @scenario tools/nexigen-observe#Unsafe log directory fails startup
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-logdir-test";
    std::error_code code;
    fs::remove_all(root, code);
    fs::create_directories(root / "run", code);
    std::string normalized;
    std::string error;
    NX_CHECK(!observe::validate_log_directory("/", "", "", normalized, error).has_value());
    NX_CHECK(
        !observe::validate_log_directory("/proc/observe", "", "", normalized, error).has_value());
    NX_CHECK(!observe::validate_log_directory("/sys/fs/cgroup/observe", "", "", normalized, error)
                  .has_value());
    NX_CHECK(!observe::validate_log_directory((root / "run/logs").string(), (root / "run").string(),
                                              "", normalized, error)
                  .has_value());
    const fs::path link = root / "link";
    fs::create_directory_symlink(root / "run", link, code);
    NX_CHECK(!observe::validate_log_directory((link / "logs").string(), "", "", normalized, error)
                  .has_value());
    NX_CHECK(
        observe::validate_log_directory((root / "safe-logs").string(), "", "", normalized, error)
            .has_value());
    NX_CHECK(observe::create_log_directory(normalized, error).has_value());
    NX_CHECK(fs::is_directory(normalized));
    fs::remove_all(root, code);
}

void test_placement_and_cgroup() {
    // @scenario tools/nexigen-observe#Resource limits lower only within plan and hard limit
    // @scenario tools/nexigen-observe#Inherited cgroup audit is read-only
    // @scenario tools/nexigen-observe#RT requires explicit opt-in and unbounded cpu.max
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-cgroup-test";
    std::error_code code;
    fs::remove_all(root, code);
    fs::create_directories(root / "cg/suite", code);
    write_file(root / "proc/self/cgroup", "0::/suite\n");
    write_file(root / "cg/suite/cpu.max", "200000 100000\n");
    write_file(root / "cg/suite/memory.max", "1048576\n");
    write_file(root / "cg/suite/pids.max", "128\n");
    observe::ObserveConfig config{};
    const std::uint64_t plan = observe::startup_memory_plan_bytes(config);
    NX_CHECK(plan > 40ULL * 1024ULL * 1024ULL);
    NX_CHECK(plan < 42ULL * 1024ULL * 1024ULL);
    NX_CHECK(observe::startup_fd_plan(config) == 320U);
    std::string error;
    observe::ObserveConfig limited = config;
    limited.resources.memory_limit_bytes = 1U;
    NX_CHECK(!observe::apply_resource_limits(limited, error).has_value());
    limited = config;
    limited.resources.max_open_files = 1U;
    NX_CHECK(!observe::apply_resource_limits(limited, error).has_value());
    observe::ObserveConfig unlimited = config;
    unlimited.resources.memory_limit_bytes = 0U;
    unlimited.resources.max_open_files = 0U;
    NX_CHECK(observe::apply_resource_limits(unlimited, error).has_value());
    observe::ObserveConfig audit = config;
    audit.resources.cgroup.expected_path = "/suite";
    audit.resources.cgroup.cpu_quota_us = 200000;
    audit.resources.cgroup.cpu_period_us = 100000;
    audit.resources.cgroup.memory_max_bytes = 1048576;
    audit.resources.cgroup.pids_max = 128;
    NX_CHECK(observe::audit_inherited_cgroup(audit, (root / "proc").string(),
                                             (root / "cg").string(), error)
                 .has_value());
    observe::ObserveConfig mismatch = audit;
    mismatch.resources.cgroup.memory_max_bytes = 2097152;
    NX_CHECK(!observe::audit_inherited_cgroup(mismatch, (root / "proc").string(),
                                              (root / "cg").string(), error)
                  .has_value());
    observe::ObserveConfig rt = config;
    NX_CHECK(rt.threads.collector.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 10)
                 .has_value());
    rt.resources.allow_rt_priority = true;
    NX_CHECK(
        !observe::validate_rt_cgroup(rt, (root / "proc").string(), (root / "cg").string(), error)
             .has_value());
    write_file(root / "cg/suite/cpu.max", "max 100000\n");
    NX_CHECK(
        observe::validate_rt_cgroup(rt, (root / "proc").string(), (root / "cg").string(), error)
            .has_value());
    std::string warning;
    observe::ObserveConfig main_config{};
    NX_CHECK(observe::apply_main_thread_spec(main_config, warning, error).has_value());
    NX_CHECK(warning.empty());
    NX_CHECK(main_config.threads.main.set_name("obs-main").has_value());
    NX_CHECK(main_config.threads.main.name() == "obs-main");
    NX_CHECK(observe::apply_main_thread_spec(main_config, warning, error).has_value());
    if (std::thread::hardware_concurrency() < 1024U) {
        nexigen::runtime::CpuSet bad_cpus{};
        NX_CHECK(bad_cpus.add(1023).has_value());
        observe::ObserveConfig bad_cpu{};
        bad_cpu.threads.main.set_cpus(bad_cpus);
        bad_cpu.threads.main.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
        NX_CHECK(observe::apply_main_thread_spec(bad_cpu, warning, error).has_value());
        NX_CHECK(!warning.empty());
        bad_cpu.threads.main.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        NX_CHECK(!observe::apply_main_thread_spec(bad_cpu, warning, error).has_value());
        NX_CHECK(!error.empty());
    }
    // Valid lowering actually changes the inherited soft limit; above hard limit fails.
    rlimit original{};
    NX_CHECK(::getrlimit(RLIMIT_NOFILE, &original) == 0);
    if (original.rlim_cur == RLIM_INFINITY || original.rlim_cur > 320U) {
        observe::ObserveConfig lowering = config;
        lowering.resources.max_open_files = 320U;
        NX_CHECK(observe::apply_resource_limits(lowering, error).has_value());
        rlimit changed{};
        NX_CHECK(::getrlimit(RLIMIT_NOFILE, &changed) == 0);
        NX_CHECK(changed.rlim_cur == 320U);
        NX_CHECK(::setrlimit(RLIMIT_NOFILE, &original) == 0);
    }
    observe::ObserveConfig invalid_bounds = config;
    invalid_bounds.resources.max_open_files = 65537U;
    NX_CHECK(!invalid_bounds.resources.validate().has_value());
    invalid_bounds = config;
    invalid_bounds.resources.memory_limit_bytes = (1ULL << 40) + 1U;
    NX_CHECK(!invalid_bounds.resources.validate().has_value());
    fs::remove_all(root, code);
}

void test_observe_log_rotation_and_retention() {
    // @scenario tools/nexigen-observe#Default file log rotates and retains oldest-first
    // @scenario tools/nexigen-observe#Own log rotation is independent of time base
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-rotation-test";
    std::error_code code;
    fs::remove_all(root, code);
    observe::ObserveLoggingConfig config{};
    config.directory = (root / "logs").string();
    config.file_name = "observe.jsonl";
    config.level = nexigen::core::LogLevel::Info;
    config.max_file_size_bytes = 1024ULL * 1024ULL;
    config.max_files = 2U;
    config.max_total_bytes = 0ULL;
    observe::ObserveThreadsConfig threads{};
    observe::ObserveLog log;
    std::string error;
    NX_CHECK(log.initialize(config, threads, "", "", true, error).has_value());
    log.set_time_base(false, 0);
    for (int i = 0; i < 4000; ++i) {
        const std::string prefix = "record-" + std::to_string(i) + "-";
        const std::string message = prefix + std::string(900U - prefix.size(), 'x');
        log.log(observe::ObserveRole::Main, nexigen::core::LogLevel::Info, 100, message);
        if ((i % 30) == 0) {
            NX_CHECK(log.flush().has_value());
        }
    }
    NX_CHECK(log.shutdown().has_value());
    const fs::path dir = root / "logs";
    int matching = 0;
    bool rotated = false;
    std::string retained;
    for (const auto& entry : fs::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("observe", 0U) == 0U && name.size() > 8U &&
            name.substr(name.size() - 6U) == ".jsonl") {
            ++matching;
            if (name != "observe.jsonl") rotated = true;
            std::ifstream input(entry.path());
            retained += std::string((std::istreambuf_iterator<char>(input)),
                                    std::istreambuf_iterator<char>());
        }
    }
    NX_CHECK(matching >= 1 && matching <= 2);
    NX_CHECK(rotated);
    NX_CHECK(retained.find("record-3999-") != std::string::npos);
    NX_CHECK(retained.find("record-0-") == std::string::npos);
    NX_CHECK(retained.find("\"timestamp\":null") != std::string::npos);
    NX_CHECK(retained.find("\"mono_ns\":") != std::string::npos);
    fs::remove_all(root, code);
}

void test_per_role_placement() {
    // @scenario tools/nexigen-observe#Per-role thread specs are applied
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-role-placement-test";
    std::error_code code;
    fs::remove_all(root, code);
    fs::create_directories(root / "logs", code);
    nexigen::runtime::ThreadSpec collector{};
    NX_CHECK(collector.set_name("obs-coll").has_value());
    nexigen::runtime::WorkerThread<WaitBody> collector_worker;
    NX_CHECK(collector_worker.start(collector, WaitBody{}).has_value());
    for (int i = 0; i < 100; ++i) {
        if (collector_worker.ready()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK((collector_worker.report().requested() &
              nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
    NX_CHECK((collector_worker.report().applied() &
              nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
    NX_CHECK(collector_worker.report().complete());
    collector_worker.stop();

    nexigen::runtime::ThreadSpec http_spec{};
    NX_CHECK(http_spec.set_name("obs-http").has_value());
    nexigen::runtime::WorkerThread<WaitBody> http_worker;
    NX_CHECK(http_worker.start(http_spec, WaitBody{}).has_value());
    for (int i = 0; i < 100; ++i) {
        if (http_worker.ready()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK((http_worker.report().applied() & nexigen::runtime::ThreadApplyReport::name_mask) !=
             0U);
    NX_CHECK(http_worker.report().complete());
    http_worker.stop();

    const nexigen::logging::LoggerPolicyConfig logger_policy =
        nexigen::logging::LoggerPolicyConfig{}.with_initial_level(nexigen::core::LogLevel::Info);
    const nexigen::logging::FileLogPolicy logger_file_policy =
        nexigen::logging::FileLogPolicy{}.with_max_file_size_bytes(1024ULL * 1024ULL);
    nexigen::runtime::ThreadSpec logger_thread{};
    NX_CHECK(logger_thread.set_name("obs-file").has_value());
    nexigen::logging::ValidatedFileLoggerConfig::Builder logger_config;
    logger_config.set_app_name("observe")
        .set_base_dir((root / "logs").string())
        .set_file_name("observe.jsonl")
        .set_policy(logger_policy)
        .set_file(logger_file_policy)
        .set_worker_thread(logger_thread);
    const auto validated_logger_config = logger_config.build();
    NX_CHECK(validated_logger_config.has_value());
    nexigen::logging::FileLogger<> logger;
    NX_CHECK(validated_logger_config && logger.initialize(*validated_logger_config).has_value());
    for (int i = 0; i < 100; ++i) {
        if (logger.writer_started()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
    NX_CHECK((logger.writer_thread_report().requested() &
              nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
    NX_CHECK((logger.writer_thread_report().applied() &
              nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
    NX_CHECK(logger.writer_thread_report().complete());
    NX_CHECK(logger.quiesce().has_value());

    if (std::thread::hardware_concurrency() < 1024U) {
        nexigen::runtime::CpuSet bad_cpus{};
        NX_CHECK(bad_cpus.add(1023).has_value());
        nexigen::runtime::ThreadSpec bad_collector{};
        bad_collector.set_cpus(bad_cpus);
        bad_collector.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        nexigen::runtime::WorkerThread<WaitBody> bad_worker;
        NX_CHECK(!bad_worker.start(bad_collector, WaitBody{}).has_value());

        nexigen::runtime::ThreadSpec bad_logger_thread = logger_thread;
        bad_logger_thread.set_cpus(bad_cpus);
        bad_logger_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        nexigen::logging::ValidatedFileLoggerConfig::Builder bad_logger_config;
        bad_logger_config.set_app_name("observe")
            .set_base_dir((root / "logs").string())
            .set_file_name("observe.jsonl")
            .set_policy(logger_policy)
            .set_file(logger_file_policy)
            .set_worker_thread(bad_logger_thread);
        const auto bad_validated = bad_logger_config.build();
        NX_CHECK(bad_validated.has_value());
        nexigen::logging::FileLogger<> bad_logger;
        NX_CHECK(!bad_validated || !bad_logger.initialize(*bad_validated).has_value());
    }
    fs::remove_all(root, code);
}

void test_log_and_placement_edges() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-log-edge-test";
    std::error_code code;
    fs::remove_all(root, code);
    fs::create_directories(root / "proc/self", code);

    std::string error;
    std::string normalized;
    // Relative directory resolution and invalid inputs.
    NX_CHECK(observe::validate_log_directory("relative-observe-logs", "", "", normalized, error)
                 .has_value());
    NX_CHECK(normalized.find("relative-observe-logs") != std::string::npos);
    NX_CHECK(!observe::validate_log_directory("", "", "", normalized, error).has_value());
    NX_CHECK(!observe::validate_log_directory(std::string("a\0b", 3), "", "", normalized, error)
                  .has_value());
    NX_CHECK(
        !observe::validate_log_directory("/" + std::string(600, 'x'), "", "", normalized, error)
             .has_value());
    const fs::path existing_file = root / "not_a_dir";
    write_file(existing_file, "x");
    NX_CHECK(observe::create_log_directory(existing_file.string(), error).error() ==
             nexigen::core::ErrorCode::InvalidArgument);
    NX_CHECK(observe::create_log_directory("/proc/nexigen-observe-no-create", error).error() ==
             nexigen::core::ErrorCode::SystemError);
    NX_CHECK(observe::create_log_directory((root / "newdir").string(), error).has_value());

    // Logging facade: invalid config, disabled file, time-base UTC and inactive calls.
    observe::ObserveLog log{};
    NX_CHECK(!log.flush().has_value() == false);
    NX_CHECK(log.shutdown().has_value());
    observe::ObserveLoggingConfig bad_config{};
    bad_config.directory.clear();
    observe::ObserveThreadsConfig threads{};
    NX_CHECK(!log.initialize(bad_config, threads, "", "", false, error).has_value());
    observe::ObserveLoggingConfig config{};
    config.directory = (root / "logs").string();
    NX_CHECK(log.initialize(config, threads, "", "", false, error).has_value());
    log.set_time_base(true, 1000);
    log.log(observe::ObserveRole::Main, nexigen::core::LogLevel::Info, 1, "utc");
    const observe::ObserveConsoleBatch batch =
        log.read_after(0, nexigen::core::LogLevel::Verbose, 10);
    NX_CHECK(batch.records.size() == 1U);
    NX_CHECK(batch.records[0].utc_ns != INT64_MIN);
    NX_CHECK(log.latest_seq() == 1U);
    NX_CHECK(!log.flush().has_value() == false);
    NX_CHECK(log.shutdown().has_value());

    // File logger initialization failure path.
    observe::ObserveLoggingConfig bad_file = config;
    bad_file.file_name = std::string(200, 'f');
    observe::ObserveLog failing{};
    NX_CHECK(!failing.initialize(bad_file, threads, "", "", true, error).has_value());
    observe::ObserveThreadsConfig bad_threads{};
    bad_threads.file_logger.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
    NX_CHECK(!failing.initialize(config, bad_threads, "", "", true, error).has_value());
    NX_CHECK(error == "file logger initialization failed");

    // Redaction replaces every occurrence.
    NX_CHECK(observe::redact_secret("aXbXc", "X") == "a<redacted>b<redacted>c");
    NX_CHECK(observe::redact_secret("abc", "") == "abc");

    // Console ring recent helper.
    observe::ObserveConsoleRing ring{};
    ring.publish(observe::ObserveRole::Main, 1, INT64_MIN, nexigen::core::LogLevel::Info, 1, "one");
    ring.publish(observe::ObserveRole::Http, 2, INT64_MIN, nexigen::core::LogLevel::Info, 2, "two");
    NX_CHECK(ring.recent(1U).size() == 1U);

    // Placement cgroup/limit audit errors.
    const std::string proc = (root / "proc").string();
    const std::string cg = (root / "cg").string();
    std::uint64_t quota = 0U;
    std::uint64_t period = 0U;
    NX_CHECK(!observe::read_cpu_max(proc, cg, quota, period, error));
    write_file(root / "proc/self/cgroup", "1::/legacy\n");
    NX_CHECK(!observe::read_cpu_max(proc, cg, quota, period, error));
    write_file(root / "proc/self/cgroup", "0::/suite\n");
    NX_CHECK(!observe::read_cpu_max(proc, cg, quota, period, error));
    write_file(root / "cg/suite/cpu.max", "garbage\n");
    NX_CHECK(!observe::read_cpu_max(proc, cg, quota, period, error));
    write_file(root / "cg/suite/cpu.max", "max max\n");
    NX_CHECK(!observe::read_cpu_max(proc, cg, quota, period, error));
    write_file(root / "cg/suite/cpu.max", "max 100000\n");
    NX_CHECK(observe::read_cpu_max(proc, cg, quota, period, error));
    NX_CHECK(quota == 0U && period == 100000U);

    observe::ObserveConfig cfg{};
    NX_CHECK(!observe::audit_inherited_cgroup(cfg, proc, cg, error).has_value() == false);
    NX_CHECK(
        cfg.threads.main.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 10).has_value());
    cfg.resources.allow_rt_priority = false;
    NX_CHECK(!observe::validate_rt_cgroup(cfg, proc, cg, error).has_value());
    cfg.resources.allow_rt_priority = true;
    NX_CHECK(observe::validate_rt_cgroup(cfg, proc, cg, error).has_value());
    write_file(root / "cg/suite/cpu.max", "100000 100000\n");
    NX_CHECK(!observe::validate_rt_cgroup(cfg, proc, cg, error).has_value());
    cfg.resources.cgroup.expected_path = "/other";
    write_file(root / "cg/suite/cpu.max", "max 100000\n");
    NX_CHECK(!observe::audit_inherited_cgroup(cfg, proc, cg, error).has_value());
    cfg.resources.cgroup.expected_path.clear();
    cfg.resources.cgroup.memory_max_bytes = 123U;
    write_file(root / "cg/suite/memory.max", "999\n");
    NX_CHECK(!observe::audit_inherited_cgroup(cfg, proc, cg, error).has_value());
    write_file(root / "cg/suite/memory.max", "123\n");
    cfg.resources.cgroup.pids_max = 50U;
    write_file(root / "cg/suite/pids.max", "50\n");
    NX_CHECK(observe::audit_inherited_cgroup(cfg, proc, cg, error).has_value());
    cfg.resources.cgroup.cpu_quota_us = 100U;
    cfg.resources.cgroup.cpu_period_us = 100U;
    write_file(root / "cg/suite/cpu.max", "100 100\n");
    NX_CHECK(observe::audit_inherited_cgroup(cfg, proc, cg, error).has_value());
    cfg.resources.cgroup.cpu_quota_us = 100U;
    cfg.resources.cgroup.cpu_period_us = 100U;
    write_file(root / "cg/suite/cpu.max", "garbage\n");
    NX_CHECK(!observe::audit_inherited_cgroup(cfg, proc, cg, error).has_value());

    fs::remove_all(root, code);
}

} // namespace

int main() {
    test_console_ring();
    test_observe_log_file_and_ring();
    test_log_directory_safety();
    test_placement_and_cgroup();
    test_observe_log_rotation_and_retention();
    test_per_role_placement();
    test_log_and_placement_edges();
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_log_tests: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("observe_log_tests: %d checks passed\n", g_checks);
    return 0;
}
