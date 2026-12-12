// Split from logging_test.cpp: nexigen::logging worker thread settings and idle tuning.

#include "logging_test_support.hpp"

#include <nexigen/core/fault_injection.hpp>

namespace {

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
    FileLoggerConfig cfg{};
    cfg.base_dir = base;
    cfg.rotation.kind = RotationSchedule::None;
    cfg.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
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
    ConsoleLoggerConfig console_cfg{};
    console_cfg.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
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
        FileLoggerConfig cfg{};
        cfg.base_dir = base;
        cfg.rotation.kind = RotationSchedule::None;
        const long wakeups = idle_wakeups(logger, cfg, 500);
        std::printf("worker_idle_tuning: default poll -> %ld wake-ups / 500 ms\n", wakeups);
        NX_CHECK(wakeups >= 0 && wakeups < 1200);
    }

    // Raised ceiling: ~30 wake-ups/s expected; flush() still completes and
    // the record is durable (flush is answered at the next wake-up).
    {
        static FileLogger<128, 128> logger{};
        FileLoggerConfig cfg{};
        cfg.base_dir = base;
        cfg.file_name = "tuned.jsonl";
        cfg.rotation.kind = RotationSchedule::None;
        cfg.worker_poll_interval_us = 20'000U;
        const long wakeups = idle_wakeups(logger, cfg, 500);
        std::printf("worker_idle_tuning: 20 ms poll -> %ld wake-ups / 500 ms\n", wakeups);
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
        FileLoggerConfig cfg{};
        cfg.base_dir = base;
        cfg.file_name = "clamped.jsonl";
        cfg.rotation.kind = RotationSchedule::None;
        cfg.worker_poll_interval_us = 0U;
        NX_CHECK(logger.initialize(cfg).has_value());
        logger.info("clamped record");
        NX_CHECK(logger.flush().has_value());
    }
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
                     R"("priority":40,"mode":"required","cpus":[64,65]}})");
    Settings merged{};
    NX_CHECK(load_logging_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics.empty());
    FileLoggerConfig file_cfg{};
    ConsoleLoggerConfig console_cfg{};
    NX_CHECK(apply_to(merged, file_cfg).has_value());
    NX_CHECK(apply_to(merged, console_cfg).has_value());
    NX_CHECK(file_cfg.background_cpus.empty());
    NX_CHECK(console_cfg.background_cpus.empty());

    // The legacy environment override is ignored too.
    affinity_env.set("2,70");
    NX_CHECK(load_logging_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics.empty());
    NX_CHECK(apply_to(merged, file_cfg).has_value());
    NX_CHECK(file_cfg.background_cpus.empty());
    affinity_env.clear();

    // An explicit application pool reaches the config through the app layer.
    file_cfg.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    NX_CHECK(file_cfg.background_cpus.count() == 2U);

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
}
