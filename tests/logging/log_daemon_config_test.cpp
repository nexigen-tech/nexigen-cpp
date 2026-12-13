// nexigen::logging — strict JSON surface of LogDaemonConfig
// (src/logging/log_daemon_config.cpp; change close-hygiene, task 2.1 follow-up).
//
// The daemon config is the one logging vocabulary whose parser is all-or-nothing:
// every known field is validated and the target is assigned only when the whole
// document is accepted. The strict cases below cover each rejection branch, and
// the round-trips pin the writer to the reader.

#include "logging_test_support.hpp"

#include <nexigen/logging/log_daemon_config.hpp>

namespace {

using nexigen::logging::LogDaemonConfig;

LogDaemonConfig sample_config() {
    LogDaemonConfig config{};
    config.service_name = "Nexigen/Test/Strict";
    config.log_directory = "/tmp/strict-logs";
    config.max_file_size_mb = 42ULL;
    config.max_archive_files = 7U;
    config.min_log_level_storage = core::LogLevel::Error;
    config.bg_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    NX_CHECK(config.main_thread.set_name("strict-main").has_value());
    config.batch_flush_interval_ms = 250U;
    return config;
}

void test_log_daemon_config_round_trip() {
    const LogDaemonConfig config = sample_config();

    // The writer names every documented field.
    const nlohmann::json document = config;
    NX_CHECK(document["service_name"] == "Nexigen/Test/Strict");
    NX_CHECK(document["log_directory"] == "/tmp/strict-logs");
    NX_CHECK(document["max_file_size_mb"] == 42U);
    NX_CHECK(document["max_archive_files"] == 7U);
    NX_CHECK(document["min_log_level_storage"] == "error");
    NX_CHECK(document["bg_cpu_affinity"].is_array());
    NX_CHECK(document.contains("main_thread"));
    NX_CHECK(document["batch_flush_interval_ms"] == 250U);

    // Unknown keys are ignored; both readers accept a complete document.
    nlohmann::json with_unknown = document;
    with_unknown["unknown_key"] = nlohmann::json{{"nested", true}};
    LogDaemonConfig parsed{};
    core::SettingsDiagnostic why{};
    NX_CHECK(nexigen::logging::parse_log_daemon_config(with_unknown, parsed, &why).has_value());
    NX_CHECK(why.field.empty());
    NX_CHECK(nlohmann::json(parsed) == document);

    LogDaemonConfig json_parsed{};
    nexigen::logging::from_json(with_unknown, json_parsed);
    NX_CHECK(nlohmann::json(json_parsed) == document);

    // A non-object document is ignored and leaves the target untouched.
    LogDaemonConfig ignored_target = config;
    const nlohmann::json before = ignored_target;
    core::SettingsDiagnostic ignored_why{};
    NX_CHECK(nexigen::logging::parse_log_daemon_config(nlohmann::json::array(), ignored_target,
                                                       &ignored_why)
                 .has_value());
    NX_CHECK(ignored_why.field.empty());
    NX_CHECK(nlohmann::json(ignored_target) == before);

    std::printf("log_daemon_config: writer, unknown keys and non-object input\n");
}

void test_log_daemon_config_strict_rejections() {
    const LogDaemonConfig config = sample_config();

    const auto reject_case = [&config](const char* label, const nlohmann::json& document,
                                       const char* field) {
        LogDaemonConfig target = config;
        const nlohmann::json before = target;
        core::SettingsDiagnostic why{};
        const core::Status status =
            nexigen::logging::parse_log_daemon_config(document, target, &why);
        NX_CHECK(!status.has_value());
        if (status.has_value()) {
            std::printf("log_daemon_config: %s was accepted\n", label);
            return;
        }
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(why.source == core::SettingsSource::Local);
        NX_CHECK(std::string_view(why.field) == field);
        NX_CHECK(!why.message.empty());
        // All-or-nothing: a rejected document leaves the target untouched.
        NX_CHECK(nlohmann::json(target) == before);
    };

    reject_case("service_name type", nlohmann::json{{"service_name", 7}}, "service_name");
    reject_case("log_directory type", nlohmann::json{{"log_directory", true}}, "log_directory");
    reject_case("max_file_size_mb range", nlohmann::json{{"max_file_size_mb", -1}},
                "max_file_size_mb");
    reject_case("max_archive_files range", nlohmann::json{{"max_archive_files", 4'294'967'296ULL}},
                "max_archive_files");
    reject_case("storage level", nlohmann::json{{"min_log_level_storage", "chatty"}},
                "min_log_level_storage");
    reject_case("cpu array", nlohmann::json{{"bg_cpu_affinity", nlohmann::json::array({0, 0})}},
                "bg_cpu_affinity");
    reject_case("main thread", nlohmann::json{{"main_thread", {{"cpus", "bad"}}}}, "main_thread");
    reject_case("flush interval range",
                nlohmann::json{{"batch_flush_interval_ms", 4'294'967'296ULL}},
                "batch_flush_interval_ms");

    std::printf("log_daemon_config: every strict rejection names its field\n");
}

} // namespace

void suite_log_daemon_config() {
    run_suite("log_daemon_config", test_log_daemon_config_round_trip);
    run_suite("log_daemon_config_strict", test_log_daemon_config_strict_rejections);
}
