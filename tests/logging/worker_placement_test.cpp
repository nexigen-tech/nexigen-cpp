// nexigen::logging — optional worker ThreadSpec placement and config JSON for
// FileLogger/ConsoleLogger (change logging-file-retention-placement; spec
// logging/file-logger, logging/console-logger, logging/config-json).

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

using nexigen::runtime::CpuSet;

[[nodiscard]] bool path_exists(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
}
using nexigen::runtime::SchedulingPolicy;
using nexigen::runtime::ThreadApplyMode;
using nexigen::runtime::ThreadApplyReport;

template <class Logger> void wait_writer_started(Logger& logger) {
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger.writer_started());
}

[[nodiscard]] std::vector<int> allowed_cpus() {
    std::vector<int> cpus;
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    if (::sched_getaffinity(0, sizeof allowed, &allowed) != 0) {
        return cpus;
    }
    for (int cpu = 0; cpu <= static_cast<int>(CpuSet::max_cpu_id); ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            cpus.push_back(cpu);
        }
    }
    std::stable_partition(cpus.begin(), cpus.end(), [](int cpu) { return cpu < 64; });
    return cpus;
}

[[nodiscard]] CpuSet cpu_set(const std::vector<int>& cpus, std::size_t index) {
    CpuSet set{};
    NX_CHECK(cpus.size() > index);
    if (cpus.size() > index) {
        NX_CHECK(set.add(cpus[index]).has_value());
    }
    return set;
}

[[nodiscard]] std::uint64_t mask_of(int cpu) {
    return cpu >= 0 && cpu < 64 ? (1ULL << static_cast<unsigned>(cpu)) : 0ULL;
}

int silence_stdout() {
    const int saved = ::dup(STDOUT_FILENO);
    const int devnull = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
    NX_CHECK(saved >= 0 && devnull >= 0);
    if (saved >= 0 && devnull >= 0) {
        NX_CHECK(::dup2(devnull, STDOUT_FILENO) == STDOUT_FILENO);
    }
    if (devnull >= 0) {
        ::close(devnull);
    }
    return saved;
}

void restore_stdout(int saved) {
    if (saved >= 0) {
        NX_CHECK(::dup2(saved, STDOUT_FILENO) == STDOUT_FILENO);
        ::close(saved);
    }
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
bool fail_thread_name(nexigen::core::fault_injection::FaultPoint point) noexcept {
    return point == nexigen::core::fault_injection::FaultPoint::Thread_set_name;
}
#endif

void test_file_worker_spec_attributes() {
    const std::vector<int> cpus = allowed_cpus();
    NX_CHECK(!cpus.empty());
    if (cpus.empty()) {
        return;
    }
    const std::string base = fresh_path("placement-file-attrs");
    static FileLogger<16, 128, 1> logger{};
    FileLogDraft cfg{};
    cfg.app_name = "place";
    cfg.base_dir = base;
    cfg.file_name = "worker.jsonl";
    cfg.file.rotation.kind = RotationSchedule::None;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(cfg.worker_thread.set_name("file-spec").has_value());
    cfg.worker_thread.set_cpus(cpu_set(cpus, 0U));
    NX_CHECK(cfg.worker_thread.set_scheduler(SchedulingPolicy::Other, 0).has_value());
    cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);

    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    // @scenario logging/file-logger#Worker spec applies requested attributes
    NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    const ThreadApplyReport& report = logger.writer_thread_report();
    const std::uint32_t all = ThreadApplyReport::name_mask | ThreadApplyReport::affinity_mask |
                              ThreadApplyReport::scheduler_mask;
    NX_CHECK(report.requested() == all);
    NX_CHECK((report.applied() & ThreadApplyReport::name_mask) != 0U);
    NX_CHECK((report.applied() & ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((report.applied() & ThreadApplyReport::scheduler_mask) != 0U);
    NX_CHECK(report.failed() == 0U);
    if (cpus[0] < 64) {
        NX_CHECK(logger.writer_mask() == mask_of(cpus[0]));
    }
    logger.info("worker spec record");
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(file_line_count((base + "/worker.jsonl").c_str()) == 1U);
    NX_CHECK(logger.quiesce().has_value());
    reset_path(base);
}

void test_console_worker_spec_attributes() {
    const std::vector<int> cpus = allowed_cpus();
    NX_CHECK(!cpus.empty());
    if (cpus.empty()) {
        return;
    }
    const int saved_stdout = silence_stdout();
    static ConsoleLogger<32, 128> logger{};
    ConsoleLogDraft cfg{};
    cfg.policy.initial_level = LogLevel::Info;
    NX_CHECK(cfg.worker_thread.set_name("console-spec").has_value());
    cfg.worker_thread.set_cpus(cpu_set(cpus, 0U));
    NX_CHECK(cfg.worker_thread.set_scheduler(SchedulingPolicy::FIFO, 1).has_value());
    cfg.worker_thread.set_apply_mode(ThreadApplyMode::BestEffort);
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    // @scenario logging/console-logger#Console writer applies valid attributes
    const ThreadApplyReport& report = logger.writer_thread_report();
    NX_CHECK((report.requested() & ThreadApplyReport::name_mask) != 0U);
    NX_CHECK((report.requested() & ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((report.requested() & ThreadApplyReport::scheduler_mask) != 0U);
    NX_CHECK((report.applied() & ThreadApplyReport::name_mask) != 0U);
    NX_CHECK((report.applied() & ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((report.failed() & ~ThreadApplyReport::scheduler_mask) == 0U);
    if ((report.failed() & ThreadApplyReport::scheduler_mask) != 0U) {
        NX_CHECK(logger.writer_start_code() == ErrorCode::SystemError);
        NX_CHECK(report.first_error() == ErrorCode::SystemError);
    } else {
        NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
    }
    if (cpus[0] < 64) {
        NX_CHECK(logger.writer_mask() == mask_of(cpus[0]));
    }
    logger.info("console spec record");
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(logger.quiesce().has_value());
    restore_stdout(saved_stdout);
}

// @scenario logging/config-api#Legacy JSON placement keys are accepted

void test_worker_spec_fallback_and_override() {
    const std::vector<int> cpus = allowed_cpus();
    NX_CHECK(!cpus.empty());
    if (cpus.empty()) {
        return;
    }
    const CpuSet pool = cpu_set(cpus, 0U);

    // Legacy JSON background_cpus fills missing CPUs in the canonical
    // worker_thread spec; explicit canonical CPUs win.
    {
        FileLogDraft parsed{};
        from_json(nlohmann::json{{"worker_thread", {{"name", "file-fb"}}},
                                 {"background_cpus",
                                  nlohmann::json::array({static_cast<std::uint32_t>(cpus[0])})}},
                  parsed);
        // @scenario logging/file-logger#Worker spec CPU fallback and override
        NX_CHECK(parsed.worker_thread.name() == "file-fb");
        NX_CHECK(parsed.worker_thread.cpus() == pool);
        if (cpus.size() > 1U) {
            const CpuSet explicit_cpus = cpu_set(cpus, 1U);
            FileLogDraft override{};
            from_json(
                nlohmann::json{
                    {"worker_thread",
                     {{"name", "file-ov"},
                      {"cpus", nlohmann::json::array({static_cast<std::uint32_t>(cpus[1])})}}},
                    {"background_cpus",
                     nlohmann::json::array({static_cast<std::uint32_t>(cpus[0])})}},
                override);
            NX_CHECK(override.worker_thread.cpus() == explicit_cpus);
            NX_CHECK(override.worker_thread.name() == "file-ov");
        }
    }

    {
        const std::string base = fresh_path("placement-file-cpu-only");
        static FileLogger<16, 128, 1> logger{};
        FileLogDraft cfg{};
        cfg.app_name = "cpu-only";
        cfg.base_dir = base;
        cfg.file_name = "fb.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
        NX_CHECK(cfg.worker_thread.set_name("file-fb").has_value());
        cfg.worker_thread.set_cpus(pool);
        cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer_started(logger);
        const ThreadApplyReport& report = logger.writer_thread_report();
        NX_CHECK((report.requested() & ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((report.requested() & ThreadApplyReport::affinity_mask) != 0U);
        NX_CHECK((report.requested() & ThreadApplyReport::scheduler_mask) == 0U);
        NX_CHECK((report.applied() & ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((report.applied() & ThreadApplyReport::affinity_mask) != 0U);
        NX_CHECK(report.failed() == 0U);
        if (cpus[0] < 64) {
            NX_CHECK(logger.writer_mask() == mask_of(cpus[0]));
        }
        NX_CHECK(logger.flush().has_value());
        NX_CHECK(logger.quiesce().has_value());
        reset_path(base);
    }

    if (cpus.size() > 1U) {
        const CpuSet explicit_cpus = cpu_set(cpus, 1U);
        {
            const std::string base = fresh_path("placement-file-override");
            static FileLogger<16, 128, 1> logger{};
            FileLogDraft cfg{};
            cfg.app_name = "override";
            cfg.base_dir = base;
            cfg.file_name = "ov.jsonl";
            cfg.file.rotation.kind = RotationSchedule::None;
            cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
            NX_CHECK(cfg.worker_thread.set_name("file-ov").has_value());
            cfg.worker_thread.set_cpus(explicit_cpus);
            cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);
            NX_CHECK(logger.initialize(cfg).has_value());
            wait_writer_started(logger);
            const ThreadApplyReport& report = logger.writer_thread_report();
            NX_CHECK((report.applied() & ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK(report.failed() == 0U);
            if (cpus[1] < 64) {
                NX_CHECK(logger.writer_mask() == mask_of(cpus[1]));
            }
            NX_CHECK(logger.flush().has_value());
            NX_CHECK(logger.quiesce().has_value());
            reset_path(base);
        }
        const int saved_stdout = silence_stdout();
        {
            static ConsoleLogger<32, 128> logger{};
            ConsoleLogDraft cfg{};
            NX_CHECK(cfg.worker_thread.set_name("console-ov").has_value());
            cfg.worker_thread.set_cpus(explicit_cpus);
            cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);
            NX_CHECK(logger.initialize(cfg).has_value());
            wait_writer_started(logger);
            const ThreadApplyReport& report = logger.writer_thread_report();
            NX_CHECK((report.applied() & ThreadApplyReport::name_mask) != 0U);
            NX_CHECK((report.applied() & ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK(report.failed() == 0U);
            if (cpus[1] < 64) {
                NX_CHECK(logger.writer_mask() == mask_of(cpus[1]));
            }
            NX_CHECK(logger.flush().has_value());
            NX_CHECK(logger.quiesce().has_value());
        }
        restore_stdout(saved_stdout);
    }

    // Legacy JSON background_cpus fills missing worker CPUs; the canonical
    // worker_thread field accepts CPU-only placement with no scheduler request.
    {
        ConsoleLogDraft parsed{};
        from_json(nlohmann::json{{"worker_thread", {{"name", "console-fb"}}},
                                 {"background_cpus",
                                  nlohmann::json::array({static_cast<std::uint32_t>(cpus[0])})}},
                  parsed);
        NX_CHECK(parsed.worker_thread.name() == "console-fb");
        NX_CHECK(parsed.worker_thread.cpus() == pool);
    }
    const int saved_stdout = silence_stdout();
    {
        static ConsoleLogger<32, 128> logger{};
        ConsoleLogDraft cfg{};
        cfg.worker_thread.set_cpus(pool);
        NX_CHECK(cfg.worker_thread.set_name("console-fb").has_value());
        cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer_started(logger);
        const ThreadApplyReport& report = logger.writer_thread_report();
        // @scenario logging/console-logger#Background pool fills missing CPUs
        NX_CHECK((report.requested() & ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((report.requested() & ThreadApplyReport::affinity_mask) != 0U);
        NX_CHECK((report.requested() & ThreadApplyReport::scheduler_mask) == 0U);
        NX_CHECK((report.applied() & ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((report.applied() & ThreadApplyReport::affinity_mask) != 0U);
        NX_CHECK(report.failed() == 0U);
        if (cpus[0] < 64) {
            NX_CHECK(logger.writer_mask() == mask_of(cpus[0]));
        }
        NX_CHECK(logger.flush().has_value());
        NX_CHECK(logger.quiesce().has_value());
    }
    {
        static ConsoleLogger<32, 128> logger{};
        ConsoleLogDraft cfg{};
        // @scenario logging/console-logger#Default console behavior is unchanged
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer_started(logger);
        const ThreadApplyReport& report = logger.writer_thread_report();
        NX_CHECK(report.requested() == 0U);
        NX_CHECK(report.applied() == 0U);
        NX_CHECK(report.failed() == 0U);
        NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
        NX_CHECK(logger.flush().has_value());
        NX_CHECK(logger.quiesce().has_value());
    }
    restore_stdout(saved_stdout);
}

void test_console_config_serializes_worker_spec() {
    ConsoleLogDraft cfg{};
    cfg.policy.initial_level = LogLevel::Warning;
    NX_CHECK(cfg.worker_thread.set_name("cfg-console").has_value());
    CpuSet cpus{};
    NX_CHECK(cpus.add(2).has_value());
    NX_CHECK(cpus.add(3).has_value());
    cfg.worker_thread.set_cpus(cpus);
    NX_CHECK(cfg.worker_thread.set_scheduler(SchedulingPolicy::RR, 10).has_value());
    cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);

    nlohmann::json document;
    to_json(document, cfg);
    ConsoleLogDraft parsed{};
    // @scenario logging/console-logger#Console config serializes the worker spec
    from_json(document, parsed);
    NX_CHECK(parsed.worker_thread == cfg.worker_thread);
    NX_CHECK(parsed.worker_thread.name() == "cfg-console");
    NX_CHECK(parsed.worker_thread.cpus() == cpus);
    NX_CHECK(parsed.worker_thread.policy() == SchedulingPolicy::RR);
    NX_CHECK(parsed.worker_thread.priority() == 10);
    NX_CHECK(parsed.worker_thread.apply_mode() == ThreadApplyMode::Required);
    NX_CHECK(parsed.to_string().find("worker_thread=ThreadSpec(") != std::string::npos);
    // @scenario logging/console-logger#Config JSON and formatter preserve the worker spec
    NX_CHECK(std::format("{}", parsed) == parsed.to_string());
}

void test_invalid_worker_spec_rejected() {
    const ThreadApplyMode invalid_mode = static_cast<ThreadApplyMode>(7);
    const std::string base = fresh_path("placement-invalid-file");
    {
        static FileLogger<16, 128, 1> logger{};
        FileLogDraft cfg{};
        cfg.base_dir = base;
        cfg.file_name = "bad.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.worker_thread.set_apply_mode(invalid_mode);
        std::string_view field{};
        const auto config = cfg.build(&field);
        // @scenario logging/file-logger#Invalid or required worker spec fails startup
        NX_CHECK(!config.has_value());
        if (!config.has_value()) {
            NX_CHECK(config.error() == ErrorCode::InvalidArgument);
        }
        NX_CHECK(field == "worker_thread");
        NX_CHECK(!logger.writer_started());
        NX_CHECK(!path_exists(base));
    }
    {
        static ConsoleLogger<32, 128> logger{};
        ConsoleLogDraft cfg{};
        cfg.worker_thread.set_apply_mode(invalid_mode);
        std::string_view field{};
        const auto config = cfg.build(&field);
        NX_CHECK(!config.has_value());
        if (!config.has_value()) {
            NX_CHECK(config.error() == ErrorCode::InvalidArgument);
        }
        NX_CHECK(field == "worker_thread");
        NX_CHECK(!logger.writer_started());
    }
    reset_path(base);
}

void test_required_and_best_effort_worker_failures() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // FileLogger: Required failure rejects startup before the sink opens and
    // leaves the logger restartable.
    {
        const std::string base = fresh_path("placement-file-required");
        static FileLogger<16, 128, 1> logger{};
        FileLogDraft cfg{};
        cfg.app_name = "req";
        cfg.base_dir = base;
        cfg.file_name = "req.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
        NX_CHECK(cfg.worker_thread.set_name("req-file").has_value());
        cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);
        nexigen::core::fault_injection::set_fault_hook(fail_thread_name);
        const Status failed = logger.initialize(cfg);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(!failed.has_value());
        if (!failed.has_value()) {
            NX_CHECK(failed.error() == ErrorCode::SystemError);
        }
        NX_CHECK(!logger.writer_started());
        NX_CHECK(!path_exists(base + "/req.jsonl"));
        NX_CHECK((logger.writer_thread_report().failed() & ThreadApplyReport::name_mask) != 0U);

        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer_started(logger);
        NX_CHECK(logger.writer_start_code() == ErrorCode::Ok);
        logger.info("restarted after required failure");
        NX_CHECK(logger.flush().has_value());
        NX_CHECK(file_line_count((base + "/req.jsonl").c_str()) == 1U);
        NX_CHECK(logger.quiesce().has_value());
        reset_path(base);
    }

    // FileLogger: BestEffort failure remains visible and the writer continues.
    {
        const std::string base = fresh_path("placement-file-best-effort");
        static FileLogger<16, 128, 1> logger{};
        FileLogDraft cfg{};
        cfg.app_name = "best";
        cfg.base_dir = base;
        cfg.file_name = "best.jsonl";
        cfg.file.rotation.kind = RotationSchedule::None;
        cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
        NX_CHECK(cfg.worker_thread.set_name("best-file").has_value());
        cfg.worker_thread.set_apply_mode(ThreadApplyMode::BestEffort);
        nexigen::core::fault_injection::set_fault_hook(fail_thread_name);
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer_started(logger);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(logger.writer_start_code() == ErrorCode::SystemError);
        NX_CHECK((logger.writer_thread_report().failed() & ThreadApplyReport::name_mask) != 0U);
        logger.info("best effort file record");
        NX_CHECK(logger.flush().has_value());
        NX_CHECK(file_line_count((base + "/best.jsonl").c_str()) == 1U);
        NX_CHECK(logger.quiesce().has_value());
        reset_path(base);
    }

    // ConsoleLogger: Required failure prevents the writer from entering its
    // output loop; BestEffort keeps writing after reporting the failure.
    {
        static ConsoleLogger<32, 128> logger{};
        ConsoleLogDraft cfg{};
        NX_CHECK(cfg.worker_thread.set_name("req-console").has_value());
        cfg.worker_thread.set_apply_mode(ThreadApplyMode::Required);
        nexigen::core::fault_injection::set_fault_hook(fail_thread_name);
        const Status failed = logger.initialize(cfg);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        // @scenario logging/console-logger#Required failure prevents console output
        NX_CHECK(!failed.has_value());
        if (!failed.has_value()) {
            NX_CHECK(failed.error() == ErrorCode::SystemError);
        }
        NX_CHECK(!logger.writer_started());
        NX_CHECK((logger.writer_thread_report().failed() & ThreadApplyReport::name_mask) != 0U);
        const Status flush_status = logger.flush();
        NX_CHECK(!flush_status.has_value());
        if (!flush_status.has_value()) {
            NX_CHECK(flush_status.error() == ErrorCode::NotInitialized);
        }
    }
    {
        const int saved_stdout = silence_stdout();
        static ConsoleLogger<32, 128> logger{};
        ConsoleLogDraft cfg{};
        NX_CHECK(cfg.worker_thread.set_name("best-console").has_value());
        cfg.worker_thread.set_apply_mode(ThreadApplyMode::BestEffort);
        nexigen::core::fault_injection::set_fault_hook(fail_thread_name);
        NX_CHECK(logger.initialize(cfg).has_value());
        wait_writer_started(logger);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(logger.writer_start_code() == ErrorCode::SystemError);
        NX_CHECK((logger.writer_thread_report().failed() & ThreadApplyReport::name_mask) != 0U);
        logger.info("best effort console record");
        NX_CHECK(logger.flush().has_value());
        NX_CHECK(logger.quiesce().has_value());
        restore_stdout(saved_stdout);
    }
#else
    std::printf("worker_placement_failures: fault injection disabled; skipped\n");
#endif
}

} // namespace

void suite_worker_placement() {
    run_suite("file_worker_spec_attributes", test_file_worker_spec_attributes);
    run_suite("console_worker_spec_attributes", test_console_worker_spec_attributes);
    run_suite("worker_spec_fallback_override", test_worker_spec_fallback_and_override);
    run_suite("console_config_worker_spec_json", test_console_config_serializes_worker_spec);
    run_suite("invalid_worker_spec_rejected", test_invalid_worker_spec_rejected);
}

void suite_worker_placement_failures() {
    run_suite("required_best_effort_worker_failures",
              test_required_and_best_effort_worker_failures);
}
