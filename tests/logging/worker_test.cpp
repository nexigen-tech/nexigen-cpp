// Split from logging_test.cpp: nexigen::logging worker thread settings and idle tuning.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <nexigen/core/fault_injection.hpp>

namespace {

/// Wait until a logger's worker published readiness.
template <class Logger> void wait_writer_started(Logger& logger) {
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
}

void test_logger_required_thread_failure() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    char base[512];
    std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-required-%d", ::getpid());
    reset_path(base); // a recycled PID must not seed this run with stale files

    // Background placement is affinity-only and best-effort: a rejected
    // affinity call leaves the writer running and records the partial apply.
    const auto fail_affinity = [](nexigen::core::fault_injection::FaultPoint point) noexcept {
        return point == nexigen::core::fault_injection::FaultPoint::Thread_set_affinity;
    };

    static FileLogger<128, 128> file_logger{};
    FileLogDraft cfg{};
    cfg.base_dir = base;
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    nexigen::core::fault_injection::set_fault_hook(fail_affinity);
    NX_CHECK(file_logger.initialize(cfg).has_value());
    // The worker applies its thread attributes asynchronously; keep the hook
    // installed until it has published readiness so coverage/slow builds do not
    // clear it before the affinity call.
    for (int i = 0; i < 5000 && !file_logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    nexigen::core::fault_injection::set_fault_hook(nullptr);
    NX_CHECK(file_logger.writer_started());
    NX_CHECK(file_logger.writer_start_code() == ErrorCode::SystemError);
    NX_CHECK(file_logger.writer_thread_report().failed() ==
             nexigen::runtime::ThreadApplyReport::affinity_mask);
    file_logger.info("after best-effort affinity failure");
    NX_CHECK(file_logger.flush().has_value());

    static ConsoleLogger<32, 128> console_logger{};
    ConsoleLogDraft console_cfg{};
    console_cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    nexigen::core::fault_injection::set_fault_hook(fail_affinity);
    NX_CHECK(console_logger.initialize(console_cfg).has_value());
    for (int i = 0; i < 5000 && !console_logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    nexigen::core::fault_injection::set_fault_hook(nullptr);
    NX_CHECK(console_logger.writer_started());
    NX_CHECK(console_logger.writer_start_code() == ErrorCode::SystemError);
    NX_CHECK(console_logger.flush().has_value());
#else
    std::printf("logger_required_thread_failure: fault injection disabled; skipped\n");
#endif
}

void test_worker_idle_tuning() {
    char base[512];
    std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-idle-%d", ::getpid());
    reset_path(base); // a recycled PID must not seed this run with stale files

    // Default (1 ms ceiling + coalescing slack): well below the former
    // 200 us poll (~2000 wake-ups per 500 ms).
    {
        static FileLogger<128, 128> logger{};
        FileLogDraft cfg{};
        cfg.base_dir = base;
        cfg.file.rotation.kind = RotationSchedule::None;
        const long wakeups = idle_wakeups(logger, cfg, 500);
        std::printf("worker_idle_tuning: default poll -> %ld wake-ups / 500 ms\n", wakeups);
        // @scenario logging/file-logger#Idle writer wake-ups are bounded by the ceiling
        NX_CHECK(wakeups >= 0 && wakeups < 1200);
    }

    // Console logger idle tuning uses the same ceiling.
    {
        static ConsoleLogger<32, 128> logger{};
        ConsoleLogDraft cfg{};
        const long wakeups = idle_wakeups(logger, cfg, 500);
        std::printf("worker_idle_tuning: console default poll -> %ld wake-ups / 500 ms\n", wakeups);
        // @scenario logging/console-logger#Idle console writer wake-ups are bounded by the ceiling
        NX_CHECK(wakeups >= 0 && wakeups < 1200);
    }

    // Raised ceiling: ~30 wake-ups/s expected; flush() still completes and
    // the record is durable (flush is answered at the next wake-up).
    {
        static FileLogger<128, 128> logger{};
        FileLogDraft cfg{};
        cfg.base_dir = base;
        cfg.file_name = "tuned.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.policy.worker_poll_interval_us = 20'000U;
        const long wakeups = idle_wakeups(logger, cfg, 500);
        std::printf("worker_idle_tuning: 20 ms poll -> %ld wake-ups / 500 ms\n", wakeups);
        // @scenario logging/file-logger#A raised ceiling reduces wake-ups further
        NX_CHECK(wakeups >= 0 && wakeups < 120);

        logger.info("tuned record {}", 7);
        const auto t0 = std::chrono::steady_clock::now();
        NX_CHECK(logger.flush().has_value());
        const auto waited = std::chrono::steady_clock::now() - t0;
        NX_CHECK(waited < std::chrono::seconds(2));
        NX_CHECK(logger.dropped().total() == 0ULL);
    }

    // Out-of-range ceilings are clamped, never rejected or hung.
    {
        static FileLogger<128, 128> logger{};
        FileLogDraft cfg{};
        cfg.base_dir = base;
        cfg.file_name = "clamped.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.policy.worker_poll_interval_us = 0U;
        NX_CHECK(logger.initialize(cfg).has_value());
        logger.info("clamped record");
        NX_CHECK(logger.flush().has_value());
    }
}

/// NEXIGEN_LOG_CPU_AFFINITY is ignored: the library FileLogger starts unpinned.
void test_file_writer_ignores_legacy_affinity_env() {
    EnvGuard affinity_env{"NEXIGEN_LOG_CPU_AFFINITY"};
    affinity_env.set("0,2");
    const std::string base = fresh_path("file-legacy-affinity");
    const std::string path = unique_path("legacy_affinity_settings");
    write_text(path,
               std::string{"{\"sinks\":{\"file\":{\"log_root_directory\":\""} + base + "\"}}}");
    Settings merged{};
    NX_CHECK(load_logging_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics().empty());
    FileLogDraft cfg{};
    NX_CHECK(apply_to(merged, cfg).has_value());
    cfg.file_name = "legacy.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    // @scenario logging/logging-settings#Affinity override accepts a core list
    NX_CHECK(cfg.worker_thread.cpus().empty());

    static FileLogger<2, 128> logger{};
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    // @scenario logging/file-logger#Legacy affinity is ignored by the file writer
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    NX_CHECK(logger.writer_thread_report().requested() == 0U);
    NX_CHECK(logger.writer_thread_report().applied() == 0U);
    NX_CHECK(logger.writer_thread_report().failed() == 0U);
    logger.info("legacy affinity ignored");
    NX_CHECK(logger.flush().has_value());
    char out[560];
    std::snprintf(out, sizeof out, "%s/legacy.jsonl", base.c_str());
    NX_CHECK(file_line_count(out) == 1U);
    NX_CHECK(logger.quiesce().has_value());
    static_cast<void>(std::remove(path.c_str()));
    reset_path(base);
}

/// A legacy worker_thread settings object pins nothing in the file writer.
void test_worker_thread_object_pins_nothing() {
    const std::string base = fresh_path("file-worker-settings");
    const std::string path = unique_path("worker_thread_object_settings");
    write_text(path, std::string{"{\"sinks\":{\"file\":{\"log_root_directory\":\""} + base +
                         "\"}},\"worker_thread\":{\"name\":\"file-worker\","
                         "\"policy\":\"rr\",\"priority\":40,\"cpus\":[64,65]}}");
    Settings merged{};
    NX_CHECK(load_logging_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics().empty());
    FileLogDraft cfg{};
    NX_CHECK(apply_to(merged, cfg).has_value());
    NX_CHECK(!cfg.worker_thread.has_requests());
    cfg.file_name = "settings.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;

    static FileLogger<4, 128> logger{};
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    // @scenario logging/file-logger#Worker thread settings object is ignored
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    NX_CHECK(logger.writer_thread_report().requested() == 0U);
    NX_CHECK(logger.writer_thread_report().applied() == 0U);
    NX_CHECK(logger.writer_thread_report().failed() == 0U);
    logger.info("worker_thread ignored");
    NX_CHECK(logger.flush().has_value());
    char out[560];
    std::snprintf(out, sizeof out, "%s/settings.jsonl", base.c_str());
    NX_CHECK(file_line_count(out) == 1U);
    NX_CHECK(logger.quiesce().has_value());
    static_cast<void>(std::remove(path.c_str()));
    reset_path(base);
}

/// A rejected affinity stays visible in the startup report while the writer
/// keeps draining with inherited placement.
void test_file_logger_best_effort_affinity_failure() {
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof allowed, &allowed) == 0);
    int rejected_cpu = -1;
    for (int cpu = 0;
         cpu < CPU_SETSIZE && cpu <= static_cast<int>(nexigen::runtime::CpuSet::max_cpu_id);
         ++cpu) {
        if (!CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            rejected_cpu = cpu;
            break;
        }
    }
    NX_CHECK(rejected_cpu >= 0);
    if (rejected_cpu < 0) {
        return;
    }

    const std::string base = fresh_path("file-affinity-failure");
    static FileLogger<8, 128> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "affinity-failure";
    cfg.base_dir = base;
    cfg.file_name = "failure.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    nexigen::runtime::CpuSet rejected_cpus{};
    NX_CHECK(rejected_cpus.add(rejected_cpu).has_value());
    cfg.worker_thread.set_cpus(rejected_cpus);
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    // @scenario logging/file-logger#Affinity outcome is reported
    NX_CHECK(logger.writer_start_code() == ErrorCode::SystemError);
    const nexigen::runtime::ThreadApplyReport& report = logger.writer_thread_report();
    NX_CHECK((report.requested() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((report.failed() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((report.applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) == 0U);
    NX_CHECK(report.first_error() == ErrorCode::SystemError);
    logger.info("after best-effort affinity failure");
    // @scenario logging/file-logger#Best-effort failure remains non-fatal and visible
    NX_CHECK(logger.flush().has_value());
    char path[560];
    std::snprintf(path, sizeof path, "%s/failure.jsonl", base.c_str());
    NX_CHECK(file_line_count(path) == 1U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

void test_logging_worker_thread_settings() {
    const std::string path = unique_path("worker_thread_settings");
    EnvGuard affinity_env{"NEXIGEN_LOG_CPU_AFFINITY"};
    affinity_env.clear();

    // Background placement is not a logging settings field: every legacy
    // placement input is ignored, and configs start with an empty pool.
    write_text(path, R"({"flush_cpu_affinity":[1,3],)"
                     R"("core_mask":5,)"
                     R"("worker_thread":{"name":"file-worker","policy":"rr",)"
                     R"("priority":40,"mode":"required","cpus":[64,65]},)"
                     R"("sinks":{"file":{"log_root_directory":"./logs"}}})");
    Settings merged{};
    NX_CHECK(load_logging_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics().empty());
    FileLogDraft file_cfg{};
    ConsoleLogDraft console_cfg{};
    NX_CHECK(apply_to(merged, file_cfg).has_value());
    NX_CHECK(apply_to(merged, console_cfg).has_value());
    NX_CHECK(!file_cfg.worker_thread.has_requests());
    NX_CHECK(!console_cfg.worker_thread.has_requests());

    // The legacy environment override is ignored too.
    affinity_env.set("2,70");
    NX_CHECK(load_logging_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics().empty());
    NX_CHECK(apply_to(merged, file_cfg).has_value());
    NX_CHECK(!file_cfg.worker_thread.has_requests());
    affinity_env.clear();

    // An explicit application pool reaches the config through the app layer.
    file_cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b11ULL));
    NX_CHECK(file_cfg.worker_thread.cpus().count() == 2U);

    static_cast<void>(std::remove(path.c_str()));
}

} // namespace

void suite_logger_required_thread_failure() {
    run_suite("logger_required_thread_failure", test_logger_required_thread_failure);
}

void suite_worker_idle_tuning() {
    run_suite("worker_idle_tuning", test_worker_idle_tuning);
}

void suite_logging_worker_thread_settings() {
    run_suite("logging_worker_thread_settings", test_logging_worker_thread_settings);
    run_suite("file_legacy_affinity_ignored", test_file_writer_ignores_legacy_affinity_env);
    run_suite("worker_thread_object_ignored", test_worker_thread_object_pins_nothing);
    run_suite("affinity_failure_best_effort", test_file_logger_best_effort_affinity_failure);
}
