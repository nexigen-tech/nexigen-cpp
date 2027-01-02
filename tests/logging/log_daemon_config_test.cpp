// nexigen::logging — strict JSON surface of LogDaemonDraft
// (src/logging/log_daemon_config.cpp; change close-hygiene, task 2.1 follow-up).
//
// The daemon config is the one logging vocabulary whose parser is all-or-nothing:
// every known field is validated and the target is assigned only when the whole
// document is accepted. The strict cases below cover each rejection branch, and
// the round-trips pin the writer to the reader.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>

#include "../../tools/nexigen-logd/session_counters.hpp"

namespace {

using nexigen::logging::ConsoleLogDraft;
using nexigen::logging::FileLogDraft;
using nexigen::logging::ComLogDraft;
using nexigen::logging::LogDaemonDraft;
using nexigen::logging::ValidatedConsoleLoggerConfig;
using nexigen::logging::ValidatedFileLoggerConfig;
using nexigen::logging::ValidatedComLoggerConfig;
using nexigen::logging::ValidatedLogDaemonConfig;
using nexigen::logging::make_validated_console_logger_config;
using nexigen::logging::make_validated_file_logger_config;
using nexigen::logging::make_validated_com_logger_config;
using nexigen::logging::make_validated_log_daemon_config;

LogDaemonDraft sample_config() {
    LogDaemonDraft config{};
    config.service_name = "Nexigen/Test/Strict";
    config.log_directory = "/tmp/strict-logs";
    config.max_file_size_mb = 42ULL;
    config.max_archive_files = 7U;
    config.min_log_level_storage = core::LogLevel::Error;
    NX_CHECK(config.main_thread.set_name("strict-main").has_value());
    config.main_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b11ULL));
    config.batch_flush_interval_ms = 250U;
    return config;
}

void test_log_daemon_config_round_trip() {
    const LogDaemonDraft config = sample_config();

    // The writer names every documented field.
    const nlohmann::json document = config;
    NX_CHECK(document["service_name"] == "Nexigen/Test/Strict");
    NX_CHECK(document["log_directory"] == "/tmp/strict-logs");
    NX_CHECK(document["max_file_size_mb"] == 42U);
    NX_CHECK(document["max_archive_files"] == 7U);
    NX_CHECK(document["min_log_level_storage"] == "error");
    NX_CHECK(!document.contains("bg_cpu_affinity"));
    NX_CHECK(document.contains("main_thread"));
    NX_CHECK(document["main_thread"].is_object());
    NX_CHECK(document["batch_flush_interval_ms"] == 250U);
    const std::string rendered = config.to_string();
    NX_CHECK(rendered.find("service=Nexigen/Test/Strict") != std::string::npos);
    NX_CHECK(rendered.find("log_dir=/tmp/strict-logs") != std::string::npos);
    NX_CHECK(rendered.find("main_thread=ThreadSpec(") != std::string::npos);
    NX_CHECK(nexigen::logging::to_string(config) == rendered);

    // Unknown keys are ignored; both readers accept a complete document.
    nlohmann::json with_unknown = document;
    with_unknown["unknown_key"] = nlohmann::json{{"nested", true}};
    LogDaemonDraft parsed{};
    core::SettingsDiagnostic why{};
    // @scenario logging/config-json#Unknown keys are ignored
    NX_CHECK(nexigen::logging::parse_log_daemon_config(with_unknown, parsed, &why).has_value());
    NX_CHECK(why.field.empty());
    // @scenario logging/config-json#Valid document applies
    NX_CHECK(nlohmann::json(parsed) == document);

    LogDaemonDraft json_parsed{};
    nexigen::logging::from_json(with_unknown, json_parsed);
    // @scenario quality/code-structure#Previously accepted JSON is still accepted
    // @scenario logging/config-json#Unknown keys are ignored and valid documents apply
    NX_CHECK(nlohmann::json(json_parsed) == document);

    // A non-object document is ignored and leaves the target untouched.
    LogDaemonDraft ignored_target = config;
    const nlohmann::json before = ignored_target;
    core::SettingsDiagnostic ignored_why{};
    NX_CHECK(nexigen::logging::parse_log_daemon_config(nlohmann::json::array(), ignored_target,
                                                       &ignored_why)
                 .has_value());
    NX_CHECK(ignored_why.field.empty());
    // @scenario logging/config-json#Non-object document is ignored
    NX_CHECK(nlohmann::json(ignored_target) == before);

    std::printf("log_daemon_config: writer, unknown keys and non-object input\n");
}

void test_log_daemon_config_strict_rejections() {
    const LogDaemonDraft config = sample_config();

    const auto reject_case = [&config](const char* label, const nlohmann::json& document,
                                       const char* field) {
        LogDaemonDraft target = config;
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

    // @scenario logging/config-json#Malformed daemon scalar rejects the document
    reject_case("service_name type", nlohmann::json{{"service_name", 7}}, "service_name");
    reject_case("log_directory type", nlohmann::json{{"log_directory", true}}, "log_directory");
    reject_case("max_file_size_mb range", nlohmann::json{{"max_file_size_mb", -1}},
                "max_file_size_mb");
    reject_case("max_archive_files range", nlohmann::json{{"max_archive_files", 4'294'967'296ULL}},
                "max_archive_files");
    // @scenario logging/config-json#Unknown storage level rejects the document
    reject_case("storage level", nlohmann::json{{"min_log_level_storage", "chatty"}},
                "min_log_level_storage");
    // @scenario logging/config-json#Malformed CPU array rejects the document
    reject_case("cpu array", nlohmann::json{{"bg_cpu_affinity", nlohmann::json::array({0, 0})}},
                "bg_cpu_affinity");
    // @scenario logging/config-json#Malformed main thread spec rejects the document
    reject_case("main thread", nlohmann::json{{"main_thread", {{"cpus", "bad"}}}}, "main_thread");
    reject_case("flush interval range",
                nlohmann::json{{"batch_flush_interval_ms", 4'294'967'296ULL}},
                "batch_flush_interval_ms");

    std::printf("log_daemon_config: every strict rejection names its field\n");
}

void test_log_daemon_config_legacy_placement() {
    LogDaemonDraft legacy_affinity{};
    nexigen::logging::from_json(nlohmann::json{{"bg_cpu_affinity", nlohmann::json::array({1U})},
                                               {"main_thread", {{"name", "legacy-main"}}}},
                                legacy_affinity);
    NX_CHECK(legacy_affinity.main_thread.name() == "legacy-main");
    NX_CHECK(legacy_affinity.main_thread.cpus() ==
             nexigen::runtime::CpuSet::from_core_mask(1ULL << 1U));

    LogDaemonDraft explicit_over_legacy{};
    nexigen::logging::from_json(
        nlohmann::json{
            {"bg_cpu_affinity", nlohmann::json::array({0U})},
            {"main_thread", {{"name", "explicit"}, {"cpus", nlohmann::json::array({1U})}}}},
        explicit_over_legacy);
    NX_CHECK(explicit_over_legacy.main_thread.cpus() ==
             nexigen::runtime::CpuSet::from_core_mask(1ULL << 1U));
}

void test_validated_configs_and_factories() {
    static_assert(!std::is_default_constructible_v<ValidatedFileLoggerConfig>);
    static_assert(!std::is_default_constructible_v<ValidatedConsoleLoggerConfig>);
    static_assert(!std::is_default_constructible_v<ValidatedComLoggerConfig>);
    static_assert(!std::is_default_constructible_v<ValidatedLogDaemonConfig>);
    static_assert(std::is_copy_constructible_v<ValidatedFileLoggerConfig>);
    static_assert(std::is_move_constructible_v<ValidatedFileLoggerConfig>);
    static_assert(std::is_copy_assignable_v<ValidatedFileLoggerConfig>);
    static_assert(std::is_move_assignable_v<ValidatedFileLoggerConfig>);
    static_assert(!std::is_aggregate_v<ValidatedFileLoggerConfig>);
    static_assert(!std::is_aggregate_v<ValidatedConsoleLoggerConfig>);
    static_assert(!std::is_aggregate_v<ValidatedComLoggerConfig>);
    static_assert(!std::is_aggregate_v<ValidatedLogDaemonConfig>);

    // Valid file config round-trips into an immutable value with identical
    // accessors and diagnostic spelling; mutating the source DTO afterwards
    // cannot alter the validated object.
    FileLogDraft file{};
    file.app_name = "validated-app";
    file.base_dir = "/tmp/validated-file";
    file.file_name = "validated.jsonl";
    file.policy.initial_level = LogLevel::Debug;
    file.policy.worker_poll_interval_us = 42U;
    file.policy.spam_protection.enable_repeat_suppression = true;
    file.throttle = nexigen::test_support::throttle_config(true, 5ULL, 1000ULL);
    file.file.rotation = nexigen::test_support::rotation_config(RotationSchedule::Custom, 2000ULL);
    file.file.max_file_size_bytes = 4096ULL;
    file.file.max_files = 3U;
    file.file.max_total_bytes = 8192ULL;
    NX_CHECK(file.worker_thread.set_name("validated-file").has_value());
    file.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b101ULL));
    std::string_view failure{};
    const auto validated_file = make_validated_file_logger_config(file, &failure);
    NX_CHECK(validated_file.has_value());
    if (validated_file) {
        NX_CHECK(failure.empty());
        NX_CHECK(validated_file->app_name() == "validated-app");
        NX_CHECK(validated_file->base_dir() == "/tmp/validated-file");
        NX_CHECK(validated_file->file_name() == "validated.jsonl");
        NX_CHECK(validated_file->policy().initial_level() == LogLevel::Debug);
        NX_CHECK(validated_file->policy().worker_poll_interval_us() == 42U);
        NX_CHECK(validated_file->policy().spam_protection().enable_repeat_suppression());
        NX_CHECK(validated_file->throttle().enabled() == file.throttle.enabled);
        NX_CHECK(validated_file->throttle().max_records_per_window() ==
                 file.throttle.max_records_per_window);
        NX_CHECK(validated_file->throttle().window_ns() == file.throttle.window_ns);
        NX_CHECK(validated_file->file().rotation().kind() == file.file.rotation.kind);
        NX_CHECK(validated_file->file().rotation().custom_ns() == file.file.rotation.custom_ns);
        NX_CHECK(validated_file->file().max_file_size_bytes() == 4096ULL);
        NX_CHECK(validated_file->file().max_files() == 3U);
        NX_CHECK(validated_file->file().max_total_bytes() == 8192ULL);
        NX_CHECK(validated_file->worker_thread() == file.worker_thread);
        NX_CHECK(validated_file->to_string() == file.to_string());
        NX_CHECK(nexigen::logging::to_string(*validated_file) == validated_file->to_string());
        file.app_name = "mutated-source";
        file.base_dir = "/mutated";
        NX_CHECK(validated_file->app_name() == "validated-app");
        NX_CHECK(validated_file->base_dir() == "/tmp/validated-file");
    }

    // Console valid value.
    ConsoleLogDraft console{};
    console.policy.initial_level = LogLevel::Warning;
    console.policy.worker_poll_interval_us = 77U;
    NX_CHECK(console.worker_thread.set_name("val-console").has_value());
    const auto validated_console = make_validated_console_logger_config(console);
    NX_CHECK(validated_console.has_value());
    if (validated_console) {
        NX_CHECK(validated_console->policy().initial_level() == LogLevel::Warning);
        NX_CHECK(validated_console->policy().worker_poll_interval_us() == 77U);
        NX_CHECK(validated_console->worker_thread() == console.worker_thread);
        NX_CHECK(validated_console->to_string() == console.to_string());
        NX_CHECK(nexigen::logging::to_string(*validated_console) == validated_console->to_string());
    }

    // Iceoryx2 valid value (standalone mode).
    EnvGuard run_env{"NEXIGEN_RUN_ID"};
    run_env.clear();
    ComLogDraft ice{};
    ice.service_name = "Nexigen/Test/Validated";
    ice.app_id = *core::AppId::create("VALID");
    ice.policy.initial_level = LogLevel::Error;
    ice.throttle = nexigen::test_support::throttle_config(true, 2ULL, 1000ULL);
    NX_CHECK(ice.worker_thread.set_name("validated-ice").has_value());
    const auto validated_ice = make_validated_com_logger_config(ice);
    NX_CHECK(validated_ice.has_value());
    if (validated_ice) {
        NX_CHECK(validated_ice->service_name() == "Nexigen/Test/Validated");
        NX_CHECK(validated_ice->app_id() == ice.app_id);
        NX_CHECK(validated_ice->max_subscribers() ==
                 static_cast<std::uint32_t>(nexigen::logging::kLogServiceMaxSubscribers));
        NX_CHECK(validated_ice->history_size() ==
                 static_cast<std::uint32_t>(nexigen::logging::kLogServiceHistoryDepth));
        NX_CHECK(validated_ice->policy().initial_level() == LogLevel::Error);
        NX_CHECK(validated_ice->throttle().enabled() == ice.throttle.enabled);
        NX_CHECK(validated_ice->throttle().max_records_per_window() ==
                 ice.throttle.max_records_per_window);
        NX_CHECK(validated_ice->throttle().window_ns() == ice.throttle.window_ns);
        NX_CHECK(validated_ice->worker_thread() == ice.worker_thread);
        NX_CHECK(validated_ice->to_string() == ice.to_string());
        NX_CHECK(nexigen::logging::to_string(*validated_ice) == validated_ice->to_string());
    }

    // Daemon valid value and to_string spelling.
    const LogDaemonDraft daemon = sample_config();
    const auto validated_daemon = make_validated_log_daemon_config(daemon);
    NX_CHECK(validated_daemon.has_value());
    if (validated_daemon) {
        NX_CHECK(validated_daemon->service_name() == "Nexigen/Test/Strict");
        NX_CHECK(validated_daemon->log_directory() == "/tmp/strict-logs");
        NX_CHECK(validated_daemon->max_file_size_mb() == 42ULL);
        NX_CHECK(validated_daemon->max_archive_files() == 7U);
        NX_CHECK(validated_daemon->min_log_level_storage() == LogLevel::Error);
        NX_CHECK(validated_daemon->batch_flush_interval_ms() == 250U);
        NX_CHECK(validated_daemon->main_thread() == daemon.main_thread);
        NX_CHECK(validated_daemon->to_string() == daemon.to_string());
        NX_CHECK(nexigen::logging::to_string(*validated_daemon) == validated_daemon->to_string());
    }

    // Every invalid config is rejected atomically with the canonical token.
    const auto expect_file_reject = [&](const FileLogDraft& cfg, const char* token) {
        std::string_view field{};
        const auto result = make_validated_file_logger_config(cfg, &field);
        NX_CHECK(!result.has_value());
        if (!result.has_value()) {
            NX_CHECK(result.error() == ErrorCode::InvalidArgument);
        }
        NX_CHECK(field == token);
    };
    {
        FileLogDraft bad = file;
        bad.base_dir.clear();
        expect_file_reject(bad, "base_dir");
        bad = file;
        bad.file_name.clear();
        expect_file_reject(bad, "file_name");
        bad = file;
        bad.app_name = std::string(64U, 'a');
        expect_file_reject(bad, "app_name");
        bad = file;
        bad.throttle.enabled = true;
        bad.throttle.max_records_per_window = 0ULL;
        bad.throttle.window_ns = 1000ULL;
        expect_file_reject(bad, "throttle");
        bad = file;
        bad.throttle.enabled = true;
        bad.throttle.max_records_per_window = 5ULL;
        bad.throttle.window_ns = 0ULL;
        expect_file_reject(bad, "throttle");
        bad = file;
        bad.file.rotation.kind = RotationSchedule::Custom;
        bad.file.rotation.custom_ns = 0ULL;
        expect_file_reject(bad, "rotation");
        bad = file;
        bad.worker_thread.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
        expect_file_reject(bad, "worker_thread");
        // Precedence preserved: base_dir is reported before all later fields.
        bad = file;
        bad.base_dir.clear();
        bad.throttle.enabled = true;
        bad.throttle.max_records_per_window = 0ULL;
        bad.throttle.window_ns = 0ULL;
        bad.worker_thread.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
        expect_file_reject(bad, "base_dir");
    }
    {
        ConsoleLogDraft bad = console;
        bad.worker_thread.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
        std::string_view field{};
        const auto result = make_validated_console_logger_config(bad, &field);
        NX_CHECK(!result.has_value());
        NX_CHECK(field == "worker_thread");
    }
    const auto expect_ice_reject = [&](const ComLogDraft& cfg, const char* token) {
        std::string_view field{};
        const auto result = make_validated_com_logger_config(cfg, &field);
        NX_CHECK(!result.has_value());
        if (!result.has_value()) {
            NX_CHECK(result.error() == ErrorCode::InvalidArgument);
        }
        NX_CHECK(field == token);
    };
    {
        ComLogDraft bad = ice;
        bad.service_name.clear();
        expect_ice_reject(bad, "service_name");
        bad = ice;
        bad.app_id = core::AppId{};
        expect_ice_reject(bad, "app_id");
        bad = ice;
        bad.max_subscribers = 5U;
        expect_ice_reject(bad, "max_subscribers");
        bad = ice;
        bad.history_size = 5U;
        expect_ice_reject(bad, "history_size");
        bad = ice;
        bad.worker_thread.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
        expect_ice_reject(bad, "worker_thread");
        bad = ice;
        bad.throttle.enabled = true;
        bad.throttle.max_records_per_window = 0ULL;
        bad.throttle.window_ns = 0ULL;
        expect_ice_reject(bad, "throttle");
        // Precedence: service_name before app/capacity/worker/throttle.
        bad = ice;
        bad.service_name.clear();
        bad.worker_thread.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
        bad.throttle.enabled = true;
        bad.throttle.max_records_per_window = 0ULL;
        bad.throttle.window_ns = 0ULL;
        expect_ice_reject(bad, "service_name");
    }
    const auto expect_daemon_reject = [&](const LogDaemonDraft& cfg, const char* token) {
        std::string_view field{};
        const auto result = make_validated_log_daemon_config(cfg, &field);
        NX_CHECK(!result.has_value());
        if (!result.has_value()) {
            NX_CHECK(result.error() == ErrorCode::InvalidArgument);
        }
        NX_CHECK(field == token);
    };
    {
        LogDaemonDraft bad = daemon;
        bad.service_name.clear();
        expect_daemon_reject(bad, "service_name");
        bad = daemon;
        bad.log_directory = "relative/logs";
        expect_daemon_reject(bad, "log_directory");
        bad = daemon;
        bad.min_log_level_storage = static_cast<core::LogLevel>(99);
        expect_daemon_reject(bad, "min_log_level_storage");
        bad = daemon;
        bad.main_thread.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(7));
        expect_daemon_reject(bad, "main_thread");
    }
    // @scenario logging/validated-config#Validated types are declared in existing owner headers
    // @scenario logging/validated-config#Validated types expose no public data members
    // @scenario logging/validated-config#Factories validate complete configs
    // @scenario logging/validated-config#Factories reject every invalid config atomically
    // @scenario logging/validated-config#Validated values are immutable and movable
    // @scenario logging/validated-config#One validation unit defines all invariants
    // @scenario logging/validated-config#LogDaemon validates before startup
    std::printf("log_daemon_config: validated types and factory equivalence\n");
}

void test_iceoryx2_config_copy_move_and_compiled_helpers() {
    using Builder = ValidatedComLoggerConfig::Builder;
    Builder base;
    base.set_service_name("Nexigen/Test/CopyMove")
        .set_app_id(core::AppId::from_literal("CPMV"))
        .set_max_subscribers(4U)
        .set_history_size(4U)
        .set_policy(LoggerPolicyConfig{})
        .set_throttle(ThrottleConfig{})
        .set_worker_thread(nexigen::runtime::ThreadSpec{});

    Builder copied(base);
    Builder assigned;
    assigned = base;
    Builder moved(std::move(copied));
    assigned = std::move(moved);
    Builder moved_from_source = std::move(copied);
    Builder copied_from_moved(copied);
    assigned = copied;
    const auto built = assigned.build();
    NX_CHECK(built.has_value());
    if (!built.has_value()) {
        return;
    }
    const auto config = *built;
    auto copy_clone = config;
    auto copy_target = copied_from_moved.build();
    NX_CHECK(copy_target.has_value());
    if (copy_target.has_value()) {
        *copy_target = config;
    }
    auto moved_clone = std::move(copy_clone);
    if (copy_target.has_value()) {
        copy_clone = std::move(*copy_target);
    }
    ValidatedComLoggerConfig from_moved(std::move(config));
    auto copy_of_moved = from_moved;
    auto moved_again = std::move(from_moved);
    auto copy_from_moved = from_moved;
    (void)copy_of_moved;
    (void)moved_again;
    (void)copy_from_moved;
    (void)moved_from_source;

    using namespace nexigen::logging::detail;
    NX_CHECK(com_initial_level(moved_clone) == moved_clone.policy().initial_level());
    NX_CHECK(com_poll_interval_us(moved_clone) == moved_clone.policy().worker_poll_interval_us());
    NX_CHECK(com_spam_protection(moved_clone).to_string() ==
             moved_clone.policy().spam_protection().to_string());
    NX_CHECK(com_throttle(moved_clone).to_string() == moved_clone.throttle().to_string());
    nexigen::logging::Settings settings{};
    NX_CHECK(check_com_capacity(settings, 128U, 32U, 128U).has_value());

    std::string_view field{};
    const auto bad_throttle = ValidatedComLoggerConfig::from_json(
        nlohmann::json{
            {"service_name", "Nexigen/Test/Bad"},
            {"app_id", "RLOG"},
            {"throttle", {{"enabled", true}, {"max_records_per_window", 0}, {"window_ns", 0}}}},
        &field);
    NX_CHECK(!bad_throttle.has_value());
}

void test_daemon_skipped_lines_keep_clean_status() {
    nexigen::logd::SessionCounters clean{};
    NX_CHECK(clean.storage_errors == 0U);
    NX_CHECK(clean.skipped_lines == 0U);
    NX_CHECK(clean.exit_status() == 0);

    nexigen::logd::SessionCounters skipped{};
    skipped.on_skipped_line();
    skipped.on_skipped_line();
    // @scenario logging/log-daemon#Skipped lines alone keep the clean status
    NX_CHECK(skipped.skipped_lines == 2U);
    NX_CHECK(skipped.storage_errors == 0U);
    NX_CHECK(skipped.exit_status() == 0);

    nexigen::logd::SessionCounters failed{};
    failed.on_storage_failure();
    NX_CHECK(failed.storage_errors == 1U);
    NX_CHECK(failed.exit_status() != 0);
}

} // namespace

void suite_log_daemon_config() {
    run_suite("log_daemon_config", test_log_daemon_config_round_trip);
    run_suite("log_daemon_config_strict", test_log_daemon_config_strict_rejections);
    run_suite("log_daemon_config_legacy", test_log_daemon_config_legacy_placement);
    run_suite("log_daemon_config_validated", test_validated_configs_and_factories);
    run_suite("log_daemon_config_iceoryx2_move",
              test_iceoryx2_config_copy_move_and_compiled_helpers);
    run_suite("log_daemon_skipped_status", test_daemon_skipped_lines_keep_clean_status);
}
