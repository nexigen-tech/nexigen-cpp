// Split from logging_test.cpp: nexigen::logging LoggerOptions and typed sink
// settings.

#include "logging_test_support.hpp"

#include <nexigen/logging/file_sink_settings.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/iceoryx2_sink_settings.hpp>
#include <nexigen/logging/log_daemon_config.hpp>

namespace {

template <class T>
concept HasFileSinkFields = requires(T options) {
    options.log_root_directory;
    options.max_file_size_bytes;
};

static_assert(!HasFileSinkFields<LoggerOptions>);

template <class T>
concept HasFlatLoggerFields = requires(T& cfg) {
    cfg.background_cpus;
    cfg.bg_cpu_affinity;
    cfg.initial_level;
    cfg.worker_poll_interval_us;
    cfg.spam_protection;
    cfg.rotation;
    cfg.max_file_size_bytes;
    cfg.max_files;
    cfg.max_total_bytes;
};

template <class T>
concept HasBackgroundCpusField = requires(T& cfg) { cfg.background_cpus; };

template <class T>
concept HasBgCpuAffinityField = requires(T& cfg) { cfg.bg_cpu_affinity; };

template <class T>
concept HasFlatPolicyField = requires(T& cfg) { cfg.initial_level; };

void test_logging_config_policy_types() {
    // @scenario logging/config-api#LoggerPolicyConfig is shared across logger configs
    // @scenario logging/config-api#FileLogPolicy groups rotation and retention
    // @scenario logging/config-api#Policy types live in existing public headers
    static_assert(std::is_same_v<decltype(FileLoggerConfig::policy), LoggerPolicyConfig>);
    static_assert(std::is_same_v<decltype(FileLoggerConfig::file), FileLogPolicy>);
    static_assert(std::is_same_v<decltype(ConsoleLoggerConfig::policy), LoggerPolicyConfig>);
    static_assert(std::is_same_v<decltype(Iceoryx2LoggerConfig::policy), LoggerPolicyConfig>);

    // @scenario logging/config-api#Duplicate placement fields are removed
    static_assert(!HasBackgroundCpusField<FileLoggerConfig>);
    static_assert(!HasBackgroundCpusField<ConsoleLoggerConfig>);
    static_assert(!HasBackgroundCpusField<Iceoryx2LoggerConfig>);
    static_assert(!HasBgCpuAffinityField<LogDaemonConfig>);
    static_assert(!HasFlatPolicyField<FileLoggerConfig>);
    static_assert(!HasFlatPolicyField<ConsoleLoggerConfig>);
    static_assert(!HasFlatPolicyField<Iceoryx2LoggerConfig>);
    static_assert(!HasFlatLoggerFields<FileLoggerConfig>);

    const LoggerPolicyConfig policy{};
    NX_CHECK(policy.initial_level == LogLevel::Info);
    NX_CHECK(policy.worker_poll_interval_us ==
             nexigen::runtime::WorkerTuning::default_poll_interval_us);
    const SpamProtectionConfig spam_defaults{};
    NX_CHECK(policy.spam_protection.enable_repeat_suppression ==
             spam_defaults.enable_repeat_suppression);
    NX_CHECK(policy.spam_protection.repeat_suppression_window_ms ==
             spam_defaults.repeat_suppression_window_ms);
    NX_CHECK(policy.spam_protection.max_messages_per_sec_per_shard ==
             spam_defaults.max_messages_per_sec_per_shard);
    NX_CHECK(policy.spam_protection.bypass_min_level == spam_defaults.bypass_min_level);
    const std::string policy_text = policy.to_string();
    NX_CHECK(policy_text.find("initial_level=info") != std::string::npos);
    NX_CHECK(policy_text.find("worker_poll_interval_us=") != std::string::npos);
    NX_CHECK(policy_text.find("spam_protection=") != std::string::npos);
    NX_CHECK(to_string(policy) == policy_text);
    NX_CHECK(std::format("{}", policy) == policy_text);

    const FileLogPolicy file{};
    NX_CHECK(file.rotation.kind == RotationSchedule::Hourly);
    NX_CHECK(file.rotation.custom_ns == 0ULL);
    NX_CHECK(file.max_file_size_bytes == 104857600ULL);
    NX_CHECK(file.max_files == 0U);
    NX_CHECK(file.max_total_bytes == 0ULL);
    const std::string file_text = file.to_string();
    NX_CHECK(file_text.find("rotation=RotationConfig(kind=hourly") != std::string::npos);
    NX_CHECK(file_text.find("max_file_size_bytes=104857600") != std::string::npos);
    NX_CHECK(file_text.find("max_files=0") != std::string::npos);
    NX_CHECK(file_text.find("max_total_bytes=0") != std::string::npos);
    NX_CHECK(to_string(file) == file_text);
    NX_CHECK(std::format("{}", file) == file_text);

    const FileLoggerConfig file_cfg{};
    const ConsoleLoggerConfig console_cfg{};
    const Iceoryx2LoggerConfig iceoryx2_cfg{};
    NX_CHECK(file_cfg.policy.initial_level == LogLevel::Info);
    NX_CHECK(file_cfg.file.max_file_size_bytes == 104857600ULL);
    NX_CHECK(file_cfg.worker_thread == nexigen::runtime::ThreadSpec{});
    NX_CHECK(console_cfg.policy.initial_level == LogLevel::Info);
    NX_CHECK(console_cfg.worker_thread == nexigen::runtime::ThreadSpec{});
    NX_CHECK(iceoryx2_cfg.policy.initial_level == LogLevel::Info);
    NX_CHECK(iceoryx2_cfg.worker_thread == nexigen::runtime::ThreadSpec{});
}

// --- logger-options suite (change rework-logging-hot-path-engine, task 1.3 /
// spec logging/logger-options): defaults, serialization
// round-trips under JSON_NOEXCEPTION=1.
void test_logger_options() {
    // Defaults: every provider/core field carries its documented value.
    // @scenario logging/logger-options#Default-constructed options carry documented defaults
    const LoggerOptions o{};
    NX_CHECK(o.initial_log_level == LogLevel::Info);
    NX_CHECK(o.spsc_ring_buffer_capacity == 128U);
    NX_CHECK(o.message_capacity == 128U);
    NX_CHECK(o.max_producer_threads == 32U);
    NX_CHECK(o.worker_poll_interval_us == 1000U);
    NX_CHECK(o.spam_protection.enable_repeat_suppression == false);
    NX_CHECK(o.spam_protection.repeat_suppression_window_ms == 1000U);
    NX_CHECK(o.spam_protection.max_messages_per_sec_per_shard == 100000U);
    NX_CHECK(o.spam_protection.bypass_min_level == LogLevel::Fatal);

    // to_string renders every option field; background placement and file-sink
    // options are not part of LoggerOptions.
    // @scenario logging/logger-options#`to_string` renders every option field
    const std::string s = o.to_string();
    NX_CHECK(!s.empty());
    NX_CHECK(s.find("initial_log_level") != std::string::npos);
    NX_CHECK(s.find("message_capacity") != std::string::npos);
    NX_CHECK(s.find("worker_thread") == std::string::npos);
    NX_CHECK(s.find("spam_protection") != std::string::npos);
    NX_CHECK(s.find("log_root_directory") == std::string::npos);
    NX_CHECK(s.find("max_file_size_bytes") == std::string::npos);
    NX_CHECK(to_string(o) == s);
    NX_CHECK(std::format("{}", o) == s);

    // JSON round-trip (strictly non-throwing under JSON_NOEXCEPTION=1).
    nlohmann::json j;
    to_json(j, o);
    NX_CHECK(j.is_object());
    NX_CHECK(!j.contains("log_root_directory"));
    NX_CHECK(!j.contains("max_file_size_bytes"));
    NX_CHECK(j["spam_protection"]["bypass_min_level"] == "fatal");
    LoggerOptions back{};
    back.initial_log_level = LogLevel::Fatal;
    from_json(j, back);
    NX_CHECK(back.initial_log_level == LogLevel::Info);
    NX_CHECK(back.spsc_ring_buffer_capacity == 128U);
    NX_CHECK(back.message_capacity == 128U);
    NX_CHECK(back.max_producer_threads == 32U);
    NX_CHECK(back.worker_poll_interval_us == 1000U);
    NX_CHECK(back.spam_protection.bypass_min_level == LogLevel::Fatal);
    NX_CHECK(back.spam_protection.max_messages_per_sec_per_shard == 100000U);
    NX_CHECK(back.spam_protection.enable_repeat_suppression == false);

    // Legacy worker placement in JSON is ignored: background placement is
    // app-level and never part of LoggerOptions.
    nlohmann::json legacy;
    to_json(legacy, o);
    legacy["worker_thread"] = nlohmann::json{{"name", "options-worker"}, {"cpus", {0, 70}}};
    legacy["core_mask"] = 5;
    legacy["log_root_directory"] = "/ignored";
    legacy["max_file_size_bytes"] = 1;
    LoggerOptions legacy_back{};
    // @scenario logging/logger-options#Worker thread JSON and diagnostics round-trip
    from_json(legacy, legacy_back);
    NX_CHECK(legacy_back.initial_log_level == o.initial_log_level);
    NX_CHECK(legacy_back.to_string() == o.to_string());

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
    keep.initial_log_level = LogLevel::Error;
    from_json(nlohmann::json(42), keep);
    NX_CHECK(keep.initial_log_level == LogLevel::Error);
    from_json(nlohmann::json::array(), keep);
    NX_CHECK(keep.initial_log_level == LogLevel::Error);

    // Removed configuration keys are ignored rather than rejected.
    LoggerOptions ignored = o;
    from_json(
        nlohmann::json{{"overflow_policy", "overwrite_oldest"}, {"sync_flush_on_critical", false}},
        ignored);
    NX_CHECK(ignored.to_string() == o.to_string());

    // A default file config requests the same 100 MiB ceiling; explicit zero
    // remains the unlimited request (spec logging/file-logger "Default file
    // config matches the shared size default").
    const FileLoggerConfig file_cfg{};
    // @scenario logging/file-logger#Default config requests 100 MiB
    NX_CHECK(file_cfg.file.max_file_size_bytes == 104857600ULL);
    NX_CHECK(file_cfg.to_string().find("max_file_size_bytes=104857600") != std::string::npos);
    FileLoggerConfig unlimited{};
    unlimited.file.max_file_size_bytes = 0ULL;
    NX_CHECK(unlimited.file.max_file_size_bytes == 0ULL);

    std::printf("logger_options: defaults, JSON round-trip, formatter verified\n");
}

void test_file_sink_settings() {
    // @scenario logging/logger-options#Default file-sink configuration carries documented defaults
    const FileSinkSettings defaults{};
    NX_CHECK(defaults.log_root_directory == "./logs");
    NX_CHECK(defaults.max_file_size_bytes == 104857600ULL);

    // @scenario logging/logger-options#File-sink configuration renders and formats
    const std::string text = defaults.to_string();
    NX_CHECK(text.find("log_root_directory") != std::string::npos);
    NX_CHECK(text.find("./logs") != std::string::npos);
    NX_CHECK(text.find("max_file_size_bytes") != std::string::npos);
    NX_CHECK(text.find("104857600") != std::string::npos);
    NX_CHECK(to_string(defaults) == text);
    NX_CHECK(std::format("{}", defaults) == text);

    // @scenario logging/logger-options#File-sink configuration round-trips JSON
    FileSinkSettings configured{};
    configured.log_root_directory = "/var/log/nexigen";
    configured.max_file_size_bytes = 4096ULL;
    nlohmann::json json;
    to_json(json, configured);
    NX_CHECK(json["log_root_directory"] == "/var/log/nexigen");
    NX_CHECK(json["max_file_size_bytes"] == 4096ULL);
    FileSinkSettings parsed{};
    from_json(json, parsed);
    NX_CHECK(parsed.log_root_directory == "/var/log/nexigen");
    NX_CHECK(parsed.max_file_size_bytes == 4096ULL);

    // Hostile documents leave the destination unchanged and never throw.
    const FileSinkSettings before = parsed;
    from_json(nlohmann::json(42), parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"log_root_directory", 7}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"log_root_directory", ""}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"log_root_directory", std::string(600, 'd')}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"max_file_size_bytes", "big"}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"max_file_size_bytes", -1}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
}

void test_iceoryx2_sink_settings() {
    const Iceoryx2SinkSettings defaults{};
    NX_CHECK(defaults.service_name.empty());
    NX_CHECK(!defaults.throttle.enabled);
    NX_CHECK(defaults.throttle.max_records_per_window == 0ULL);
    NX_CHECK(defaults.throttle.window_ns == 0ULL);

    Iceoryx2SinkSettings configured{};
    configured.service_name = "Nexigen/Log/nexigen";
    configured.throttle.enabled = true;
    configured.throttle.max_records_per_window = 50ULL;
    configured.throttle.window_ns = 1000ULL;
    const std::string text = configured.to_string();
    NX_CHECK(text.find("Nexigen/Log/nexigen") != std::string::npos);
    NX_CHECK(text.find("throttle") != std::string::npos);
    NX_CHECK(to_string(configured) == text);
    NX_CHECK(std::format("{}", configured) == text);

    nlohmann::json json;
    to_json(json, configured);
    NX_CHECK(json["service_name"] == "Nexigen/Log/nexigen");
    NX_CHECK(json["throttle"]["enabled"] == true);
    NX_CHECK(json["throttle"]["max_records_per_window"] == 50ULL);
    NX_CHECK(json["throttle"]["window_ns"] == 1000ULL);
    Iceoryx2SinkSettings parsed{};
    from_json(json, parsed);
    NX_CHECK(parsed.service_name == configured.service_name);
    NX_CHECK(parsed.throttle.enabled == configured.throttle.enabled);
    NX_CHECK(parsed.throttle.max_records_per_window == configured.throttle.max_records_per_window);
    NX_CHECK(parsed.throttle.window_ns == configured.throttle.window_ns);

    const Iceoryx2SinkSettings before = parsed;
    from_json(nlohmann::json(7), parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"service_name", 5}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"throttle", {{"enabled", "yes"}}}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"throttle", 1}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
}

} // namespace

void suite_logger_options() {
    run_suite("logger_options", test_logger_options);
    run_suite("logger_config_policy_types", test_logging_config_policy_types);
    run_suite("file_sink_settings", test_file_sink_settings);
    run_suite("iceoryx2_sink_settings", test_iceoryx2_sink_settings);
}
