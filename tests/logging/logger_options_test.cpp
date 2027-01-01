// Split from logging_test.cpp: nexigen::logging LoggerOptions and typed sink
// settings.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <nexigen/logging/detail/config_json.hpp>
#include <nexigen/logging/file_sink_settings.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/com_sink_settings.hpp>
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
    static_assert(std::is_same_v<decltype(FileLogDraft::policy), LoggerPolicyConfigDraft>);
    static_assert(std::is_same_v<decltype(FileLogDraft::file), FileLogPolicyDraft>);
    static_assert(std::is_same_v<decltype(ConsoleLogDraft::policy), LoggerPolicyConfigDraft>);
    static_assert(std::is_same_v<decltype(ComLogDraft::policy), LoggerPolicyConfigDraft>);
    static_assert(!std::is_aggregate_v<LoggerPolicyConfig>);
    static_assert(!std::is_aggregate_v<FileLogPolicy>);

    // @scenario logging/config-api#Duplicate placement fields are removed
    static_assert(!HasBackgroundCpusField<FileLogDraft>);
    static_assert(!HasBackgroundCpusField<ConsoleLogDraft>);
    static_assert(!HasBackgroundCpusField<ComLogDraft>);
    static_assert(!HasBgCpuAffinityField<LogDaemonDraft>);
    static_assert(!HasFlatPolicyField<FileLogDraft>);
    static_assert(!HasFlatPolicyField<ConsoleLogDraft>);
    static_assert(!HasFlatPolicyField<ComLogDraft>);
    static_assert(!HasFlatLoggerFields<FileLogDraft>);

    const LoggerPolicyConfig policy{};
    NX_CHECK(policy.initial_level() == LogLevel::Info);
    NX_CHECK(policy.worker_poll_interval_us() ==
             nexigen::runtime::WorkerTuning::default_poll_interval_us);
    const SpamProtectionConfig spam_defaults{};
    NX_CHECK(policy.spam_protection().enable_repeat_suppression() ==
             spam_defaults.enable_repeat_suppression());
    NX_CHECK(policy.spam_protection().repeat_suppression_window_ms() ==
             spam_defaults.repeat_suppression_window_ms());
    NX_CHECK(policy.spam_protection().max_messages_per_sec_per_shard() ==
             spam_defaults.max_messages_per_sec_per_shard());
    NX_CHECK(policy.spam_protection().bypass_min_level() == spam_defaults.bypass_min_level());
    const std::string policy_text = policy.to_string();
    NX_CHECK(policy_text.find("initial_level=info") != std::string::npos);
    NX_CHECK(policy_text.find("worker_poll_interval_us=") != std::string::npos);
    NX_CHECK(policy_text.find("spam_protection=") != std::string::npos);
    NX_CHECK(to_string(policy) == policy_text);
    NX_CHECK(std::format("{}", policy) == policy_text);

    const FileLogPolicy file{};
    NX_CHECK(file.rotation().kind() == RotationSchedule::Hourly);
    NX_CHECK(file.rotation().custom_ns() == 0ULL);
    NX_CHECK(file.max_file_size_bytes() == 104857600ULL);
    NX_CHECK(file.max_files() == 0U);
    NX_CHECK(file.max_total_bytes() == 0ULL);
    const std::string file_text = file.to_string();
    NX_CHECK(file_text.find("rotation=RotationConfig(kind=hourly") != std::string::npos);
    NX_CHECK(file_text.find("max_file_size_bytes=104857600") != std::string::npos);
    NX_CHECK(file_text.find("max_files=0") != std::string::npos);
    NX_CHECK(file_text.find("max_total_bytes=0") != std::string::npos);
    NX_CHECK(to_string(file) == file_text);
    NX_CHECK(std::format("{}", file) == file_text);

    const FileLogDraft file_cfg{};
    const ConsoleLogDraft console_cfg{};
    const ComLogDraft iceoryx2_cfg{};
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
    NX_CHECK(o.initial_log_level() == LogLevel::Info);
    NX_CHECK(o.spsc_ring_buffer_capacity() == 128U);
    // @scenario logging/logger-options#Default message capacity
    NX_CHECK(o.message_capacity() == 128U);
    NX_CHECK(o.max_producer_threads() == 32U);
    NX_CHECK(o.worker_poll_interval_us() == 1000U);
    // clang-format off
    // @scenario logging/logger-options#Default-constructed spam protection carries documented defaults
    // clang-format on
    NX_CHECK(o.spam_protection().enable_repeat_suppression() == false);
    NX_CHECK(o.spam_protection().repeat_suppression_window_ms() == 1000U);
    NX_CHECK(o.spam_protection().max_messages_per_sec_per_shard() == 100000U);
    NX_CHECK(o.spam_protection().bypass_min_level() == LogLevel::Fatal);

    // to_string renders every option field; background placement and file-sink
    // options are not part of LoggerOptions.
    // @scenario logging/logger-options#`to_string` renders every option field
    const std::string s = o.to_string();
    NX_CHECK(!s.empty());
    NX_CHECK(s.find("initial_log_level") != std::string::npos);
    NX_CHECK(s.find("message_capacity") != std::string::npos);
    // @scenario logging/logger-options#Message capacity renders in to_string
    NX_CHECK(s.find("message_capacity=128") != std::string::npos);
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
    const auto parsed_back = LoggerOptions::from_json(j);
    NX_CHECK(parsed_back.has_value());
    if (parsed_back) {
        const LoggerOptions& back = *parsed_back;
        NX_CHECK(back.initial_log_level() == LogLevel::Info);
        NX_CHECK(back.spsc_ring_buffer_capacity() == 128U);
        NX_CHECK(back.message_capacity() == 128U);
        NX_CHECK(back.max_producer_threads() == 32U);
        NX_CHECK(back.worker_poll_interval_us() == 1000U);
        NX_CHECK(back.spam_protection().bypass_min_level() == LogLevel::Fatal);
        NX_CHECK(back.spam_protection().max_messages_per_sec_per_shard() == 100000U);
        NX_CHECK(back.spam_protection().enable_repeat_suppression() == false);
    }

    // Legacy worker placement in JSON is ignored: background placement is
    // app-level and never part of LoggerOptions.
    nlohmann::json legacy;
    to_json(legacy, o);
    legacy["worker_thread"] = nlohmann::json{{"name", "options-worker"}, {"cpus", {0, 70}}};
    legacy["core_mask"] = 5;
    legacy["log_root_directory"] = "/ignored";
    legacy["max_file_size_bytes"] = 1;
    // @scenario logging/logger-options#Worker thread JSON and diagnostics round-trip
    const auto legacy_back = LoggerOptions::from_json(legacy);
    NX_CHECK(legacy_back.has_value());
    if (legacy_back) {
        NX_CHECK(legacy_back->initial_log_level() == o.initial_log_level());
        NX_CHECK(legacy_back->to_string() == o.to_string());
    }

    // SpamProtectionConfig round-trips and formats as its diagnostic string.
    SpamProtectionConfig spam{};
    spam = spam.with_enable_repeat_suppression(true);
    spam = spam.with_repeat_suppression_window_ms(7U);
    spam = spam.with_max_messages_per_sec_per_shard(13U);
    spam = spam.with_bypass_min_level(LogLevel::Error);
    nlohmann::json spam_json;
    to_json(spam_json, spam);
    // @scenario logging/logger-options#Spam protection JSON round-trips
    NX_CHECK(spam_json["enable_repeat_suppression"] == true);
    NX_CHECK(spam_json["bypass_min_level"] == "error");
    const auto spam_back = SpamProtectionConfig::from_json(spam_json);
    NX_CHECK(spam_back.has_value());
    if (spam_back) {
        NX_CHECK(spam_back->enable_repeat_suppression() == true);
        NX_CHECK(spam_back->repeat_suppression_window_ms() == 7U);
        NX_CHECK(spam_back->max_messages_per_sec_per_shard() == 13U);
        NX_CHECK(spam_back->bypass_min_level() == LogLevel::Error);
    }
    // @scenario logging/logger-options#Spam protection formatter matches to_string
    NX_CHECK(std::format("{}", spam) == spam.to_string());
    const std::string spam_text = spam.to_string();
    // @scenario logging/logger-options#`to_string` renders every spam-protection field
    NX_CHECK(spam_text.find("enable_repeat_suppression=true") != std::string::npos);
    NX_CHECK(spam_text.find("repeat_suppression_window_ms=7") != std::string::npos);
    NX_CHECK(spam_text.find("max_messages_per_sec_per_shard=13") != std::string::npos);
    NX_CHECK(spam_text.find("bypass_min_level=error") != std::string::npos);
    NX_CHECK(spam.to_string().find("bypass_min_level=error") != std::string::npos);

    // Non-default message_capacity round-trips exactly (uint32, no bit_ceil).
    nlohmann::json jmc;
    LoggerOptions big{};
    big = big.with_message_capacity(256U);
    to_json(jmc, big);
    const auto big_back = LoggerOptions::from_json(jmc);
    // @scenario logging/logger-options#Message capacity round-trips JSON
    NX_CHECK(big_back.has_value() && big_back->message_capacity() == 256U);

    // Hostile JSON is ignored field-wise without throwing: non-objects yield
    // the documented defaults and malformed fields keep their default.
    const auto hostile_number = LoggerOptions::from_json(nlohmann::json(42));
    NX_CHECK(hostile_number.has_value() && hostile_number->initial_log_level() == LogLevel::Info);
    const auto hostile_array = LoggerOptions::from_json(nlohmann::json::array());
    NX_CHECK(hostile_array.has_value() && hostile_array->initial_log_level() == LogLevel::Info);
    const auto hostile_mixed = LoggerOptions::from_json(
        nlohmann::json{{"initial_log_level", "error"}, {"spsc_ring_buffer_capacity", "x"}});
    NX_CHECK(hostile_mixed.has_value());
    if (hostile_mixed) {
        NX_CHECK(hostile_mixed->initial_log_level() == LogLevel::Error);
        NX_CHECK(hostile_mixed->spsc_ring_buffer_capacity() == 128U);
    }

    // Removed configuration keys are ignored rather than rejected.
    const auto ignored = LoggerOptions::from_json(
        nlohmann::json{{"overflow_policy", "overwrite_oldest"}, {"sync_flush_on_critical", false}});
    NX_CHECK(ignored.has_value() && ignored->to_string() == o.to_string());

    // A default file config requests the same 100 MiB ceiling; explicit zero
    // remains the unlimited request (spec logging/file-logger "Default file
    // config matches the shared size default").
    const FileLogDraft file_cfg{};
    // @scenario logging/file-logger#Default config requests 100 MiB
    NX_CHECK(file_cfg.file.max_file_size_bytes == 104857600ULL);
    NX_CHECK(file_cfg.to_string().find("max_file_size_bytes=104857600") != std::string::npos);
    FileLogDraft unlimited{};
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
    const ComSinkSettings defaults{};
    NX_CHECK(defaults.service_name.empty());
    NX_CHECK(!defaults.throttle.enabled());
    NX_CHECK(defaults.throttle.max_records_per_window() == 0ULL);
    NX_CHECK(defaults.throttle.window_ns() == 0ULL);

    ComSinkSettings configured{};
    configured.service_name = "Nexigen/Log/nexigen";
    configured.throttle = nexigen::test_support::throttle_config(true, 50ULL, 1000ULL);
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
    ComSinkSettings parsed{};
    from_json(json, parsed);
    NX_CHECK(parsed.service_name == configured.service_name);
    NX_CHECK(parsed.throttle.enabled() == configured.throttle.enabled());
    NX_CHECK(parsed.throttle.max_records_per_window() ==
             configured.throttle.max_records_per_window());
    NX_CHECK(parsed.throttle.window_ns() == configured.throttle.window_ns());

    const ComSinkSettings before = parsed;
    from_json(nlohmann::json(7), parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"service_name", 5}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"throttle", {{"enabled", "yes"}}}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
    from_json(nlohmann::json{{"throttle", 1}}, parsed);
    NX_CHECK(parsed.to_string() == before.to_string());
}

void test_policy_builder_and_json_edges() {
    using namespace nexigen::logging;
    using nlohmann::json;
    std::string_view field{};

    LoggerPolicyConfig base_policy{};
    LoggerPolicyConfig::Builder policy_builder(base_policy);
    policy_builder.set_initial_level(LogLevel::Debug)
        .set_worker_poll_interval_us(77U)
        .set_spam_protection(SpamProtectionConfig{}.with_bypass_min_level(LogLevel::Warning));
    const auto built_policy = policy_builder.build(&field);
    NX_CHECK(built_policy.has_value());
    if (built_policy) {
        NX_CHECK(built_policy->initial_level() == LogLevel::Debug);
        NX_CHECK(built_policy->worker_poll_interval_us() == 77U);
    }
    LoggerPolicyConfig::Builder bad_policy;
    bad_policy.set_initial_level(static_cast<LogLevel>(99));
    field = {};
    NX_CHECK(!bad_policy.build(&field).has_value());
    NX_CHECK(field == "initial_level");
    field = {};
    NX_CHECK(!LoggerPolicyConfig::from_json(json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(!LoggerPolicyConfig::from_json(json{{"initial_level", 7}}, &field).has_value());
    NX_CHECK(field == "initial_level");
    field = {};
    NX_CHECK(
        !LoggerPolicyConfig::from_json(json{{"worker_poll_interval_us", "x"}}, &field).has_value());
    NX_CHECK(field == "worker_poll_interval_us");
    field = {};
    NX_CHECK(!LoggerPolicyConfig::from_json(json{{"spam_protection", json::array()}}, &field)
                  .has_value());

    SpamProtectionConfig base_spam{};
    SpamProtectionConfig::Builder spam_builder(base_spam);
    spam_builder.set_enable_repeat_suppression(true)
        .set_repeat_suppression_window_ms(5U)
        .set_max_messages_per_sec_per_shard(6U)
        .set_bypass_min_level(LogLevel::Error);
    NX_CHECK(spam_builder.build(&field).has_value());
    field = {};
    NX_CHECK(!SpamProtectionConfig::from_json(json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(!SpamProtectionConfig::from_json(json{{"enable_repeat_suppression", 1}}, &field)
                  .has_value());
    NX_CHECK(field == "enable_repeat_suppression");
    field = {};
    NX_CHECK(!SpamProtectionConfig::from_json(json{{"repeat_suppression_window_ms", "x"}}, &field)
                  .has_value());
    NX_CHECK(field == "repeat_suppression_window_ms");
    field = {};
    NX_CHECK(!SpamProtectionConfig::from_json(json{{"max_messages_per_sec_per_shard", "x"}}, &field)
                  .has_value());
    NX_CHECK(field == "max_messages_per_sec_per_shard");
    field = {};
    NX_CHECK(
        !SpamProtectionConfig::from_json(json{{"bypass_min_level", "chatty"}}, &field).has_value());
    NX_CHECK(field == "bypass_min_level");

    ThrottleConfig base_throttle{};
    ThrottleConfig::Builder throttle_builder(base_throttle);
    throttle_builder.set_enabled(true).set_max_records_per_window(2U).set_window_ns(3U);
    NX_CHECK(throttle_builder.build(&field).has_value());
    field = {};
    NX_CHECK(!ThrottleConfig::from_json(json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(!ThrottleConfig::from_json(json{{"enabled", 1}}, &field).has_value());
    NX_CHECK(field == "enabled");
    field = {};
    NX_CHECK(!ThrottleConfig::from_json(json{{"max_records_per_window", "x"}}, &field).has_value());
    NX_CHECK(field == "max_records_per_window");
    field = {};
    NX_CHECK(!ThrottleConfig::from_json(json{{"window_ns", "x"}}, &field).has_value());
    NX_CHECK(field == "window_ns");

    RotationConfig base_rotation{};
    RotationConfig::Builder rotation_builder(base_rotation);
    rotation_builder.set_kind(RotationSchedule::Daily).set_custom_ns(9U);
    NX_CHECK(rotation_builder.build(&field).has_value());
    field = {};
    NX_CHECK(!RotationConfig::from_json(json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(!RotationConfig::from_json(json{{"kind", 7}}, &field).has_value());
    NX_CHECK(field == "kind");
    field = {};
    NX_CHECK(!RotationConfig::from_json(json{{"kind", "bogus"}}, &field).has_value());
    NX_CHECK(field == "kind");
    field = {};
    NX_CHECK(!RotationConfig::from_json(json{{"custom_ns", "x"}}, &field).has_value());
    NX_CHECK(field == "custom_ns");

    FileLogPolicy::Builder file_builder(FileLogPolicy{});
    file_builder.set_rotation(RotationConfig{})
        .set_max_file_size_bytes(10U)
        .set_max_files(2U)
        .set_max_total_bytes(20U);
    NX_CHECK(file_builder.build(&field).has_value());
    field = {};
    NX_CHECK(!FileLogPolicy::from_json(json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(
        !FileLogPolicy::from_json(json{{"rotation", json{{"kind", "bogus"}}}}, &field).has_value());
    field = {};
    NX_CHECK(!FileLogPolicy::from_json(json{{"max_file_size_bytes", "x"}}, &field).has_value());
    NX_CHECK(field == "max_file_size_bytes");
    field = {};
    NX_CHECK(!FileLogPolicy::from_json(json{{"max_files", "x"}}, &field).has_value());
    NX_CHECK(field == "max_files");
    field = {};
    NX_CHECK(!FileLogPolicy::from_json(json{{"max_files", 4'294'967'296ULL}}, &field).has_value());
    NX_CHECK(field == "max_files");
    field = {};
    NX_CHECK(!FileLogPolicy::from_json(json{{"max_total_bytes", "x"}}, &field).has_value());
    NX_CHECK(field == "max_total_bytes");

    nexigen::core::AppId app_id{};
    NX_CHECK(
        !nexigen::logging::detail::read_optional_app_id(json{{"app_id", 7}}, "app_id", app_id));
    NX_CHECK(!nexigen::logging::detail::read_optional_app_id(json{{"app_id", "bad id!"}}, "app_id",
                                                             app_id));
}

} // namespace

void suite_logger_options() {
    run_suite("logger_options", test_logger_options);
    run_suite("logger_config_policy_types", test_logging_config_policy_types);
    run_suite("file_sink_settings", test_file_sink_settings);
    run_suite("iceoryx2_sink_settings", test_iceoryx2_sink_settings);
    run_suite("policy_builder_json_edges", test_policy_builder_and_json_edges);
}
