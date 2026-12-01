// Split from logging_test.cpp: nexigen::logging LoggerOptions.

#include "logging_test_support.hpp"

namespace {

// --- logger-options suite (change rework-logging-hot-path-engine, task 1.3 /
// spec logging/logger-options): defaults, serialization
// round-trips under JSON_NOEXCEPTION=1.
void test_logger_options() {
    // Defaults: every field carries its documented value.
    const LoggerOptions o{};
    NX_CHECK(o.log_root_directory == "./logs");
    NX_CHECK(o.initial_log_level == LogLevel::Info);
    NX_CHECK(o.max_file_size_bytes == 104857600ULL);
    NX_CHECK(o.spsc_ring_buffer_capacity == 128U);
    NX_CHECK(o.message_capacity == 128U);
    NX_CHECK(o.max_producer_threads == 32U);
    NX_CHECK(o.worker_thread.cpus().empty());
    NX_CHECK(o.worker_poll_interval_us == 1000U);
    NX_CHECK(o.spam_protection.enable_repeat_suppression == false);
    NX_CHECK(o.spam_protection.repeat_suppression_window_ms == 1000U);
    NX_CHECK(o.spam_protection.max_messages_per_sec_per_shard == 100000U);
    NX_CHECK(o.spam_protection.bypass_min_level == LogLevel::Fatal);

    // to_string renders every field (including the worker thread spec).
    const std::string s = o.to_string();
    NX_CHECK(s.find("log_root_directory") != std::string::npos);
    NX_CHECK(s.find("message_capacity") != std::string::npos);
    NX_CHECK(s.find("worker_thread") != std::string::npos);
    NX_CHECK(s.find("spam_protection") != std::string::npos);
    NX_CHECK(to_string(o) == s);

    // JSON round-trip (strictly non-throwing under JSON_NOEXCEPTION=1).
    nlohmann::json j;
    to_json(j, o);
    NX_CHECK(j.is_object());
    NX_CHECK(j["spam_protection"]["bypass_min_level"] == "fatal");
    LoggerOptions back{};
    back.log_root_directory = "/tmp/x";
    back.initial_log_level = LogLevel::Fatal;
    from_json(j, back);
    NX_CHECK(back.log_root_directory == "./logs");
    NX_CHECK(back.initial_log_level == LogLevel::Info);
    NX_CHECK(back.spsc_ring_buffer_capacity == 128U);
    NX_CHECK(back.message_capacity == 128U);
    NX_CHECK(back.max_producer_threads == 32U);
    NX_CHECK(back.spam_protection.bypass_min_level == LogLevel::Fatal);
    NX_CHECK(back.spam_protection.max_messages_per_sec_per_shard == 100000U);
    NX_CHECK(back.spam_protection.enable_repeat_suppression == false);
    NX_CHECK(back.spam_protection.bypass_min_level == LogLevel::Fatal);

    // Worker thread JSON and diagnostics round-trip: a non-default name, a CPU
    // above 63, FIFO priority and Required mode must survive to_string/format
    // and non-throwing JSON (spec logging/logger-options, scenario "Worker
    // thread JSON and diagnostics round-trip").
    LoggerOptions worker_opts{};
    NX_CHECK(worker_opts.worker_thread.set_name("options-worker").has_value());
    core::CpuSet worker_cpus{};
    NX_CHECK(worker_cpus.add(0).has_value());
    NX_CHECK(worker_cpus.add(70).has_value());
    worker_opts.worker_thread.set_cpus(worker_cpus);
    NX_CHECK(worker_opts.worker_thread.set_scheduler(core::SchedulingPolicy::FIFO, 40).has_value());
    worker_opts.worker_thread.set_apply_mode(core::ThreadApplyMode::Required);

    const std::string worker_text = worker_opts.to_string();
    NX_CHECK(worker_text.find("name=options-worker") != std::string::npos);
    NX_CHECK(worker_text.find("0,70") != std::string::npos);
    NX_CHECK(worker_text.find("policy=fifo") != std::string::npos);
    NX_CHECK(worker_text.find("mode=required") != std::string::npos);
    NX_CHECK(std::format("{}", worker_opts) == worker_text);

    nlohmann::json worker_json;
    to_json(worker_json, worker_opts);
    LoggerOptions worker_back{};
    from_json(worker_json, worker_back);
    NX_CHECK(worker_back.worker_thread == worker_opts.worker_thread);

    // SpamProtectionConfig round-trips and formats as its diagnostic string.
    SpamProtectionConfig spam{};
    spam.enable_repeat_suppression = true;
    spam.repeat_suppression_window_ms = 7U;
    spam.max_messages_per_sec_per_shard = 13U;
    spam.bypass_min_level = LogLevel::Error;
    nlohmann::json spam_json;
    to_json(spam_json, spam);
    NX_CHECK(spam_json["enable_repeat_suppression"] == true);
    NX_CHECK(spam_json["bypass_min_level"] == "error");
    SpamProtectionConfig spam_back{};
    from_json(spam_json, spam_back);
    NX_CHECK(spam_back.enable_repeat_suppression == true);
    NX_CHECK(spam_back.repeat_suppression_window_ms == 7U);
    NX_CHECK(spam_back.max_messages_per_sec_per_shard == 13U);
    NX_CHECK(spam_back.bypass_min_level == LogLevel::Error);
    NX_CHECK(std::format("{}", spam) == spam.to_string());
    NX_CHECK(spam.to_string().find("bypass_min_level=error") != std::string::npos);

    // Non-default message_capacity round-trips exactly (uint32, no bit_ceil).
    nlohmann::json jmc;
    LoggerOptions big{};
    big.message_capacity = 256U;
    to_json(jmc, big);
    LoggerOptions big_back{};
    from_json(jmc, big_back);
    NX_CHECK(big_back.message_capacity == 256U);

    // Hostile JSON leaves target untouched (no throw).
    LoggerOptions keep = o;
    keep.log_root_directory = "/keep";
    from_json(nlohmann::json(42), keep);
    NX_CHECK(keep.log_root_directory == "/keep");
    from_json(nlohmann::json::array(), keep);
    NX_CHECK(keep.log_root_directory == "/keep");

    // Removed configuration keys are ignored rather than rejected.
    LoggerOptions ignored = o;
    from_json(
        nlohmann::json{{"overflow_policy", "overwrite_oldest"}, {"sync_flush_on_critical", false}},
        ignored);
    NX_CHECK(ignored.to_string() == o.to_string());

    // std::formatter<LoggerOptions>.
    NX_CHECK(std::format("{}", o).find("log_root_directory") != std::string::npos);

    // A default file config requests the same 100 MiB ceiling; explicit zero
    // remains the unlimited request (spec logging/file-logger "Default file
    // config matches the shared size default").
    const FileLoggerConfig file_cfg{};
    NX_CHECK(file_cfg.max_file_size_bytes == 104857600ULL);
    NX_CHECK(file_cfg.to_string().find("max_file_size_bytes=104857600") != std::string::npos);
    FileLoggerConfig unlimited{};
    unlimited.max_file_size_bytes = 0ULL;
    NX_CHECK(unlimited.max_file_size_bytes == 0ULL);

    std::printf("logger_options: defaults, JSON round-trip, formatter verified\n");
}

} // namespace

void suite_logger_options() {
    run_suite("logger_options", test_logger_options);
}
