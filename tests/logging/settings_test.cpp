// nexigen::logging — settings vocabulary, single-file loader, env overrides and
// settings→config mapping (change simplify-settings-sources; suite-platform-
// orchestration nested sinks).
#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

#include <nexigen/logging/com_logger.hpp>
#include "../support/schema_example.hpp"

#include <type_traits>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <unistd.h>

namespace {

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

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
    // @scenario logging/logging-settings#Diagnostic renders its source and field
    NX_CHECK(diag_text.find("local") != std::string::npos);
    NX_CHECK(diag_text.find("app_name") != std::string::npos);
    NX_CHECK(diag_text.find("expected at most 63 bytes") != std::string::npos);
    NX_CHECK(to_string(diag) == diag_text);
    {
        nlohmann::json j;
        to_json(j, diag);
        core::SettingsDiagnostic back{};
        // @scenario logging/logging-settings#Diagnostic JSON round-trips
        from_json(j, back);
        NX_CHECK(back.source == core::SettingsSource::Local);
        NX_CHECK(back.field == "app_name");
        NX_CHECK(back.message == "expected at most 63 bytes");
        NX_CHECK(std::format("{}", diag) == diag_text);
    }

    // Settings: every presence flag, nested sinks, JSON and formatter.
    Settings settings{};
    settings = settings.with_loaded(true);
    settings = settings.with_ring_capacity_set(true);
    settings = settings.with_max_threads_set(true);
    settings = settings.with_message_capacity_set(true);
    settings = settings.with_max_file_size_set(true);
    settings =
        settings.with_sinks(settings.sinks().with_file(FileSinkSettings{"/var/log/hil", 4096ULL}));
    {
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = "Nexigen/Log/nexigen";
        settings = settings.with_sinks(settings.sinks().with_com(iceoryx2));
    }
    {
        auto diagnostics = settings.diagnostics();
        diagnostics.push_back(diag);
        settings = settings.with_diagnostics(std::move(diagnostics));
    }
    const std::string settings_text = settings.to_string();
    // @scenario logging/logging-settings#Settings render every presence flag
    NX_CHECK(settings_text.find("loaded=true") != std::string::npos);
    NX_CHECK(settings_text.find("ring_capacity_set=true") != std::string::npos);
    NX_CHECK(settings_text.find("max_threads_set=true") != std::string::npos);
    NX_CHECK(settings_text.find("message_capacity_set=true") != std::string::npos);
    NX_CHECK(settings_text.find("max_file_size_set=true") != std::string::npos);
    NX_CHECK(settings_text.find("sinks=") != std::string::npos);
    NX_CHECK(settings_text.find("Nexigen/Log/nexigen") != std::string::npos);
    NX_CHECK(to_string(settings) == settings_text);
    nlohmann::json settings_json;
    to_json(settings_json, settings);
    {
        const nlohmann::json golden =
            load_schema_example("logging-config/valid/with-file-sink.json");
        NX_CHECK(!golden.is_discarded());
        NX_CHECK(schema_shape_matches(settings_json, golden));
    }
    NX_CHECK(settings_json["loaded"] == true);
    NX_CHECK(settings_json["ring_capacity_set"] == true);
    NX_CHECK(settings_json["max_threads_set"] == true);
    NX_CHECK(settings_json["message_capacity_set"] == true);
    NX_CHECK(settings_json["max_file_size_set"] == true);
    NX_CHECK(!settings_json.contains("worker_thread_set"));
    NX_CHECK(!settings_json.contains("worker_cpus_set"));
    NX_CHECK(!settings_json.contains("global_loaded"));
    NX_CHECK(!settings_json.contains("log_root_directory"));
    NX_CHECK(!settings_json.contains("sink"));
    // @scenario logging/logging-settings#Sink configuration is serialized canonically
    NX_CHECK(settings_json["sinks"]["com"]["service_name"] == "Nexigen/Log/nexigen");
    NX_CHECK(settings_json["sinks"]["file"]["log_root_directory"] == "/var/log/hil");
    NX_CHECK(settings_json["sinks"]["file"]["max_file_size_bytes"] == 4096ULL);
    NX_CHECK(settings_json["diagnostics"].size() == 1U);
    // @scenario logging/logging-settings#Settings format through std::format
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

    // Empty path: defaults, not loaded, no diagnostics, both sinks unconfigured
    // except the iceoryx2 defaults.
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{}, out).has_value());
        NX_CHECK(!out.loaded());
        // @scenario logging/logging-settings#Default message capacity is not flagged
        NX_CHECK(!out.ring_capacity_set() && !out.max_threads_set() && !out.message_capacity_set());
        NX_CHECK(!out.max_file_size_set());
        NX_CHECK(out.diagnostics().empty());
        // @scenario logging/logging-settings#Empty path yields defaults
        NX_CHECK(!out.sinks().file().has_value());
        NX_CHECK(out.sinks().com().service_name.empty());
        // @scenario logging/logging-settings#Absent everywhere keeps default
        NX_CHECK(out.options().max_producer_threads() == LoggerOptions{}.max_producer_threads());
    }

    const std::string path = unique_path("settings");

    // Nested sink sections: provider options at top level, sinks.file and
    // sinks.iceoryx2 nested.
    write_text(path,
               R"({"initial_log_level":"warning",)"
               R"("sinks":{"file":{"log_root_directory":"/tmp/opencode/logs",)"
               R"("max_file_size_bytes":1234},)"
               R"("com":{"service_name":"Nexigen/Log/nexigen",)"
               R"("throttle":{"enabled":true,"max_records_per_window":5,"window_ns":100}}}})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        // @scenario logging/logging-settings#Provider options remain top-level
        // @scenario logging/logging-settings#Caller supplies the path
        NX_CHECK(out.loaded());
        NX_CHECK(out.options().initial_log_level() == LogLevel::Warning);
        // @scenario logging/logging-settings#File sink settings are nested
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->log_root_directory == "/tmp/opencode/logs");
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 1234ULL);
        // @scenario logging/logging-settings#COM sink settings are nested
        NX_CHECK(out.sinks().com().service_name == "Nexigen/Log/nexigen");
        NX_CHECK(out.sinks().com().throttle.enabled());
        NX_CHECK(out.sinks().com().throttle.max_records_per_window() == 5ULL);
        NX_CHECK(out.sinks().com().throttle.window_ns() == 100ULL);
        // @scenario logging/logging-settings#Unset variables do not erase file values
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 1234ULL);
        // @scenario logging/logging-settings#Explicit file size is flagged
        NX_CHECK(out.max_file_size_set());
        NX_CHECK(!out.ring_capacity_set());
        NX_CHECK(out.diagnostics().empty());
    }

    // Missing sinks object is valid and keeps every sink default.
    write_text(path, R"({"initial_log_level":"warning","max_producer_threads":8})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        // @scenario logging/logging-settings#Missing sink section is valid
        NX_CHECK(out.diagnostics().empty());
        NX_CHECK(!out.sinks().file().has_value());
        NX_CHECK(out.sinks().com().service_name.empty());
        NX_CHECK(!out.sinks().com().throttle.enabled());
    }

    // COM-only profile loads without a file sink.
    write_text(path, R"({"sinks":{"com":{"service_name":"Nexigen/custom/Log"}}})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        // @scenario logging/logging-settings#COM-only profile loads
        NX_CHECK(!out.sinks().file().has_value());
        NX_CHECK(out.sinks().com().service_name == "Nexigen/custom/Log");
        NX_CHECK(out.diagnostics().empty());
    }

    // Invalid COM field keeps siblings and records a nested field name.
    write_text(path, R"({"sinks":{"com":{"service_name":"Nexigen/Log/ok",)"
                     R"("throttle":{"enabled":"not-bool"}}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // @scenario logging/logging-settings#Invalid COM field keeps siblings
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(out.sinks().com().service_name == "Nexigen/Log/ok");
        NX_CHECK(!out.sinks().com().throttle.enabled());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.com.throttle.enabled");
    }

    // Identity and capacity keys inside sinks.iceoryx2 are unknown and ignored.
    write_text(path, R"({"sinks":{"com":{"service_name":"Nexigen/Log/ok",)"
                     R"("app_id":"NOPE","max_subscribers":2,"history_size":3}}})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        // @scenario logging/logging-settings#Identity and capacity fields are not sink settings
        NX_CHECK(out.diagnostics().empty());
        NX_CHECK(out.sinks().com().service_name == "Nexigen/Log/ok");
    }

    // Retired flat file fields are diagnosed and ignored, not aliases.
    write_text(path, R"({"log_root_directory":"/tmp/legacy",)"
                     R"("max_file_size_bytes":512})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // @scenario logging/logging-settings#Retired flat fields are rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!out.sinks().file().has_value());
        // @scenario logging/logging-settings#Legacy flat file size is flagged
        NX_CHECK(!out.max_file_size_set());
        NX_CHECK(out.diagnostics().size() == 2U);
        NX_CHECK(out.diagnostics()[0].field == "log_root_directory");
        NX_CHECK(out.diagnostics()[0].message.find("sinks.file.log_root_directory") !=
                 std::string::npos);
        NX_CHECK(out.diagnostics()[1].field == "max_file_size_bytes");
        NX_CHECK(out.diagnostics()[1].message.find("sinks.file.max_file_size_bytes") !=
                 std::string::npos);
    }

    // Nested field wins while the retired flat field is diagnosed.
    write_text(path, R"({"log_root_directory":"/tmp/legacy",)"
                     R"("sinks":{"file":{"log_root_directory":"/tmp/nested"}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // clang-format off
        // @scenario logging/logging-settings#Nested file sink wins while retired flat field is rejected
        // clang-format on
        NX_CHECK(!status.has_value());
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->log_root_directory == "/tmp/nested");
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "log_root_directory");
        NX_CHECK(out.diagnostics()[0].message.find("sinks.file.log_root_directory") !=
                 std::string::npos);
    }

    // A retired generated sink object is diagnosed and ignored.
    write_text(path, R"({"sink":{"path":"app.jsonl","append":true}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // @scenario logging/logging-settings#Retired legacy sink object is rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(!out.sinks().file().has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sink");
        NX_CHECK(out.diagnostics()[0].message.find("sinks.file") != std::string::npos);
    }
    write_text(path, R"({"sink":5})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(!out.sinks().file().has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sink");
        NX_CHECK(out.diagnostics()[0].message.find("expected a JSON object") != std::string::npos);
    }

    // Environment-only file size engages the file sink and sets the flag.
    size_env.set("512");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{}, out).has_value());
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 512ULL);
        // @scenario logging/logging-settings#Environment file size is flagged
        NX_CHECK(out.max_file_size_set());
    }
    size_env.clear();

    dir_env.set("/tmp/env-logs");
    level_env.set("warning");
    size_env.set("4096");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        // @scenario logging/logging-settings#Environment-only fields apply with loaded false
        NX_CHECK(status.has_value());
        NX_CHECK(!out.loaded());
        NX_CHECK(out.options().initial_log_level() == LogLevel::Warning);
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->log_root_directory == "/tmp/env-logs");
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 4096ULL);
        NX_CHECK(out.max_file_size_set());
    }
    level_env.clear();
    size_env.clear();
    dir_env.clear();

    // An explicit zero counts as present and requests unlimited size.
    write_text(path, R"({"sinks":{"file":{"max_file_size_bytes":0}}})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        // @scenario logging/logging-settings#Explicit zero is flagged
        NX_CHECK(out.max_file_size_set());
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 0ULL);
    }

    // A rejected size is not an explicit request; the default survives.
    write_text(path, R"({"sinks":{"file":{"max_file_size_bytes":-1}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // @scenario logging/logging-settings#Malformed file size is not an explicit request
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        // @scenario logging/logging-settings#Rejected or absent file size is not flagged
        NX_CHECK(!out.max_file_size_set());
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 104857600ULL);
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.file.max_file_size_bytes");
    }

    write_text(path, R"({"initial_log_level":"warning",)"
                     R"("sinks":{"file":{"max_file_size_bytes":-1}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // @scenario logging/logging-settings#Failure status keeps valid fields
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(out.options().initial_log_level() == LogLevel::Warning);
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 104857600ULL);
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.file.max_file_size_bytes");
    }

    // Restore a valid file for the environment-merge block.
    write_text(path, R"({"initial_log_level":"warning",)"
                     R"("sinks":{"file":{"log_root_directory":"/tmp/opencode/logs",)"
                     R"("max_file_size_bytes":1234}}})");

    // Environment overrides the file field by field.
    level_env.set("debug");
    size_env.set("77");
    ring_env.set("16");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        // @scenario logging/logging-settings#Environment overrides the file
        NX_CHECK(out.options().initial_log_level() == LogLevel::Debug);
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 77ULL);
        NX_CHECK(out.max_file_size_set());
        // @scenario logging/logging-settings#Absent environment keeps the file value
        NX_CHECK(out.sinks().file()->log_root_directory == "/tmp/opencode/logs");
        NX_CHECK(out.ring_capacity_set());
    }
    {
        // File-only mode ignores every environment overlay while keeping the
        // file values and diagnostics untouched.
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out, false).has_value());
        NX_CHECK(out.options().initial_log_level() == LogLevel::Warning);
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 1234ULL);
        NX_CHECK(out.max_file_size_set());
        NX_CHECK(!out.ring_capacity_set());
        NX_CHECK(out.diagnostics().empty());
    }
    level_env.clear();
    size_env.clear();
    ring_env.clear();

    level_env.set("debug");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{}, out).has_value());
        // @scenario logging/logging-settings#Level override parses enum names
        NX_CHECK(out.options().initial_log_level() == LogLevel::Debug);
    }
    level_env.clear();

    // Explicit presence flags and explicit capacity values.
    write_text(path, R"({"spsc_ring_buffer_capacity":16,)"
                     R"("message_capacity":64,)"
                     R"("max_producer_threads":8})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        // @scenario logging/logging-settings#Explicit message capacity is flagged
        NX_CHECK(out.ring_capacity_set() && out.message_capacity_set() && out.max_threads_set());
        NX_CHECK(out.options().spsc_ring_buffer_capacity() == 16U);
        NX_CHECK(out.options().message_capacity() == 64U);
        NX_CHECK(out.options().max_producer_threads() == 8U);
    }

    message_env.set("256");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{}, out).has_value());
        // @scenario logging/logging-settings#Message capacity override parses a positive integer
        NX_CHECK(out.message_capacity_set());
        NX_CHECK(out.options().message_capacity() == 256U);
    }
    message_env.clear();

    // Malformed JSON: InvalidArgument, defaults, one diagnostic.
    write_text(path, "{ not json");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // @scenario logging/logging-settings#Malformed JSON is reported but does not stop the load
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(out.loaded());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].source == core::SettingsSource::Local);
        NX_CHECK(!out.diagnostics()[0].message.empty());
        NX_CHECK(!out.sinks().file().has_value());
    }

    // Invalid field value: diagnostic, default kept, rest still applies.
    write_text(path, R"({"initial_log_level":"chatty",)"
                     R"("sinks":{"file":{"log_root_directory":"/tmp/x"}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        // @scenario logging/logging-settings#Invalid enum value keeps the previous value
        // @scenario logging/config-json#Settings overrides stay best effort
        NX_CHECK(!status.has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "initial_log_level");
        NX_CHECK(out.options().initial_log_level() == LogLevel::Info);
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->log_root_directory == "/tmp/x");
    }

    // Missing file: OK, not loaded, silent.
    {
        Settings out{};
        // @scenario logging/logging-settings#Missing source is not a failure
        NX_CHECK(load_logging_settings(core::SettingsPath{unique_path("does-not-exist")}, out)
                     .has_value());
        NX_CHECK(!out.loaded());
        // @scenario logging/logging-settings#Missing files produce no diagnostics
        NX_CHECK(out.diagnostics().empty());
    }

    // A directory cannot be read: SystemError.
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{"/tmp/opencode"}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::SystemError);
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].message.find("could not be read") != std::string::npos);
    }

    // Environment validation: bad level and bad capacity are diagnostics.
    level_env.set("chatty");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].source == core::SettingsSource::Environment);
    }
    {
        // File-only mode skips environment diagnostics as well.
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out, false);
        NX_CHECK(status.has_value());
        NX_CHECK(out.options().initial_log_level() == LogLevel::Info);
        NX_CHECK(out.diagnostics().empty());
    }
    level_env.clear();
    ring_env.set("0");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(!out.ring_capacity_set()); // a rejected value is not an explicit request
        NX_CHECK(!out.diagnostics().empty());
    }
    ring_env.clear();

    size_env.set("abc");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(!out.max_file_size_set()); // a rejected value is not an explicit request
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 104857600ULL);
        NX_CHECK(out.diagnostics().size() == 1U);
    }
    size_env.clear();

    static_cast<void>(std::remove(path.c_str()));
}

// @scenario logging/config-api#Settings mapping behavior is unchanged

// @scenario quality/config-api-retirement#Settings mapping produces validated configs directly
void test_logging_settings_apply() {
    // @scenario logging/validated-config#Settings mapping produces validated configs
    Settings settings{};
    settings = settings.with_options(
        settings.options()
            .with_initial_log_level(LogLevel::Warning)
            .with_spam_protection(settings.options()
                                      .spam_protection()
                                      .with_max_messages_per_sec_per_shard(500U)
                                      .with_enable_repeat_suppression(true))
            .with_worker_poll_interval_us(5000U));
    settings =
        settings.with_sinks(settings.sinks().with_file(FileSinkSettings{"/var/log/hil", 4096ULL}));
    {
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = "Nexigen/Log/hil";
        iceoryx2.throttle = nexigen::test_support::throttle_config(true, 10ULL, 1000ULL);
        settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
    }

    FileLogDraft cfg{};
    NX_CHECK(apply_to(settings, cfg).has_value());
    // @scenario logging/logging-settings#File config receives every mapped field
    // @scenario logging/logger-options#Poll interval is applied by the loggers
    NX_CHECK(cfg.policy.worker_poll_interval_us == 5000U);
    NX_CHECK(cfg.base_dir == "/var/log/hil");
    NX_CHECK(cfg.policy.initial_level == LogLevel::Warning);
    NX_CHECK(cfg.file.max_file_size_bytes == 4096ULL);
    // @scenario logging/logging-settings#Empty affinity means OS placement
    NX_CHECK(cfg.worker_thread.cpus().empty());
    // @scenario logging/logging-settings#Settings do not synthesize the file throttle
    NX_CHECK(!cfg.throttle.enabled);
    NX_CHECK(cfg.policy.spam_protection.max_messages_per_sec_per_shard == 500U);
    NX_CHECK(cfg.policy.spam_protection.enable_repeat_suppression);
    NX_CHECK(nexigen::logging::make_validated_file_logger_config(cfg).has_value());

    // The application layer supplies the pool; apply_to never invents one.
    cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b11ULL));
    NX_CHECK(apply_to(settings, cfg).has_value());
    NX_CHECK(cfg.worker_thread.cpus() == nexigen::runtime::CpuSet::from_core_mask(0b11ULL));

    ConsoleLogDraft console_cfg{};
    NX_CHECK(apply_to(settings, console_cfg).has_value());
    // @scenario logging/logging-settings#Console config receives the poll interval
    NX_CHECK(console_cfg.policy.initial_level == LogLevel::Warning);
    NX_CHECK(console_cfg.policy.worker_poll_interval_us == 5000U);
    NX_CHECK(console_cfg.policy.spam_protection.max_messages_per_sec_per_shard == 500U);
    NX_CHECK(console_cfg.policy.spam_protection.enable_repeat_suppression);
    NX_CHECK(nexigen::logging::make_validated_console_logger_config(console_cfg).has_value());

    // Invalid file root directories reject the mapping without touching the target.
    {
        Settings bad = settings;
        FileLogDraft bad_cfg{};
        bad = bad.with_sinks(bad.sinks().with_file(FileSinkSettings{std::string{}}));
        NX_CHECK(!apply_to(bad, bad_cfg).has_value());
        bad = bad.with_sinks(bad.sinks().with_file(FileSinkSettings{std::string(512, 'x')}));
        NX_CHECK(!apply_to(bad, bad_cfg).has_value());
        std::string nul_root = "/tmp/x";
        nul_root.push_back('\0');
        nul_root += "y";
        bad = bad.with_sinks(bad.sinks().with_file(FileSinkSettings{nul_root}));
        NX_CHECK(!apply_to(bad, bad_cfg).has_value());
    }

    ComLogDraft iceoryx2_cfg{};
    iceoryx2_cfg.app_id = core::AppId::from_literal("POLICY");
    NX_CHECK(apply_to(settings, iceoryx2_cfg).has_value());
    NX_CHECK(iceoryx2_cfg.policy.initial_level == LogLevel::Warning);
    NX_CHECK(iceoryx2_cfg.policy.worker_poll_interval_us == 5000U);
    NX_CHECK(iceoryx2_cfg.policy.spam_protection.max_messages_per_sec_per_shard == 500U);
    NX_CHECK(iceoryx2_cfg.service_name == "Nexigen/Log/hil");
    NX_CHECK(iceoryx2_cfg.throttle.enabled);
    NX_CHECK(iceoryx2_cfg.throttle.max_records_per_window == 10ULL);
    NX_CHECK(iceoryx2_cfg.app_id.text() == "POLICY");
    NX_CHECK(nexigen::logging::make_validated_com_logger_config(iceoryx2_cfg).has_value());

    Settings absent{};
    FileLogDraft absent_cfg{};
    NX_CHECK(!apply_to(absent, absent_cfg).has_value());
    ConsoleLogDraft absent_console{};
    NX_CHECK(apply_to(absent, absent_console).has_value());
    const SpamProtectionConfig default_policy{};
    // @scenario logging/logging-settings#Absent anti-spam settings keep the default policy
    NX_CHECK(absent_console.policy.spam_protection.enable_repeat_suppression ==
             default_policy.enable_repeat_suppression());
    NX_CHECK(absent_console.policy.spam_protection.max_messages_per_sec_per_shard ==
             default_policy.max_messages_per_sec_per_shard());
    NX_CHECK(absent_console.policy.spam_protection.bypass_min_level ==
             default_policy.bypass_min_level());

    // Capacity check: explicit overflow rejected, defaults ignored.
    settings = settings.with_ring_capacity_set(true);
    settings = settings.with_options(settings.options().with_spsc_ring_buffer_capacity(1024U));
    std::vector<core::SettingsDiagnostic> diagnostics;
    const Status too_big = check_capacity<128, 32, 128>(settings, &diagnostics);
    // @scenario logging/logging-settings#Excess explicit ring capacity is rejected
    NX_CHECK(!too_big.has_value());
    NX_CHECK(too_big.error() == ErrorCode::InvalidArgument);
    NX_CHECK(diagnostics.size() == 1U);
    NX_CHECK(diagnostics.front().source == core::SettingsSource::Computed);
    NX_CHECK(diagnostics.front().message.find("1024") != std::string::npos);
    NX_CHECK(diagnostics.front().message.find("128") != std::string::npos);

    settings = settings.with_ring_capacity_set(false);
    settings = settings.with_message_capacity_set(true);
    settings = settings.with_options(settings.options().with_message_capacity(1024U));
    diagnostics.clear();
    const Status too_big_message = check_capacity<128, 32, 128>(settings, &diagnostics);
    // @scenario logging/logging-settings#Excess explicit message capacity is rejected
    NX_CHECK(!too_big_message.has_value());
    NX_CHECK(too_big_message.error() == ErrorCode::InvalidArgument);
    NX_CHECK(diagnostics.size() == 1U);
    NX_CHECK(diagnostics.front().message.find("1024") != std::string::npos);
    NX_CHECK(diagnostics.front().message.find("128") != std::string::npos);
    settings = settings.with_message_capacity_set(false);

    NX_CHECK((check_capacity<128, 32, 128>(settings, &diagnostics).has_value()));
    Settings untouched{};
    // @scenario logging/logging-settings#Default capacities do not reject a smaller logger
    NX_CHECK((check_capacity<64, 16, 64>(untouched).has_value()));
    settings = settings.with_options(settings.options().with_spsc_ring_buffer_capacity(128U));
    settings = settings.with_ring_capacity_set(true);
    settings = settings.with_options(settings.options().with_max_producer_threads(32U));
    settings = settings.with_max_threads_set(true);
    NX_CHECK((check_capacity<128, 32, 128>(settings, &diagnostics).has_value()));

    Settings fitting{};
    fitting = fitting.with_ring_capacity_set(true);
    fitting = fitting.with_options(fitting.options().with_spsc_ring_buffer_capacity(64U));
    fitting = fitting.with_max_threads_set(true);
    fitting = fitting.with_options(fitting.options().with_max_producer_threads(8U));
    fitting = fitting.with_message_capacity_set(true);
    fitting = fitting.with_options(fitting.options().with_message_capacity(64U));
    // @scenario logging/logging-settings#Fitting explicit capacities pass
    NX_CHECK((check_capacity<128, 32, 128>(fitting).has_value()));

    // The documented defaults 128/32/128 are explicit requests here and must
    // pass for the default console and file instantiations (spec
    // logging/logger-options, scenario "Default capacities fit the default
    // logger").
    Settings defaults{};
    defaults = defaults.with_ring_capacity_set(true);
    defaults = defaults.with_options(defaults.options().with_spsc_ring_buffer_capacity(128U));
    defaults = defaults.with_max_threads_set(true);
    defaults = defaults.with_options(defaults.options().with_max_producer_threads(32U));
    defaults = defaults.with_message_capacity_set(true);
    defaults = defaults.with_options(defaults.options().with_message_capacity(128U));
    // @scenario logging/logger-options#Default capacities fit the default logger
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

    write_text(path, R"({"initial_log_level":"warning",)"
                     R"("spsc_ring_buffer_capacity":64,"max_producer_threads":8,)"
                     R"("flush_cpu_affinity":[0,63],)"
                     R"("worker_poll_interval_us":250,)"
                     R"("sinks":{"file":{"log_root_directory":"/tmp/full",)"
                     R"("max_file_size_bytes":42},)"
                     R"("com":{"service_name":"Nexigen/Log/full"}},)"
                     R"("spam_protection":{"enable_repeat_suppression":false,)"
                     R"("repeat_suppression_window_ms":10,)"
                     R"("max_messages_per_sec_per_shard":30,)"
                     R"("bypass_min_level":"error"}})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.loaded());
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->log_root_directory == "/tmp/full");
        NX_CHECK(out.options().initial_log_level() == LogLevel::Warning);
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 42ULL);
        NX_CHECK(out.sinks().com().service_name == "Nexigen/Log/full");
        NX_CHECK(out.options().spsc_ring_buffer_capacity() == 64U);
        NX_CHECK(out.options().max_producer_threads() == 8U);
        NX_CHECK(out.options().worker_poll_interval_us() == 250U);
        NX_CHECK(!out.options().spam_protection().enable_repeat_suppression());
        NX_CHECK(out.options().spam_protection().repeat_suppression_window_ms() == 10U);
        NX_CHECK(out.options().spam_protection().max_messages_per_sec_per_shard() == 30U);
        NX_CHECK(out.options().spam_protection().bypass_min_level() == LogLevel::Error);
        NX_CHECK(out.diagnostics().empty());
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
        // @scenario logging/logging-settings#One invalid anti-spam field keeps its siblings
        NX_CHECK(out.options().spam_protection().max_messages_per_sec_per_shard() == 35U);
        NX_CHECK(out.options().spam_protection().bypass_min_level() == LogLevel::Fatal);
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "spam_protection.bypass_min_level");
    }

    // A negative window and a non-boolean flag each add a diagnostic while
    // the sibling fields keep their defaults.
    write_text(path, R"({"spam_protection":{"repeat_suppression_window_ms":-1,)"
                     R"("enable_repeat_suppression":"yes"}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 2U);
    }
    // A non-object spam section and a non-object document are rejected whole.
    write_text(path, R"({"spam_protection":[]})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "spam_protection");
    }
    write_text(path, R"([])");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
    }
    // An empty or over-long root directory is rejected by the file schema.
    write_text(path, R"({"sinks":{"file":{"log_root_directory":""}}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.file.log_root_directory");
    }
    // The environment path limit is enforced with a diagnostic.
    const std::string long_dir(600, 'd');
    dir_env.set(long_dir.c_str());
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{}, out).has_value());
        NX_CHECK(!out.diagnostics().empty());
        NX_CHECK(out.diagnostics().back().field == "log_root_directory");
    }
    dir_env.clear();

    static_cast<void>(std::remove(path.c_str()));
}

// @scenario quality/config-api-immutability#Best-effort loaders keep partial/diagnostic semantics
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
        // @scenario logging/logging-settings#Malformed capacity is not an explicit request
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(!out.ring_capacity_set() && !out.max_threads_set() && !out.message_capacity_set());
        NX_CHECK(out.diagnostics().size() == 3U);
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
        // @scenario logging/logging-settings#Rejected message capacity is not flagged
        NX_CHECK(!out.ring_capacity_set() && !out.max_threads_set() && !out.message_capacity_set());
        NX_CHECK(out.diagnostics().size() == 3U);
        NX_CHECK((check_capacity<128, 32, 128>(out).has_value()));
        NX_CHECK(out.options().spsc_ring_buffer_capacity() == 128U);
        NX_CHECK(out.options().max_producer_threads() == 32U);
        NX_CHECK(out.options().message_capacity() == 128U);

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
        NX_CHECK(out.diagnostics().empty());
        nlohmann::json encoded{};
        to_json(encoded, out);
        // @scenario logging/logging-settings#Malformed worker spec leaves worker flags false
        NX_CHECK(!encoded.contains("worker_thread_set"));
        NX_CHECK(!encoded.contains("worker_cpus_set"));

        ConsoleLogDraft cfg{};
        cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL << 5U));
        NX_CHECK(apply_to(out, cfg).has_value());
        NX_CHECK(cfg.worker_thread.cpus().contains(5U)); // previous placement kept
        NX_CHECK(cfg.worker_thread.cpus().count() == 1U);
    }

    static_cast<void>(std::remove(path.c_str()));
}

void test_logging_settings_wave4_rejections() {
    const std::string path = unique_path("settings_wave4_rejections");

    // Non-object nested containers record one diagnostic each.
    write_text(path, R"({"sinks":5})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks");
    }
    write_text(path, R"({"sinks":{"com":5}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.com");
    }
    write_text(path, R"({"sinks":{"file":5}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.file");
    }

    // Malformed throttle fields and non-object throttle keep defaults.
    write_text(path, R"({"sinks":{"com":{"throttle":5}}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.com.throttle");
    }
    write_text(path, R"({"sinks":{"com":{"throttle":)"
                     R"({"max_records_per_window":-1,"window_ns":"x"}}}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 2U);
        NX_CHECK(std::format("{}", out) == out.to_string());
        NX_CHECK(out.to_string().find("; ") != std::string::npos);
    }

    // A wrong-typed or over-long service name is rejected.
    write_text(path, R"({"sinks":{"com":{"service_name":7}}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.com.service_name");
    }
    write_text(
        path,
        nlohmann::json{{"sinks", {{"com", {{"service_name", std::string(512U, 's')}}}}}}.dump());
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.com.service_name");
    }

    // Invalid provider field and retired flat aliases.
    write_text(path, R"({"worker_poll_interval_us":"bad"})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "worker_poll_interval_us");
    }
    write_text(path, R"({"log_root_directory":""})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(!out.sinks().file().has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "log_root_directory");
    }
    write_text(path, R"({"max_file_size_bytes":5,)"
                     R"("sinks":{"file":{"max_file_size_bytes":7}}})");
    {
        Settings out{};
        NX_CHECK(!load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "max_file_size_bytes");
        NX_CHECK(out.sinks().file().has_value());
        NX_CHECK(out.sinks().file()->max_file_size_bytes == 7ULL);
        NX_CHECK(out.max_file_size_set());
    }

    // Explicit capacity limits report a computed diagnostic per excess field.
    Settings overflow{};
    overflow = overflow.with_ring_capacity_set(true);
    overflow = overflow.with_options(overflow.options().with_spsc_ring_buffer_capacity(129U));
    overflow = overflow.with_max_threads_set(true);
    overflow = overflow.with_options(overflow.options().with_max_producer_threads(33U));
    overflow = overflow.with_message_capacity_set(true);
    overflow = overflow.with_options(overflow.options().with_message_capacity(129U));
    std::vector<core::SettingsDiagnostic> diagnostics;
    const Status capacity = check_capacity<128, 32, 128>(overflow, &diagnostics);
    NX_CHECK(!capacity.has_value());
    NX_CHECK(capacity.error() == ErrorCode::InvalidArgument);
    NX_CHECK(diagnostics.size() == 3U);
    NX_CHECK(diagnostics[0].field == "spsc_ring_buffer_capacity");
    NX_CHECK(diagnostics[1].field == "max_producer_threads");
    NX_CHECK(diagnostics[2].field == "message_capacity");

    // Retired sinks.iceoryx2 is rejected with an actionable diagnostic while
    // canonical sinks.com still wins when both keys are present.
    // @scenario logging/logging-settings#Retired iceoryx2 sink key is rejected
    write_text(path, R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/retired/Log"}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(out.sinks().com().service_name.empty());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.iceoryx2");
        NX_CHECK(out.diagnostics()[0].message.find("sinks.com") != std::string::npos);
    }
    // @scenario logging/logging-settings#Canonical COM sink wins while retired key is rejected
    write_text(path, R"({"sinks":{"com":{"service_name":"Nexigen/canonical/Log"},)"
                     R"("iceoryx2":{"service_name":"Nexigen/retired/Log"}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(out.sinks().com().service_name == "Nexigen/canonical/Log");
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].field == "sinks.iceoryx2");
    }
    // @scenario logging/logging-settings#Nested retired key is rejected
    write_text(path, R"({"sinks":{"iceoryx2":{"throttle":{"enabled":true}}}})");
    {
        Settings out{};
        const Status status = load_logging_settings(core::SettingsPath{path}, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(!out.sinks().com().throttle.enabled());
        NX_CHECK(out.diagnostics().size() == 1U);
        NX_CHECK(out.diagnostics()[0].message.find("sinks.com") != std::string::npos);
    }
    write_text(path, R"({"sinks":{"com":{"service_name":"Nexigen/roundtrip/Log"}}})");
    {
        Settings out{};
        NX_CHECK(load_logging_settings(core::SettingsPath{path}, out).has_value());
        NX_CHECK(out.sinks().com().service_name == "Nexigen/roundtrip/Log");
        nlohmann::json json;
        to_json(json, out);
        NX_CHECK(json["sinks"].contains("com"));
        NX_CHECK(!json["sinks"].contains("iceoryx2"));
        NX_CHECK(out.to_string().find("sinks.iceoryx2") == std::string::npos);
    }

    static_cast<void>(std::remove(path.c_str()));
}

[[nodiscard]] std::string read_repository_file(const char* relative_path) {
    std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::ifstream input(root / relative_path);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void test_logging_settings_example() {
    const std::string example =
        read_repository_file("examples/logging/ex_logging_settings_simple.cpp");
    const std::string cmake = read_repository_file("examples/logging/CMakeLists.txt");
    NX_CHECK(!example.empty());
    NX_CHECK(!cmake.empty());
    // @scenario logging/logging-settings#Example creates its own input
    NX_CHECK(example.find("create_directories(k_root, ec)") != std::string::npos);
    NX_CHECK(example.find("write_file(settings_path") != std::string::npos);
    NX_CHECK(example.find("load_logging_settings(SettingsPath{settings_path}, settings)") !=
             std::string::npos);
    NX_CHECK(example.find("getenv") == std::string::npos);
    // @scenario logging/logging-settings#Logger initializes from the settings file
    NX_CHECK(cmake.find("nexigen_add_example(ex_logging_settings_simple "
                        "ex_logging_settings_simple.cpp nexigen::logging)") != std::string::npos);
    NX_CHECK(example.find("logger.initialize(settings)") != std::string::npos);
    NX_CHECK(example.find("logger.debug(") != std::string::npos);
    NX_CHECK(example.find("logger.flush()") != std::string::npos);
    NX_CHECK(example.find("return 0;") != std::string::npos);
    // @scenario logging/logging-settings#Failures are visible
    NX_CHECK(example.find("failed to load the settings file") != std::string::npos);
    NX_CHECK(example.find("failed to initialize the logger from settings") != std::string::npos);
    NX_CHECK(example.find("flush failed") != std::string::npos);
    NX_CHECK(example.find("std::fprintf(stderr") != std::string::npos);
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
void suite_settings_wave4_rejections() {
    run_suite("settings_wave4_rejections", test_logging_settings_wave4_rejections);
}
void suite_logging_settings_example() {
    run_suite("logging_settings_example", test_logging_settings_example);
}
