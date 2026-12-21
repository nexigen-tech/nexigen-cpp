// nexigen::logging — settings vocabulary, single-file loader, env overrides and
// settings→config mapping (change simplify-settings-sources).
#include "logging_test_support.hpp"

#include <type_traits>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <unistd.h>

namespace {

void test_settings_vocabulary() {
    // SettingsSource: three layers, canonical names, JSON and formatter.
    const core::SettingsSource all[] = {
        core::SettingsSource::Local,
        core::SettingsSource::Environment,
        core::SettingsSource::Computed,
    };
    for (const core::SettingsSource source : all) {
        core::SettingsSource back = core::SettingsSource::Local;
        NX_CHECK(from_string(to_string(source), back));
        NX_CHECK(back == source);
        nlohmann::json j;
        to_json(j, source);
        NX_CHECK(j == std::string(to_string(source)));
        core::SettingsSource decoded = core::SettingsSource::Local;
        from_json(j, decoded);
        NX_CHECK(decoded == source);
        NX_CHECK(std::format("{}", source) == to_string(source));
    }
    NX_CHECK(to_string(core::SettingsSource::Local) == "local");
    NX_CHECK(to_string(core::SettingsSource::Environment) == "environment");
    NX_CHECK(to_string(core::SettingsSource::Computed) == "computed");
    NX_CHECK(to_string(std::bit_cast<core::SettingsSource>(
                 static_cast<std::underlying_type_t<core::SettingsSource>>(0x7f))) == "Unknown");
    core::SettingsSource source = core::SettingsSource::Local;
    NX_CHECK(!from_string("global", source)); // removed layer spelling
    NX_CHECK(!from_string("bogus", source));
    NX_CHECK(source == core::SettingsSource::Local);

    // SettingsPath: one file, JSON round-trip, legacy keys ignored.
    const core::SettingsPath path{"/tmp/logging.json"};
    const std::string path_text = path.to_string();
    NX_CHECK(path_text.find("/tmp/logging.json") != std::string::npos);
    NX_CHECK(to_string(path) == path_text);
    NX_CHECK(std::format("{}", path) == path_text);
    {
        nlohmann::json j;
        to_json(j, path);
        core::SettingsPath back{};
        from_json(j, back);
        NX_CHECK(back.file == path.file);
        from_json(nlohmann::json{{"global_file", "/x"}, {"local_file", "/y"}}, back);
        NX_CHECK(back.file == path.file);
        from_json(nlohmann::json{{"file", 7}}, back);
        NX_CHECK(back.file == path.file);
        from_json(nlohmann::json(42), back);
        NX_CHECK(back.file == path.file);
    }

    // SettingsDiagnostic round-trips.
    const core::SettingsDiagnostic diag{core::SettingsSource::Local, "app_name",
                                        "expected at most 63 bytes"};
    const std::string diag_text = diag.to_string();
    NX_CHECK(diag_text.find("local") != std::string::npos);
    NX_CHECK(diag_text.find("app_name") != std::string::npos);
    NX_CHECK(to_string(diag) == diag_text);
    {
        nlohmann::json j;
        to_json(j, diag);
        core::SettingsDiagnostic back{};
        from_json(j, back);
        NX_CHECK(back.source == core::SettingsSource::Local);
        NX_CHECK(back.field == "app_name");
        NX_CHECK(back.message == "expected at most 63 bytes");
        NX_CHECK(std::format("{}", diag) == diag_text);
    }

    // Settings: every presence flag, JSON and formatter.
    Settings settings{};
    settings.loaded = true;
    settings.ring_capacity_set = true;
    settings.max_threads_set = true;
    settings.message_capacity_set = true;
    settings.max_file_size_set = true;
    settings.diagnostics.push_back(diag);
    const std::string settings_text = settings.to_string();
    NX_CHECK(settings_text.find("loaded=true") != std::string::npos);
    NX_CHECK(settings_text.find("ring_capacity_set=true") != std::string::npos);
    NX_CHECK(settings_text.find("max_threads_set=true") != std::string::npos);
    NX_CHECK(settings_text.find("message_capacity_set=true") != std::string::npos);
    NX_CHECK(settings_text.find("max_file_size_set=true") != std::string::npos);
    NX_CHECK(to_string(settings) == settings_text);
    nlohmann::json settings_json;
    to_json(settings_json, settings);
    NX_CHECK(settings_json["loaded"] == true);
    NX_CHECK(settings_json["ring_capacity_set"] == true);
    NX_CHECK(settings_json["max_threads_set"] == true);
    NX_CHECK(settings_json["message_capacity_set"] == true);
    NX_CHECK(settings_json["max_file_size_set"] == true);
    NX_CHECK(!settings_json.contains("worker_thread_set"));
    NX_CHECK(!settings_json.contains("worker_cpus_set"));
    NX_CHECK(!settings_json.contains("global_loaded"));
    NX_CHECK(settings_json["diagnostics"].size() == 1U);
    NX_CHECK(std::format("{}", settings) == settings_text);
}

void test_logging_settings_loader() {
    EnvGuard level_env{"NEXIGEN_LOG_LEVEL"};
    EnvGuard dir_env{"NEXIGEN_LOG_DIR"};
    EnvGuard size_env{"NEXIGEN_LOG_MAX_FILE_SIZE_BYTES"};
    EnvGuard affinity_env{"NEXIGEN_LOG_CPU_AFFINITY"};
    EnvGuard ring_env{"NEXIGEN_LOG_RING_CAPACITY"};
    EnvGuard threads_env{"NEXIGEN_LOG_MAX_PRODUCER_THREADS"};
    EnvGuard message_env{"NEXIGEN_LOG_MESSAGE_CAPACITY"};
    level_env.clear();
    dir_env.clear();
    size_env.clear();
    affinity_env.clear();
    ring_env.clear();
    threads_env.clear();
    message_env.clear();

    // Empty path: defaults, not loaded, no diagnostics.
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{}, out).has_value());
        NX_CHECK(!out.loaded);
        NX_CHECK(!out.ring_capacity_set && !out.max_threads_set && !out.message_capacity_set);
        NX_CHECK(!out.max_file_size_set);
        NX_CHECK(out.diagnostics.empty());
        NX_CHECK(out.options.log_root_directory == "./logs");
    }

    const std::string path = unique_path("settings");

    // Valid file: every mapped field lands.
    write_text(path, R"({"log_root_directory":"/tmp/opencode/logs",)"
                     R"("initial_log_level":"warning",)"
                     R"("max_file_size_bytes":1234,)"
                     R"("flush_cpu_affinity":[1,3]})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.loaded);
        NX_CHECK(out.options.log_root_directory == "/tmp/opencode/logs");
        NX_CHECK(out.options.initial_log_level == LogLevel::Warning);
        NX_CHECK(out.options.max_file_size_bytes == 1234ULL);
        NX_CHECK(out.max_file_size_set);
        // Legacy affinity is ignored without a diagnosis.
        NX_CHECK(!out.ring_capacity_set);
        NX_CHECK(out.diagnostics.empty());
    }

    // Environment-only file size sets the presence flag.
    size_env.set("512");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{}, out).has_value());
        NX_CHECK(out.options.max_file_size_bytes == 512ULL);
        NX_CHECK(out.max_file_size_set);
    }
    size_env.clear();

    // An explicit zero counts as present and requests unlimited size.
    write_text(path, R"({"max_file_size_bytes":0})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.max_file_size_set);
        NX_CHECK(out.options.max_file_size_bytes == 0ULL);
    }

    // A rejected size is not an explicit request; the default survives.
    write_text(path, R"({"max_file_size_bytes":-1})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!out.max_file_size_set);
        NX_CHECK(out.options.max_file_size_bytes == 104857600ULL);
        NX_CHECK(out.diagnostics.size() == 1U);
        NX_CHECK(out.diagnostics[0].field == "max_file_size_bytes");
    }

    // Restore a valid file for the environment-merge block.
    write_text(path, R"({"log_root_directory":"/tmp/opencode/logs",)"
                     R"("initial_log_level":"warning",)"
                     R"("max_file_size_bytes":1234,)"
                     R"("flush_cpu_affinity":[1,3]})");

    // Environment overrides the file field by field.
    level_env.set("debug");
    size_env.set("77");
    ring_env.set("16");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.options.initial_log_level == LogLevel::Debug);
        NX_CHECK(out.options.max_file_size_bytes == 77ULL);
        NX_CHECK(out.max_file_size_set);
        NX_CHECK(out.options.log_root_directory == "/tmp/opencode/logs");
        NX_CHECK(out.ring_capacity_set);
    }
    level_env.clear();
    size_env.clear();
    ring_env.clear();

    // Explicit presence flags and explicit capacity values.
    write_text(path, R"({"spsc_ring_buffer_capacity":16,)"
                     R"("message_capacity":64,)"
                     R"("max_producer_threads":8})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.ring_capacity_set && out.message_capacity_set && out.max_threads_set);
        NX_CHECK(out.options.spsc_ring_buffer_capacity == 16U);
        NX_CHECK(out.options.message_capacity == 64U);
        NX_CHECK(out.options.max_producer_threads == 8U);
    }

    // Malformed JSON: InvalidArgument, defaults, one diagnostic.
    write_text(path, "{ not json");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(out.loaded);
        NX_CHECK(out.diagnostics.size() == 1U);
        NX_CHECK(out.diagnostics[0].source == core::SettingsSource::Local);
        NX_CHECK(out.options.log_root_directory == "./logs");
    }

    // Invalid field value: diagnostic, default kept, rest still applies.
    write_text(path, R"({"initial_log_level":"chatty",)"
                     R"("log_root_directory":"/tmp/x"})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(out.diagnostics.size() == 1U);
        NX_CHECK(out.diagnostics[0].field == "initial_log_level");
        NX_CHECK(out.options.initial_log_level == LogLevel::Info);
        NX_CHECK(out.options.log_root_directory == "/tmp/x");
    }

    // Missing file: OK, not loaded, silent.
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{unique_path("does-not-exist")}, out)
                     .has_value());
        NX_CHECK(!out.loaded);
        NX_CHECK(out.diagnostics.empty());
    }

    // A directory cannot be read: SystemError.
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{"/tmp/opencode"}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::SystemError);
        NX_CHECK(out.diagnostics.size() == 1U);
        NX_CHECK(out.diagnostics[0].message.find("could not be read") != std::string::npos);
    }

    // Environment validation: bad level and bad capacity are diagnostics.
    level_env.set("chatty");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(out.diagnostics.size() == 1U);
        NX_CHECK(out.diagnostics[0].source == core::SettingsSource::Environment);
    }
    level_env.clear();
    ring_env.set("0");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(!out.ring_capacity_set); // a rejected value is not an explicit request
        NX_CHECK(!out.diagnostics.empty());
    }
    ring_env.clear();

    size_env.set("abc");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(!out.max_file_size_set); // a rejected value is not an explicit request
        NX_CHECK(out.options.max_file_size_bytes == 104857600ULL);
        NX_CHECK(out.diagnostics.size() == 1U);
    }
    size_env.clear();

    static_cast<void>(std::remove(path.c_str()));
}

void test_logging_settings_apply() {
    Settings settings{};
    settings.options.initial_log_level = LogLevel::Warning;
    settings.options.log_root_directory = "/var/log/hil";
    settings.options.max_file_size_bytes = 4096ULL;
    settings.options.spam_protection.max_messages_per_sec_per_shard = 500U;
    settings.options.spam_protection.enable_repeat_suppression = true;
    settings.options.worker_poll_interval_us = 5000U;

    FileLoggerConfig cfg{};
    NX_CHECK(apply_to(settings, cfg).has_value());
    NX_CHECK(cfg.worker_poll_interval_us == 5000U);
    NX_CHECK(cfg.base_dir == "/var/log/hil");
    NX_CHECK(cfg.initial_level == LogLevel::Warning);
    NX_CHECK(cfg.max_file_size_bytes == 4096ULL);
    NX_CHECK(cfg.background_cpus.empty());
    NX_CHECK(!cfg.throttle.enabled);
    NX_CHECK(cfg.spam_protection.max_messages_per_sec_per_shard == 500U);
    NX_CHECK(cfg.spam_protection.enable_repeat_suppression);

    // The application layer supplies the pool; apply_to never invents one.
    cfg.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    NX_CHECK(apply_to(settings, cfg).has_value());
    NX_CHECK(cfg.background_cpus == nexigen::runtime::CpuSet::from_core_mask(0b11ULL));

    ConsoleLogger<>::Config console_cfg{};
    NX_CHECK(apply_to(settings, console_cfg).has_value());
    NX_CHECK(console_cfg.initial_level == LogLevel::Warning);
    NX_CHECK(console_cfg.worker_poll_interval_us == 5000U);
    NX_CHECK(console_cfg.spam_protection.max_messages_per_sec_per_shard == 500U);
    NX_CHECK(console_cfg.spam_protection.enable_repeat_suppression);

    // Capacity check: explicit overflow rejected, defaults ignored.
    settings.ring_capacity_set = true;
    settings.options.spsc_ring_buffer_capacity = 1024U;
    std::vector<core::SettingsDiagnostic> diagnostics;
    const Status too_big = check_capacity<128, 32, 128>(settings, &diagnostics);
    NX_CHECK(!too_big.has_value());
    NX_CHECK(too_big.error() == ErrorCode::InvalidArgument);
    NX_CHECK(diagnostics.size() == 1U);
    NX_CHECK(diagnostics.front().source == core::SettingsSource::Computed);
    NX_CHECK(diagnostics.front().message.find("1024") != std::string::npos);
    NX_CHECK(diagnostics.front().message.find("128") != std::string::npos);

    settings.ring_capacity_set = false;
    NX_CHECK((check_capacity<128, 32, 128>(settings, &diagnostics).has_value()));
    settings.options.spsc_ring_buffer_capacity = 128U;
    settings.ring_capacity_set = true;
    settings.options.max_producer_threads = 32U;
    settings.max_threads_set = true;
    NX_CHECK((check_capacity<128, 32, 128>(settings, &diagnostics).has_value()));

    // The documented defaults 128/32/128 are explicit requests here and must
    // pass for the default console and file instantiations (spec
    // logging/logger-options, scenario "Default capacities fit the default
    // logger").
    Settings defaults{};
    defaults.ring_capacity_set = true;
    defaults.options.spsc_ring_buffer_capacity = 128U;
    defaults.max_threads_set = true;
    defaults.options.max_producer_threads = 32U;
    defaults.message_capacity_set = true;
    defaults.options.message_capacity = 128U;
    NX_CHECK((check_capacity<ConsoleLogger<>::capacity(), ConsoleLogger<>::max_threads(),
                             ConsoleLogger<>::message_capacity()>(defaults)
                  .has_value()));
    NX_CHECK((check_capacity<FileLogger<>::capacity(), FileLogger<>::max_threads(),
                             FileLogger<>::message_capacity()>(defaults)
                  .has_value()));
}

void test_logging_settings_full_coverage() {
    EnvGuard level_env{"NEXIGEN_LOG_LEVEL"};
    EnvGuard dir_env{"NEXIGEN_LOG_DIR"};
    EnvGuard size_env{"NEXIGEN_LOG_MAX_FILE_SIZE_BYTES"};
    EnvGuard affinity_env{"NEXIGEN_LOG_CPU_AFFINITY"};
    EnvGuard ring_env{"NEXIGEN_LOG_RING_CAPACITY"};
    EnvGuard threads_env{"NEXIGEN_LOG_MAX_PRODUCER_THREADS"};
    level_env.clear();
    dir_env.clear();
    size_env.clear();
    affinity_env.clear();
    ring_env.clear();
    threads_env.clear();

    const std::string path = unique_path("full_settings");

    write_text(path, R"({"log_root_directory":"/tmp/full",)"
                     R"("initial_log_level":"warning","max_file_size_bytes":42,)"
                     R"("spsc_ring_buffer_capacity":64,"max_producer_threads":8,)"
                     R"("flush_cpu_affinity":[0,63],)"
                     R"("worker_poll_interval_us":250,)"
                     R"("spam_protection":{"enable_repeat_suppression":false,)"
                     R"("repeat_suppression_window_ms":10,)"
                     R"("max_messages_per_sec_per_shard":30,)"
                     R"("bypass_min_level":"error"}})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.loaded);
        NX_CHECK(out.options.log_root_directory == "/tmp/full");
        NX_CHECK(out.options.initial_log_level == LogLevel::Warning);
        NX_CHECK(out.options.max_file_size_bytes == 42ULL);
        NX_CHECK(out.options.spsc_ring_buffer_capacity == 64U);
        NX_CHECK(out.options.max_producer_threads == 8U);
        NX_CHECK(out.options.worker_poll_interval_us == 250U);
        NX_CHECK(!out.options.spam_protection.enable_repeat_suppression);
        NX_CHECK(out.options.spam_protection.repeat_suppression_window_ms == 10U);
        NX_CHECK(out.options.spam_protection.max_messages_per_sec_per_shard == 30U);
        NX_CHECK(out.options.spam_protection.bypass_min_level == LogLevel::Error);
        NX_CHECK(out.diagnostics.empty());
        NX_CHECK(std::format("{}", out) == out.to_string());
    }

    // One invalid anti-spam subfield keeps the valid sibling quota.
    write_text(path, R"({"spam_protection":{"max_messages_per_sec_per_shard":35,)"
                     R"("bypass_min_level":"chatty"}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(out.options.spam_protection.max_messages_per_sec_per_shard == 35U);
        NX_CHECK(out.options.spam_protection.bypass_min_level == LogLevel::Fatal);
        NX_CHECK(out.diagnostics.size() == 1U);
        NX_CHECK(out.diagnostics[0].field == "spam_protection.bypass_min_level");
    }

    // A negative window and a non-boolean flag each add a diagnostic while
    // the sibling fields keep their defaults.
    write_text(path, R"({"spam_protection":{"repeat_suppression_window_ms":-1,)"
                     R"("enable_repeat_suppression":"yes"}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics.size() == 2U);
    }
    // A non-object spam section and a non-object document are rejected whole.
    write_text(path, R"({"spam_protection":[]})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics.size() == 1U);
        NX_CHECK(out.diagnostics[0].field == "spam_protection");
    }
    write_text(path, R"([])");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics.size() == 1U);
    }
    // An empty or over-long root directory is rejected by the file schema.
    write_text(path, R"({"log_root_directory":""})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics.size() == 1U);
    }
    // The environment path limit is enforced with a diagnostic.
    const std::string long_dir(600, 'd');
    dir_env.set(long_dir.c_str());
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{}, out).has_value());
        NX_CHECK(!out.diagnostics.empty());
        NX_CHECK(out.diagnostics.back().field == "log_root_directory");
    }
    dir_env.clear();

    static_cast<void>(std::remove(path.c_str()));
}

void test_logging_settings_malformed_startup() {
    EnvGuard ring_env{"NEXIGEN_LOG_RING_CAPACITY"};
    EnvGuard threads_env{"NEXIGEN_LOG_MAX_PRODUCER_THREADS"};
    EnvGuard message_env{"NEXIGEN_LOG_MESSAGE_CAPACITY"};
    ring_env.clear();
    threads_env.clear();
    message_env.clear();

    const std::string path = unique_path("settings_malformed_capacity");
    // One logger covers both malformed-source blocks; re-initialization after
    // quiescence is allowed, which also keeps the test arena budget bounded.
    ConsoleLogger<> logger{};

    // 3.1: malformed file capacities are not explicit requests.
    write_text(path, R"({"spsc_ring_buffer_capacity":"abc",)"
                     R"("max_producer_threads":0,)"
                     R"("message_capacity":4294967296})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!out.ring_capacity_set && !out.max_threads_set && !out.message_capacity_set);
        NX_CHECK(out.diagnostics.size() == 3U);
        NX_CHECK((check_capacity<128, 32, 128>(out).has_value()));

        // 3.4: a default console logger still initializes from that merge.
        NX_CHECK(logger.initialize(out).has_value());
        NX_CHECK(logger.quiesce().has_value());
    }

    // 3.2: malformed environment capacities leave every flag false too.
    ring_env.set("abc");
    threads_env.set("-3");
    message_env.set("0");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!out.ring_capacity_set && !out.max_threads_set && !out.message_capacity_set);
        NX_CHECK(out.diagnostics.size() == 3U);
        NX_CHECK((check_capacity<128, 32, 128>(out).has_value()));
        NX_CHECK(out.options.spsc_ring_buffer_capacity == 128U);
        NX_CHECK(out.options.max_producer_threads == 32U);
        NX_CHECK(out.options.message_capacity == 128U);

        // Re-initialization after quiescence is allowed and still accepts the
        // environment merge.
        NX_CHECK(logger.initialize(out).has_value());
        NX_CHECK(logger.quiesce().has_value());
    }
    ring_env.clear();
    threads_env.clear();
    message_env.clear();

    // A malformed legacy worker spec is ignored rather than diagnosed: the
    // field is no longer part of the logging settings schema.
    write_text(path, R"({"worker_thread":{"policy":"bogus","cpus":[1,3]}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(status.has_value());
        NX_CHECK(out.diagnostics.empty());

        ConsoleLoggerConfig cfg{};
        cfg.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL << 5U);
        NX_CHECK(apply_to(out, cfg).has_value());
        NX_CHECK(cfg.background_cpus.contains(5U)); // previous pool kept
        NX_CHECK(cfg.background_cpus.count() == 1U);
    }

    static_cast<void>(std::remove(path.c_str()));
}

} // namespace

void suite_settings_vocabulary() {
    run_suite("settings_vocabulary", test_settings_vocabulary);
}
void suite_logging_settings_loader() {
    run_suite("logging_settings_loader", test_logging_settings_loader);
}
void suite_logging_settings_apply() {
    run_suite("logging_settings_apply", test_logging_settings_apply);
}
void suite_settings_full_coverage() {
    run_suite("settings_full_coverage", test_logging_settings_full_coverage);
}
void suite_settings_malformed_startup() {
    run_suite("settings_malformed_startup", test_logging_settings_malformed_startup);
}
