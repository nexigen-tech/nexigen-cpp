// Retirement coverage: production nested builders, validated JSON and
// validated settings factories for logging/metrics/tracing/chrono/app.
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/chrono/time_sync_policy.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_daemon_config.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool value, const char* expression, int line) {
    ++g_checks;
    if (!value) {
        ++g_failures;
        std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expression);
    }
}
#define CHECK(expr) check((expr), #expr, __LINE__)

using nlohmann::json;

nexigen::runtime::ThreadSpec invalid_thread() {
    nexigen::runtime::ThreadSpec spec{};
    spec.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
    return spec;
}

template <class Validated, class Builder>
void check_builder_reject(Validated (*)(const Builder&), std::string_view) = delete;

void test_console_logger_config() {
    using namespace nexigen::logging;
    const auto default_config = ValidatedConsoleLoggerConfig::Builder{}.build();
    CHECK(default_config.has_value());
    if (!default_config) {
        return;
    }
    CHECK(default_config->to_string().find("ConsoleLogger::Config") == 0U);
    nlohmann::json doc;
    to_json(doc, *default_config);
    CHECK(doc.at("initial_level") == "info");

    std::string_view field{};
    const auto non_object = ValidatedConsoleLoggerConfig::from_json(json::array(), &field);
    CHECK(!non_object && field == "document");
    const auto non_object_null = ValidatedConsoleLoggerConfig::from_json(json::array());
    CHECK(!non_object_null);
    const auto bad_schema =
        ValidatedConsoleLoggerConfig::from_json(json{{"initial_level", 7}}, &field);
    CHECK(!bad_schema && !field.empty());
    const auto bad_schema_null =
        ValidatedConsoleLoggerConfig::from_json(json{{"initial_level", 7}});
    CHECK(!bad_schema_null);
    const auto malformed = ValidatedConsoleLoggerConfig::from_json(
        json{{"background_cpus", json::array({1, 1})}}, &field);
    CHECK(!malformed && field == "document");
    const auto malformed_null =
        ValidatedConsoleLoggerConfig::from_json(json{{"background_cpus", json::array({1, 1})}});
    CHECK(!malformed_null);
    const auto legacy = ValidatedConsoleLoggerConfig::from_json(
        json{{"background_cpus", json::array({0, 2})}}, &field);
    CHECK(legacy && legacy->worker_thread().cpus().count() == 2U);
    const auto worker = ValidatedConsoleLoggerConfig::from_json(
        json{{"initial_level", "warning"},
             {"worker_poll_interval_us", 250U},
             {"spam_protection", {{"enable_repeat_suppression", true}}},
             {"worker_thread", {{"name", "console-w"}, {"cpus", json::array({1})}}}},
        &field);
    CHECK(worker && worker->worker_thread().name() == "console-w");
    const auto minimal = ValidatedConsoleLoggerConfig::from_json(json{{"unknown", 1}}, &field);
    CHECK(minimal.has_value());

    ValidatedConsoleLoggerConfig::Builder invalid_builder;
    invalid_builder.set_worker_thread(invalid_thread());
    const auto invalid = invalid_builder.build(&field);
    CHECK(!invalid && field == "worker_thread");
    CHECK(!invalid_builder.build().has_value());

    Settings settings{};
    settings = settings.with_options(
        settings.options().with_initial_log_level(nexigen::core::LogLevel::Warning));
    settings = settings.with_options(settings.options().with_worker_poll_interval_us(300U));
    const auto from_settings = make_validated_console_logger_config(settings, &field);
    CHECK(from_settings.has_value());
    const auto from_settings_cpu = make_validated_console_logger_config(
        settings, nexigen::runtime::CpuSet::from_core_mask(0x3ULL), &field);
    CHECK(from_settings_cpu && from_settings_cpu->worker_thread().cpus().count() == 2U);
}

void test_file_logger_config() {
    using namespace nexigen::logging;
    ValidatedFileLoggerConfig::Builder builder;
    builder.set_app_name("app")
        .set_base_dir("/tmp/opencode/retire-file")
        .set_file_name("file.jsonl")
        .set_policy(LoggerPolicyConfig{})
        .set_throttle(ThrottleConfig{})
        .set_file(FileLogPolicy{})
        .set_worker_thread(nexigen::runtime::ThreadSpec{});
    const auto valid = builder.build();
    CHECK(valid.has_value());
    if (!valid) {
        return;
    }
    nlohmann::json doc;
    to_json(doc, *valid);
    CHECK(doc.at("app_name") == "app");

    std::string_view field{};
    CHECK(!ValidatedFileLoggerConfig::from_json(json::array(), &field));
    field = {};
    CHECK(!ValidatedFileLoggerConfig::from_json(json::array()));
    CHECK(!ValidatedFileLoggerConfig::from_json(json{{"app_name", 7}}, &field));
    CHECK(!field.empty());
    field = {};
    CHECK(!ValidatedFileLoggerConfig::from_json(
        json{{"base_dir", "/tmp/x"}, {"background_cpus", json::array({1, 1})}}, &field));
    CHECK(field == "document");
    CHECK(!ValidatedFileLoggerConfig::from_json(
        json{{"base_dir", "/tmp/x"}, {"background_cpus", json::array({1, 1})}}));
    const auto legacy = ValidatedFileLoggerConfig::from_json(
        json{{"base_dir", "/tmp/opencode/retire-file"}, {"background_cpus", json::array({0, 2})}},
        &field);
    CHECK(legacy && legacy->worker_thread().cpus().count() == 2U);
    const auto full = ValidatedFileLoggerConfig::from_json(
        json{{"app_name", "a"},
             {"base_dir", "/tmp/opencode/retire-file"},
             {"file_name", "x.jsonl"},
             {"initial_level", "debug"},
             {"throttle", {{"enabled", false}}},
             {"spam_protection", {{"bypass_min_level", "fatal"}}},
             {"rotation", {{"kind", "hourly"}}},
             {"worker_thread", {{"name", "file-w"}, {"cpus", json::array({1})}}},
             {"max_file_size_bytes", 4096U},
             {"max_files", 2U},
             {"max_total_bytes", 8192U},
             {"worker_poll_interval_us", 200U}},
        &field);
    CHECK(full.has_value());
    CHECK(!ValidatedFileLoggerConfig::from_json(
        json{{"base_dir", ""}, {"worker_thread", {{"mode", "best_effort"}}}}, &field));
    CHECK(field == "base_dir");

    Settings settings{};
    CHECK(!make_validated_file_logger_config(settings, &field));
    CHECK(field == "file");
    settings =
        settings.with_sinks(settings.sinks().with_file(FileSinkSettings{std::string{}, 4096U}));
    CHECK(!make_validated_file_logger_config(settings, &field));
    CHECK(field == "base_dir");
    settings = settings.with_sinks(
        settings.sinks().with_file(FileSinkSettings{"/tmp/opencode/retire-file", 4096U}));
    const auto mapped = make_validated_file_logger_config(settings, &field);
    CHECK(mapped && mapped->file().max_file_size_bytes() == 4096U);
}

void test_iceoryx2_logger_config() {
    using namespace nexigen::logging;
    ValidatedIceoryx2LoggerConfig::Builder builder;
    builder.set_service_name("Nexigen/Test/RetireLog")
        .set_app_id(nexigen::core::AppId::from_literal("RLOG"))
        .set_max_subscribers(4U)
        .set_history_size(4U)
        .set_policy(LoggerPolicyConfig{})
        .set_throttle(ThrottleConfig{})
        .set_worker_thread(nexigen::runtime::ThreadSpec{});
    const auto valid = builder.build();
    CHECK(valid.has_value());
    if (!valid) {
        return;
    }
    nlohmann::json doc;
    to_json(doc, *valid);
    CHECK(doc.at("app_id") == "RLOG");

    std::string_view field{};
    CHECK(!ValidatedIceoryx2LoggerConfig::from_json(json::array(), &field));
    CHECK(!ValidatedIceoryx2LoggerConfig::from_json(json::array()));
    CHECK(!ValidatedIceoryx2LoggerConfig::from_json(json{{"app_id", 7}}, &field));
    CHECK(!field.empty());
    field = {};
    CHECK(!ValidatedIceoryx2LoggerConfig::from_json(
        json{{"service_name", "Nexigen/Test/X"}, {"background_cpus", json::array({1, 1})}},
        &field));
    CHECK(field == "document");
    CHECK(!ValidatedIceoryx2LoggerConfig::from_json(
        json{{"service_name", "Nexigen/Test/X"}, {"background_cpus", json::array({1, 1})}}));
    const auto legacy =
        ValidatedIceoryx2LoggerConfig::from_json(json{{"service_name", "Nexigen/Test/X"},
                                                      {"app_id", "RLOG"},
                                                      {"background_cpus", json::array({0, 2})}},
                                                 &field);
    CHECK(legacy && legacy->worker_thread().cpus().count() == 2U);
    const auto full = ValidatedIceoryx2LoggerConfig::from_json(
        json{{"service_name", "Nexigen/Test/X"},
             {"app_id", "RLOG"},
             {"max_subscribers", 4U},
             {"history_size", 4U},
             {"initial_level", "debug"},
             {"throttle", {{"enabled", false}}},
             {"spam_protection", {{"enable_repeat_suppression", true}}},
             {"worker_thread", {{"name", "ice-w"}, {"cpus", json::array({1})}}},
             {"worker_poll_interval_us", 200U}},
        &field);
    CHECK(full.has_value());
    CHECK(!ValidatedIceoryx2LoggerConfig::from_json(json{{"service_name", ""}, {"app_id", "RLOG"}},
                                                    &field));
    CHECK(field == "service_name");

    Settings settings{};
    {
        auto iceoryx2 = settings.sinks().iceoryx2();
        iceoryx2.service_name = "Nexigen/Test/SettingsLog";
        settings = settings.with_sinks(settings.sinks().with_iceoryx2(std::move(iceoryx2)));
    }
    const auto mapped = make_validated_iceoryx2_logger_config(settings, &field);
    CHECK(mapped && mapped->service_name() == "Nexigen/Test/SettingsLog");
    {
        auto iceoryx2 = settings.sinks().iceoryx2();
        iceoryx2.service_name.clear();
        settings = settings.with_sinks(settings.sinks().with_iceoryx2(std::move(iceoryx2)));
    }
    CHECK(make_validated_iceoryx2_logger_config(settings).has_value());
}

void test_log_daemon_config() {
    using namespace nexigen::logging;
    ValidatedLogDaemonConfig::Builder builder;
    builder.set_service_name("Nexigen/Test/LogDaemon")
        .set_log_directory("/tmp/opencode/retire-daemon")
        .set_max_file_size_mb(20U)
        .set_max_archive_files(5U)
        .set_min_log_level_storage(nexigen::core::LogLevel::Warning)
        .set_batch_flush_interval_ms(500U)
        .set_main_thread(nexigen::runtime::ThreadSpec{});
    const auto valid = builder.build();
    CHECK(valid.has_value());
    if (!valid) {
        return;
    }
    CHECK(valid->to_string().find("LogDaemonConfig") == 0U);
    nlohmann::json doc;
    to_json(doc, *valid);
    CHECK(doc.at("service_name") == "Nexigen/Test/LogDaemon");

    nexigen::core::SettingsDiagnostic why{};
    CHECK(!parse_log_daemon_config(json::array(), &why));
    CHECK(why.field == "document");
    CHECK(!parse_log_daemon_config(json::array()));
    const std::vector<std::pair<json, std::string>> bad_types{
        {json{{"service_name", 7}}, "service_name"},
        {json{{"log_directory", 7}}, "log_directory"},
        {json{{"max_file_size_mb", "x"}}, "max_file_size_mb"},
        {json{{"max_archive_files", "x"}}, "max_archive_files"},
        {json{{"min_log_level_storage", "chatty"}}, "min_log_level_storage"},
        {json{{"bg_cpu_affinity", json::array({1, 1})}}, "bg_cpu_affinity"},
        {json{{"main_thread", 7}}, "main_thread"},
        {json{{"batch_flush_interval_ms", "x"}}, "batch_flush_interval_ms"},
    };
    for (const auto& [bad, expected] : bad_types) {
        nexigen::core::SettingsDiagnostic local{};
        CHECK(!parse_log_daemon_config(bad, &local));
        CHECK(local.field == expected);
    }
    CHECK(!parse_log_daemon_config(json{{"service_name", 7}}));
    nexigen::core::SettingsDiagnostic schema_why{};
    CHECK(!parse_log_daemon_config(json{{"service_name", std::string(600U, 's')},
                                        {"log_directory", "/tmp"},
                                        {"min_log_level_storage", "info"}},
                                   &schema_why));
    CHECK(!schema_why.field.empty());
    nexigen::core::SettingsDiagnostic semantic_why{};
    CHECK(!parse_log_daemon_config(
        json{{"log_directory", "relative"}, {"min_log_level_storage", "info"}}, &semantic_why));
    CHECK(semantic_why.field == "log_directory");
    std::string_view field{};
    CHECK(!ValidatedLogDaemonConfig::from_json(json{{"log_directory", "relative"}}, &field));
    CHECK(field == "log_directory");
    CHECK(!ValidatedLogDaemonConfig::from_json(json::array()));
    CHECK(ValidatedLogDaemonConfig::from_json(
              json{{"service_name", "Nexigen/Test/LogDaemon"},
                   {"log_directory", "/tmp/opencode/retire-daemon"},
                   {"min_log_level_storage", "info"},
                   {"bg_cpu_affinity", json::array({0, 2})},
                   {"main_thread", {{"name", "logd-main"}, {"cpus", json::array({1})}}},
                   {"batch_flush_interval_ms", 250U}},
              &field)
              .has_value());
}

void test_metrics_configs() {
    using namespace nexigen::metrics;
    MetricCapacityConfig capacity{};
    capacity = capacity.with_max_meters(2U);
    capacity = capacity.with_max_counters(4U);
    CHECK(capacity.to_string().find("max_meters=2") != std::string::npos);
    ValidatedMetricProviderConfig::Builder builder;
    builder.set_collect_interval(std::chrono::nanoseconds{1000})
        .set_background_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL))
        .set_capacity(capacity)
        .set_publish_unchanged(false);
    const auto provider = builder.build();
    CHECK(provider.has_value());
    if (!provider) {
        return;
    }
    CHECK(detail::registry_block_bytes(*provider) > 0U);
    nlohmann::json provider_doc;
    to_json(provider_doc, *provider);
    CHECK(provider_doc.at("max_meters") == 2U);
    std::string_view field{};
    CHECK(!ValidatedMetricProviderConfig::from_json(json::array(), &field));
    CHECK(!ValidatedMetricProviderConfig::from_json(json::array()));
    CHECK(!ValidatedMetricProviderConfig::from_json(json{{"max_meters", "x"}}, &field));
    CHECK(!field.empty());
    CHECK(!ValidatedMetricProviderConfig::from_json(json{{"background_cpus", json::array({1, 1})}},
                                                    &field));
    CHECK(field == "background_cpus");
    CHECK(ValidatedMetricProviderConfig::from_json(json{{"collect_interval_ns", 10},
                                                        {"background_cpus", json::array({0, 2})},
                                                        {"max_meters", 2U},
                                                        {"max_counters", 4U},
                                                        {"max_gauges", 2U},
                                                        {"max_states", 2U},
                                                        {"max_statistics", 2U},
                                                        {"max_explicit_histograms", 2U},
                                                        {"max_exponential_histograms", 2U},
                                                        {"max_observable_counters", 2U},
                                                        {"publish_unchanged", false}},
                                                   &field)
              .has_value());
    ValidatedMetricProviderConfig::Builder bad_provider;
    MetricCapacityConfig too_large{};
    too_large =
        too_large.with_max_counters(ValidatedMetricProviderConfig::max_instruments_per_kind + 1U);
    bad_provider.set_capacity(too_large);
    CHECK(!bad_provider.build(&field));
    CHECK(field == "capacity");
    CHECK(!bad_provider.build());

    ValidatedMetricDaemonConfig::Builder invalid_daemon;
    auto bad_affinity = invalid_thread();
    bad_affinity.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL));
    invalid_daemon.set_service_name("Nexigen/Test/Metricsd")
        .set_storage_directory("/tmp/opencode/retire-metricsd")
        .set_bg_cpu_affinity(bad_affinity);
    CHECK(!invalid_daemon.build(&field));
    CHECK(field == "bg_cpu_affinity");
    ValidatedMetricDaemonConfig::Builder daemon;
    daemon.set_service_name("Nexigen/Test/Metricsd")
        .set_storage_directory("/tmp/opencode/retire-metricsd")
        .set_max_storage_mb(8U)
        .set_batch_flush_interval_ms(250U)
        .set_max_metrics(32U)
        .set_bg_cpu_affinity(nexigen::runtime::ThreadSpec{});
    const auto daemon_valid = daemon.build();
    CHECK(daemon_valid.has_value());
    if (daemon_valid) {
        nlohmann::json out;
        to_json(out, *daemon_valid);
        CHECK(out.at("max_metrics") == 32U);
    }
    CHECK(!ValidatedMetricDaemonConfig::from_json(json::array(), &field));
    CHECK(!ValidatedMetricDaemonConfig::from_json(json::array()));
    CHECK(!ValidatedMetricDaemonConfig::from_json(json{{"service_name", 7}}, &field));
    CHECK(!ValidatedMetricDaemonConfig::from_json(
        json{{"service_name", "Nexigen/Test/Metricsd"},
             {"bg_cpu_affinity", {{"cpus", json::array({1, 1})}}}},
        &field));
    CHECK(field == "bg_cpu_affinity");
    CHECK(!ValidatedMetricDaemonConfig::from_json(
        json{{"service_name", ""}, {"storage_directory", "/tmp/store"}}, &field));
    CHECK(field == "service_name");
    CHECK(ValidatedMetricDaemonConfig::from_json(
              json{{"service_name", "Nexigen/Test/Metricsd"},
                   {"storage_directory", "/tmp/opencode/retire-metricsd"},
                   {"max_storage_mb", 8U},
                   {"batch_flush_interval_ms", 250U},
                   {"max_metrics", 32U},
                   {"bg_cpu_affinity", {{"name", "md"}, {"cpus", json::array({1})}}}},
              &field)
              .has_value());

    ValidatedIceoryx2MetricSinkConfig::Builder sink;
    sink.set_app_id(nexigen::core::AppId::from_literal("MSNK"))
        .set_service_name("Nexigen/Test/MetricSink")
        .set_subscriber_max_buffer_size(8U);
    const auto sink_valid = sink.build();
    CHECK(sink_valid.has_value());
    if (sink_valid) {
        nlohmann::json out;
        to_json(out, *sink_valid);
        CHECK(out.at("app_id") == "MSNK");
    }
    CHECK(!ValidatedIceoryx2MetricSinkConfig::from_json(json::array(), &field));
    CHECK(!ValidatedIceoryx2MetricSinkConfig::from_json(json::array()));
    CHECK(!ValidatedIceoryx2MetricSinkConfig::from_json(json{{"subscriber_max_buffer_size", "x"}},
                                                        &field));
    CHECK(!ValidatedIceoryx2MetricSinkConfig::from_json(json{{"app_id", 7}}, &field));
    CHECK(!ValidatedIceoryx2MetricSinkConfig::from_json(json{{"app_id", "bad id!"}}, &field));
    CHECK(!ValidatedIceoryx2MetricSinkConfig::from_json(json{{"service_name", 7}}, &field));
    CHECK(!ValidatedIceoryx2MetricSinkConfig::from_json(
        json{{"service_name", ""}, {"app_id", "MSNK"}}, &field));
    CHECK(ValidatedIceoryx2MetricSinkConfig::from_json(
              json{{"app_id", "MSNK"},
                   {"service_name", "Nexigen/Test/MetricSink"},
                   {"subscriber_max_buffer_size", 8U}},
              &field)
              .has_value());
    ValidatedIceoryx2MetricSinkConfig::Builder bad_sink;
    bad_sink.set_app_id(nexigen::core::AppId{});
    CHECK(!bad_sink.build(&field));
    CHECK(field == "app_id");
    bad_sink.set_app_id(nexigen::core::AppId::from_literal("MSNK"));
    bad_sink.set_service_name(std::string(600U, 's'));
    CHECK(!bad_sink.build());

    CHECK(::setenv("NEXIGEN_RUN_ID", "run-retire", 1) == 0);
    ValidatedIceoryx2MetricSinkConfig::Builder scoped_sink;
    scoped_sink.set_app_id(nexigen::core::AppId::from_literal("MSNK"))
        .set_service_name("Nexigen/Test/MetricSink");
    CHECK(!scoped_sink.build(&field));
    CHECK(field == "service_name");
    CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);

    Settings settings{};
    const auto mapped = make_validated_metric_provider_config(settings, &field);
    CHECK(mapped.has_value());
    settings = settings.with_options(
        settings.options().with_capacity(settings.options().capacity().with_max_counters(
            ValidatedMetricProviderConfig::max_instruments_per_kind + 1U)));
    const auto mapped_bad = make_validated_metric_provider_config(settings, &field);
    CHECK(!mapped_bad && field == "capacity");
}

void test_tracing_configs() {
    using namespace nexigen::tracing;
    ValidatedTracerProviderConfig::Builder provider;
    provider.set_background_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL))
        .set_max_tracers(8U)
        .set_max_spans_per_window(10U)
        .set_window_ns(1000U)
        .set_worker_poll_interval_us(2000U);
    const auto provider_valid = provider.build();
    CHECK(provider_valid.has_value());
    if (provider_valid) {
        nlohmann::json out;
        to_json(out, *provider_valid);
        CHECK(out.at("max_tracers") == 8U);
    }
    std::string_view field{};
    CHECK(!ValidatedTracerProviderConfig::from_json(json::array(), &field));
    CHECK(!ValidatedTracerProviderConfig::from_json(json::array()));
    CHECK(!ValidatedTracerProviderConfig::from_json(json{{"max_tracers", "x"}}, &field));
    CHECK(!ValidatedTracerProviderConfig::from_json(json{{"background_cpus", json::array({1, 1})}},
                                                    &field));
    CHECK(field == "background_cpus");
    CHECK(
        !ValidatedTracerProviderConfig::from_json(json{{"worker_poll_interval_us", "x"}}, &field));
    CHECK(!ValidatedTracerProviderConfig::from_json(json{{"max_tracers", 0U}}, &field));
    CHECK(field == "max_tracers");
    CHECK(ValidatedTracerProviderConfig::from_json(json{{"background_cpus", json::array({0, 2})},
                                                        {"max_tracers", 8U},
                                                        {"max_spans_per_window", 10U},
                                                        {"window_ns", 1000U},
                                                        {"worker_poll_interval_us", 2000U}},
                                                   &field)
              .has_value());
    ValidatedTracerProviderConfig::Builder bad_provider;
    bad_provider.set_max_tracers(0U);
    CHECK(!bad_provider.build(&field));
    CHECK(field == "max_tracers");
    CHECK(!bad_provider.build());

    ValidatedTraceDaemonConfig::Builder daemon;
    daemon.set_service_name("Nexigen/Test/Tracing")
        .set_recovery_service_name("Nexigen/SM/Recovery")
        .set_recovery_event_name("Nexigen/SM/RecoveryEvent")
        .set_subscriber_max_buffer_depth(128U)
        .set_drain_interval_ms(20U)
        .set_ring_capacity_records(1024U)
        .set_dump_directory("/tmp/opencode/retire-traces")
        .set_max_dump_files(4U)
        .set_trigger_on_recovery(false)
        .set_app_name("TRCD")
        .set_time_base_segment_name("/nexigen-timebase")
        .set_bg_cpu_affinity(nexigen::runtime::ThreadSpec{});
    const auto daemon_valid = daemon.build();
    CHECK(daemon_valid.has_value());
    if (daemon_valid) {
        nlohmann::json out;
        to_json(out, *daemon_valid);
        CHECK(out.at("drain_interval_ms") == 20U);
    }
    CHECK(!ValidatedTraceDaemonConfig::from_json(json::array(), &field));
    CHECK(!ValidatedTraceDaemonConfig::from_json(json::array()));
    CHECK(!ValidatedTraceDaemonConfig::from_json(json{{"drain_interval_ms", "x"}}, &field));
    CHECK(!ValidatedTraceDaemonConfig::from_json(
        json{{"bg_cpu_affinity", {{"cpus", json::array({1, 1})}}}}, &field));
    CHECK(field == "bg_cpu_affinity");
    CHECK(!ValidatedTraceDaemonConfig::from_json(
        json{{"service_name", ""}, {"dump_directory", "/tmp/opencode/retire-traces"}}, &field));
    CHECK(field == "service_name");
    CHECK(ValidatedTraceDaemonConfig::from_json(
              json{{"service_name", "Nexigen/Test/Tracing"},
                   {"recovery_service_name", "Nexigen/SM/Recovery"},
                   {"recovery_event_name", "Nexigen/SM/RecoveryEvent"},
                   {"subscriber_max_buffer_depth", 128U},
                   {"drain_interval_ms", 20U},
                   {"ring_capacity_records", 1024U},
                   {"dump_directory", "/tmp/opencode/retire-traces"},
                   {"max_dump_files", 4U},
                   {"trigger_on_recovery", false},
                   {"app_name", "TRCD"},
                   {"time_base_segment_name", "/nexigen-timebase"},
                   {"bg_cpu_affinity", {{"name", "td"}, {"cpus", json::array({1})}}}},
              &field)
              .has_value());

    ValidatedIceoryx2TraceSinkConfig::Builder sink;
    sink.set_service_name("Nexigen/Test/TraceSink")
        .set_app_id(nexigen::core::AppId::from_literal("TRCE"))
        .set_subscriber_max_buffer_depth(128U);
    const auto sink_valid = sink.build();
    CHECK(sink_valid.has_value());
    if (sink_valid) {
        nlohmann::json out;
        to_json(out, *sink_valid);
        CHECK(out.at("app_id") == "TRCE");
    }
    CHECK(!ValidatedIceoryx2TraceSinkConfig::from_json(json::array(), &field));
    CHECK(!ValidatedIceoryx2TraceSinkConfig::from_json(json::array()));
    CHECK(!ValidatedIceoryx2TraceSinkConfig::from_json(json{{"subscriber_max_buffer_depth", "x"}},
                                                       &field));
    CHECK(!ValidatedIceoryx2TraceSinkConfig::from_json(json{{"app_id", 7}}, &field));
    CHECK(!ValidatedIceoryx2TraceSinkConfig::from_json(json{{"app_id", "bad id!"}}, &field));
    CHECK(!ValidatedIceoryx2TraceSinkConfig::from_json(
        json{{"service_name", ""}, {"app_id", "TRCE"}}, &field));
    CHECK(!ValidatedIceoryx2TraceSinkConfig::from_json(
        json{{"service_name", std::string(300U, 's')}, {"app_id", "TRCE"}}, &field));
    CHECK(
        ValidatedIceoryx2TraceSinkConfig::from_json(json{{"service_name", "Nexigen/Test/TraceSink"},
                                                         {"app_id", "TRCE"},
                                                         {"subscriber_max_buffer_depth", 128U}},
                                                    &field)
            .has_value());
    ValidatedIceoryx2TraceSinkConfig::Builder bad_sink;
    bad_sink.set_service_name("");
    CHECK(!bad_sink.build(&field));
    CHECK(field == "service_name");
    bad_sink.set_service_name("Nexigen/Test/TraceSink");
    bad_sink.set_app_id(nexigen::core::AppId{});
    CHECK(!bad_sink.build());
    bad_sink.set_app_id(nexigen::core::AppId::from_literal("TRCE"));
    bad_sink.set_service_name(std::string(300U, 's'));
    CHECK(!bad_sink.build());

    Settings settings{};
    const auto mapped = make_validated_tracer_provider_config(settings, &field);
    CHECK(mapped.has_value());
    settings = settings.with_options(settings.options().with_max_tracers(0U));
    CHECK(!make_validated_tracer_provider_config(settings, &field));
    CHECK(field == "max_tracers");
}

void test_chrono_configs() {
    using namespace nexigen::chrono;
    ValidatedProviderConfig::Builder provider;
    provider.set_collect_interval(std::chrono::nanoseconds{1000})
        .set_worker_thread(nexigen::runtime::ThreadSpec{})
        .set_kind(ProviderKind::manual);
    const auto provider_valid = provider.build();
    CHECK(provider_valid.has_value());
    if (provider_valid) {
        CHECK(provider_valid->to_string().find("ProviderConfig(") == 0U);
        nlohmann::json out;
        to_json(out, *provider_valid);
        CHECK(out.at("kind") == "manual");
    }
    std::string_view field{};
    CHECK(!ValidatedProviderConfig::from_json(json::array(), &field));
    CHECK(!ValidatedProviderConfig::from_json(json::array()));
    CHECK(!ValidatedProviderConfig::from_json(json{{"collect_interval_ns", -1}}, &field));
    CHECK(!ValidatedProviderConfig::from_json(
        json{{"worker_thread", {{"cpus", json::array({1, 1})}}}}, &field));
    CHECK(field == "worker_thread");
    CHECK(!ValidatedProviderConfig::from_json(json{{"kind", 7}}, &field));
    CHECK(!ValidatedProviderConfig::from_json(json{{"kind", "bogus"}}, &field));
    CHECK(!ValidatedProviderConfig::from_json(json{{"core_mask", "x"}}, &field));
    CHECK(!ValidatedProviderConfig::from_json(json{{"collect_interval_ns", "x"}}, &field));
    CHECK(!ValidatedProviderConfig::from_json(json{{"collect_interval_ns", 1.5}}, &field));
    CHECK(ValidatedProviderConfig::from_json(
              json{{"collect_interval_ns", 1000},
                   {"core_mask", 5ULL},
                   {"worker_thread", {{"name", "cp"}, {"cpus", json::array({1})}}},
                   {"kind", "daemon"}},
              &field)
              .has_value());
    CHECK(ValidatedProviderConfig::from_json(json{{"kind", "manual"}}, &field).has_value());
    CHECK(ValidatedTimeBaseDaemonConfig::from_json(json{{"time_sync", 7}}, &field).has_value());
    CHECK(ValidatedTimeBaseDaemonConfig::from_json(json{{"time_sync", {{"max_step_ns", "x"}}}},
                                                   &field)
              .has_value());
    CHECK(ValidatedProviderConfig::from_json(json{{"core_mask", 1ULL}}, &field).has_value());
    ValidatedProviderConfig::Builder bad_provider;
    bad_provider.set_collect_interval(std::chrono::nanoseconds{-1});
    CHECK(!bad_provider.build(&field));
    CHECK(field == "collect_interval");
    bad_provider.set_collect_interval(std::chrono::nanoseconds{0});
    bad_provider.set_worker_thread(invalid_thread());
    CHECK(!bad_provider.build(&field));
    CHECK(field == "worker_thread");
    CHECK(!bad_provider.build());
    bad_provider.set_worker_thread(nexigen::runtime::ThreadSpec{});
    bad_provider.set_kind(static_cast<ProviderKind>(99));
    CHECK(!bad_provider.build(&field));
    CHECK(field == "kind");

    ValidatedTimeBaseDaemonConfig::Builder daemon;
    HardwareDomainConfig domain{};
    domain = domain.with_name("phc0");
    domain = domain.with_uuid("uuid-0");
    domain = domain.with_access("/dev/ptp0");
    domain = domain.with_mode(DeviceAccessMode::PhcCrossTimestamp);
    domain = domain.with_nominal_hz(1000000000ULL);
    TimeSyncPolicy sync{};
    sync.max_step_ns = 2000;
    sync.max_rate_ppm = 25;
    sync.min_window_ns = 5000;
    daemon.set_segment_name("/nexigen-test")
        .set_publish_interval(std::chrono::milliseconds{25})
        .set_max_residual_ns(1234U)
        .set_publish_tsc(false)
        .set_sync_mode(SyncMode::PtpSynced)
        .set_time_sync(sync)
        .set_holdover_window(std::chrono::seconds{3})
        .set_record_session_path("/tmp/opencode/record")
        .set_history_path("/tmp/opencode/history.jsonl")
        .set_telemetry_spool_path("/tmp/opencode/spool")
        .set_telemetry_spool_max_bytes(4096U)
        .set_domains(std::vector<HardwareDomainConfig>{domain})
        .set_main_thread(nexigen::runtime::ThreadSpec{})
        .set_bg_thread(nexigen::runtime::ThreadSpec{})
        .set_lock_memory(false);
    const auto daemon_valid = daemon.build();
    CHECK(daemon_valid.has_value());
    if (daemon_valid) {
        CHECK(daemon_valid->to_string().find("TimeBaseDaemonConfig(") == 0U);
        CHECK(domain.to_string().find("HardwareDomainConfig(") == 0U);
        CHECK(to_string(domain) == domain.to_string());
        nlohmann::json out;
        to_json(out, *daemon_valid);
        CHECK(out.at("segment_name") == "/nexigen-test");
        to_json(out, domain);
        CHECK(out.at("name") == "phc0");
        const auto parsed_domain = HardwareDomainConfig::from_json(out);
        CHECK(parsed_domain && parsed_domain->name() == "phc0");
        CHECK(!HardwareDomainConfig::from_json(json::array()).has_value());
    }
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json::array(), &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json::array()));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"publish_interval_ns", -1}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"segment_name", 7}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"max_residual_ns", -1}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"publish_tsc", 1}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"sync_mode", 2}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"holdover_window_ns", -1}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"record_session_path", 7}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"history_path", 7}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"telemetry_spool_path", 7}}, &field));
    CHECK(
        !ValidatedTimeBaseDaemonConfig::from_json(json{{"telemetry_spool_max_bytes", 0}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"domains", 7}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"main_thread", 7}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"bg_thread", 7}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"lock_memory", 1}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(json{{"domains", {{"name", ""}}}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(
        json{{"main_thread", {{"cpus", json::array({1, 1})}}}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(
        json{{"bg_thread", {{"cpus", json::array({1, 1})}}}}, &field));
    CHECK(!ValidatedTimeBaseDaemonConfig::from_json(
        json{{"main_thread", {{"policy", "fifo"}, {"priority", 0}}}}, &field));
    CHECK(ValidatedTimeBaseDaemonConfig::from_json(json{{"segment_name", ""}}, &field).has_value());
    const json full_daemon{
        {"segment_name", "/nexigen-test"},
        {"publish_interval_ns", 25000000},
        {"max_residual_ns", 1234U},
        {"publish_tsc", false},
        {"sync_mode", "ptp_synced"},
        {"time_sync", {{"max_step_ns", 2000}, {"max_rate_ppm", 25}, {"min_window_ns", 5000}}},
        {"holdover_window_ns", 3000000000LL},
        {"record_session_path", "/tmp/opencode/record"},
        {"history_path", "/tmp/opencode/history.jsonl"},
        {"telemetry_spool_path", "/tmp/opencode/spool"},
        {"telemetry_spool_max_bytes", 4096U},
        {"domains", json::array({json{{"name", "phc0"},
                                      {"uuid", "uuid-0"},
                                      {"access", "/dev/ptp0"},
                                      {"mode", "phc_cross_timestamp"},
                                      {"simulate", false},
                                      {"nominal_hz", 1000000000ULL}}})},
        {"main_thread", {{"name", "main"}, {"cpus", json::array({1})}}},
        {"bg_thread", {{"name", "bg"}, {"cpus", json::array({2})}}},
        {"lock_memory", false},
    };
    CHECK(ValidatedTimeBaseDaemonConfig::from_json(full_daemon, &field).has_value());
    json partial_daemon = full_daemon;
    partial_daemon["telemetry_spool_max_bytes"] = 4096;
    partial_daemon.erase("domains");
    partial_daemon.erase("main_thread");
    partial_daemon.erase("bg_thread");
    partial_daemon.erase("record_session_path");
    partial_daemon.erase("history_path");
    partial_daemon.erase("telemetry_spool_path");
    partial_daemon.erase("holdover_window_ns");
    partial_daemon.erase("sync_mode");
    partial_daemon.erase("time_sync");
    partial_daemon.erase("publish_tsc");
    partial_daemon.erase("max_residual_ns");
    partial_daemon.erase("publish_interval_ns");
    partial_daemon.erase("segment_name");
    partial_daemon.erase("lock_memory");
    CHECK(ValidatedTimeBaseDaemonConfig::from_json(partial_daemon, &field).has_value());
    CHECK(ValidatedTimeBaseDaemonConfig::from_json(json::object(), &field).has_value());
    CHECK(
        ValidatedTimeBaseDaemonConfig::from_json(json{{"lock_memory", true}}, &field).has_value());
    ValidatedTimeBaseDaemonConfig::Builder bad_daemon;
    bad_daemon.set_publish_interval(std::chrono::nanoseconds{0});
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "publish_interval");
    CHECK(!bad_daemon.build());
    bad_daemon.set_publish_interval(std::chrono::milliseconds{25});
    auto bad_domain = domain;
    bad_domain = bad_domain.with_name("");
    bad_daemon.set_domains(std::vector<HardwareDomainConfig>{bad_domain});
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "domains");
    bad_daemon.set_domains({});
    bad_daemon.set_holdover_window(std::chrono::nanoseconds{-1});
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "holdover_window");
    bad_daemon.set_holdover_window(std::chrono::seconds{1});
    bad_daemon.set_telemetry_spool_max_bytes(0U);
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "telemetry_spool_max_bytes");
    bad_daemon.set_telemetry_spool_max_bytes(4096U);
    auto bad_sync = sync;
    bad_sync.max_step_ns = -1;
    bad_daemon.set_time_sync(bad_sync);
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "time_sync.max_step_ns");
    bad_sync = sync;
    bad_sync.max_rate_ppm = -1;
    bad_daemon.set_time_sync(bad_sync);
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "time_sync.max_rate_ppm");
    bad_sync = sync;
    bad_sync.min_window_ns = -1;
    bad_daemon.set_time_sync(bad_sync);
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "time_sync.min_window_ns");
    bad_daemon.set_time_sync(sync);
    bad_daemon.set_main_thread(invalid_thread());
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "main_thread");
    bad_daemon.set_main_thread(nexigen::runtime::ThreadSpec{});
    bad_daemon.set_bg_thread(invalid_thread());
    CHECK(!bad_daemon.build(&field));
    CHECK(field == "bg_thread");
    bad_daemon.set_bg_thread(nexigen::runtime::ThreadSpec{});
    CHECK(bad_daemon.build().has_value());

    CHECK(!load_validated_time_base_daemon_config("").has_value());
    CHECK(!load_validated_time_base_daemon_config("/tmp/opencode/chrono-retire-missing.json")
               .has_value());
    CHECK(!load_validated_time_base_daemon_config("/tmp/opencode").has_value());
    {
        const std::string bad = "/tmp/opencode/chrono-retire-bad.json";
        const std::string invalid_thread_path = "/tmp/opencode/chrono-retire-thread.json";
        const std::string valid_path = "/tmp/opencode/chrono-retire-valid.json";
        const auto write = [](const std::string& path, std::string_view text) {
            std::FILE* file = std::fopen(path.c_str(), "wb");
            if (file != nullptr) {
                std::fwrite(text.data(), 1U, text.size(), file);
                std::fclose(file);
            }
        };
        write(bad, "{ not json");
        CHECK(!load_validated_time_base_daemon_config(bad).has_value());
        write(bad, "{\"publish_interval_ns\":-1}");
        CHECK(!load_validated_time_base_daemon_config(bad).has_value());
        write(invalid_thread_path, "{\"main_thread\":{\"cpus\":[1,1]}}");
        CHECK(!load_validated_time_base_daemon_config(invalid_thread_path).has_value());
        write(valid_path, "{\"segment_name\":\"/nexigen-retire\",\"domains\":[]}");
        const auto loaded = load_validated_time_base_daemon_config(valid_path);
        CHECK(loaded && loaded->segment_name() == "/nexigen-retire");
        std::remove(bad.c_str());
        std::remove(invalid_thread_path.c_str());
        std::remove(valid_path.c_str());
    }

    Settings provider_settings{};
    provider_settings = provider_settings.with_options(
        provider_settings.options().with_collect_interval(std::chrono::nanoseconds{1000}));
    provider_settings =
        provider_settings.with_options(provider_settings.options().with_kind(ProviderKind::manual));
    CHECK(make_validated_provider_config(provider_settings, &field).has_value());
    provider_settings = provider_settings.with_options(
        provider_settings.options().with_worker_thread(invalid_thread()));
    CHECK(!make_validated_provider_config(provider_settings, &field));
    CHECK(field == "worker_thread");
}

void test_app_configs() {
    using namespace nexigen::app;
    SupervisionSettings::Claim claim{};
    claim = claim.with_channel("Nexigen/PHM/Claim");
    claim = claim.with_event("Nexigen/PHM/ClaimEvent");
    claim = claim.with_interval(std::chrono::milliseconds{500});

    ValidatedSupervisionSettings::Builder supervision_builder;
    supervision_builder.set_checkpoint_service("Nexigen/PHM/Checkpoint")
        .set_health_service("Nexigen/PHM/Health")
        .set_claim(claim)
        .set_function_group("FG")
        .set_trigger_service("Nexigen/SM/Trigger")
        .set_loaded(true);
    const auto supervision = supervision_builder.build();
    CHECK(supervision.has_value());
    if (supervision) {
        nlohmann::json out;
        to_json(out, *supervision);
        CHECK(out.at("function_group") == "FG");
    }
    std::string_view field{};
    CHECK(!ValidatedSupervisionSettings::from_json(json::array(), &field));
    CHECK(!ValidatedSupervisionSettings::from_json(json::array()));
    CHECK(!ValidatedSupervisionSettings::from_json(json{{"checkpoint_service", 7}}, &field));
    CHECK(!ValidatedSupervisionSettings::from_json(json{{"claim", 7}}, &field));
    CHECK(!ValidatedSupervisionSettings::from_json(json{{"claim", {{"interval_ms", -1}}}}, &field));
    CHECK(
        !ValidatedSupervisionSettings::from_json(json{{"claim", {{"interval_ms", 1.5}}}}, &field));
    CHECK(!ValidatedSupervisionSettings::from_json(json{{"claim", {{"channel", 7}}}}, &field));
    CHECK(!ValidatedSupervisionSettings::from_json(json{{"loaded", 7}}, &field));
    CHECK(!ValidatedSupervisionSettings::from_json(json{{"function_group", std::string(80U, 'G')}},
                                                   &field));
    CHECK(ValidatedSupervisionSettings::from_json(
              json{{"checkpoint_service", "Nexigen/PHM/Checkpoint"},
                   {"health_service", "Nexigen/PHM/Health"},
                   {"claim",
                    {{"channel", "Nexigen/PHM/Claim"},
                     {"event", "Nexigen/PHM/ClaimEvent"},
                     {"interval_ms", 500}}},
                   {"function_group", "FG"},
                   {"trigger_service", "Nexigen/SM/Trigger"},
                   {"loaded", true}},
              &field)
              .has_value());
    ValidatedSupervisionSettings::Builder bad_supervision;
    bad_supervision.set_function_group(std::string(80U, 'G'));
    CHECK(!bad_supervision.build(&field));
    CHECK(!supervision_builder.build().has_value() == false);

    ValidatedAppSettings::Builder app_builder;
    nexigen::logging::Settings logging_settings{};
    nexigen::metrics::Settings metrics_settings{};
    nexigen::tracing::Settings tracing_settings{};
    nexigen::chrono::Settings chrono_settings{};
    app_builder.set_app_name("retire-app")
        .set_logging(logging_settings)
        .set_metrics(metrics_settings)
        .set_tracing(tracing_settings)
        .set_chrono(chrono_settings)
        .set_background_cpus(nexigen::runtime::CpuSet{})
        .set_app_id(nexigen::core::AppId::from_literal("RETR"))
        .set_supervision(SupervisionSettings{});
    const auto app_valid = app_builder.build();
    CHECK(app_valid.has_value());
    if (app_valid) {
        nlohmann::json out;
        to_json(out, *app_valid);
        CHECK(out.at("app_name") == "retire-app");
    }
    CHECK(!ValidatedAppSettings::from_json(json::array(), &field));
    CHECK(!ValidatedAppSettings::from_json(json::array()));
    CHECK(!ValidatedAppSettings::from_json(json{{"app_name", 7}}, &field));
    CHECK(!ValidatedAppSettings::from_json(json{{"background_cpus", json::array({1, 1})}}, &field));
    CHECK(field == "background_cpus");
    CHECK(ValidatedAppSettings::from_json(
              json{{"app_name", "x"}, {"background_cpus", json::array({0, 2})}}, &field)
              .has_value());
    CHECK(!ValidatedAppSettings::from_json(json{{"background_cpus", "bad"}}, &field));
    CHECK(!field.empty());
    CHECK(ValidatedAppSettings::from_json(json::object(), &field).has_value());

    Settings raw{};
    raw = raw.with_app_name("app");
    raw = raw.with_tracing(nexigen::tracing::Settings{});
    const auto app_mapped = make_validated_app_settings(raw, &field);
    CHECK(app_mapped.has_value());
    raw = raw.with_logging(
        raw.logging().with_diagnostics({{nexigen::core::SettingsSource::Local, "", "bad"}}));
    CHECK(!make_validated_app_settings(raw, &field));
    CHECK(field == "logging");
    raw = raw.with_logging(raw.logging().with_diagnostics(
        {{nexigen::core::SettingsSource::Local, "logging-field", "bad"}}));
    CHECK(!make_validated_app_settings(raw, &field));
    CHECK(field == "logging-field");
    raw = raw.with_logging(raw.logging().with_diagnostics({}));
    raw = raw.with_metrics(
        raw.metrics().with_diagnostics({{nexigen::core::SettingsSource::Local, "m", "bad"}}));
    CHECK(!make_validated_app_settings(raw, &field));
    CHECK(field == "m");
    raw = raw.with_metrics(raw.metrics().with_diagnostics({}));
    auto tracing_bad = nexigen::tracing::Settings{}.with_diagnostics(
        {{nexigen::core::SettingsSource::Local, "t", "bad"}});
    raw = raw.with_tracing(tracing_bad);
    CHECK(!make_validated_app_settings(raw, &field));
    CHECK(field == "t");
    raw = raw.with_tracing(nexigen::tracing::Settings{});
    raw = raw.with_chrono(
        raw.chrono().with_diagnostics({{nexigen::core::SettingsSource::Local, "c", "bad"}}));
    CHECK(!make_validated_app_settings(raw, &field));
    CHECK(field == "c");
    raw = raw.with_chrono(raw.chrono().with_diagnostics({}));
    raw = raw.with_supervision(
        raw.supervision().with_diagnostics({{nexigen::core::SettingsSource::Local, "s", "bad"}}));
    CHECK(!make_validated_app_settings(raw, &field));
    CHECK(field == "s");
    raw = raw.with_supervision(raw.supervision().with_diagnostics({}));
    raw = raw.with_supervision(raw.supervision().with_function_group(std::string(80U, 'G')));
    CHECK(!make_validated_app_settings(raw, &field));
    CHECK(field == "function_group");
    raw = raw.with_supervision(raw.supervision().with_function_group(""));
    CHECK(make_validated_app_settings(raw).has_value());
}

void test_policy_builders_defaults_and_validation() {
    // @scenario quality/config-api-immutability#Policy types stay in existing headers
    // @scenario quality/config-api-immutability#Policy builders preserve defaults and validation
    // @scenario quality/config-api-immutability#Policy values are immutable
    using namespace nexigen;
    using namespace nexigen::logging;
    static_assert(!std::is_aggregate_v<LoggerPolicyConfig>);
    static_assert(!std::is_aggregate_v<FileLogPolicy>);
    static_assert(!std::is_aggregate_v<RotationConfig>);
    static_assert(!std::is_aggregate_v<ThrottleConfig>);
    static_assert(!std::is_aggregate_v<SpamProtectionConfig>);
    static_assert(!std::is_aggregate_v<metrics::MetricCapacityConfig>);
    static_assert(!std::is_aggregate_v<chrono::HardwareDomainConfig>);

    // Builder defaults match the historical struct defaults.
    const LoggerPolicyConfig policy_defaults{};
    CHECK(policy_defaults.initial_level() == core::LogLevel::Info);
    CHECK(policy_defaults.worker_poll_interval_us() ==
          runtime::WorkerTuning::default_poll_interval_us);
    const auto built_default_policy = LoggerPolicyConfig::Builder{}.build();
    CHECK(built_default_policy.has_value());
    if (built_default_policy) {
        CHECK(built_default_policy->to_string() == policy_defaults.to_string());
    }

    // Builder staging is isolated from previously built immutable values.
    LoggerPolicyConfig::Builder policy_builder;
    policy_builder.set_initial_level(core::LogLevel::Error)
        .set_worker_poll_interval_us(3210U)
        .set_spam_protection(SpamProtectionConfig{}
                                 .with_enable_repeat_suppression(true)
                                 .with_repeat_suppression_window_ms(77U)
                                 .with_max_messages_per_sec_per_shard(9U)
                                 .with_bypass_min_level(core::LogLevel::Warning));
    auto first_policy = policy_builder.build();
    CHECK(first_policy.has_value());
    if (!first_policy) {
        return;
    }
    CHECK(first_policy->initial_level() == core::LogLevel::Error);
    CHECK(first_policy->worker_poll_interval_us() == 3210U);
    CHECK(first_policy->spam_protection().enable_repeat_suppression());
    const LoggerPolicyConfig frozen = *first_policy;
    policy_builder.set_initial_level(core::LogLevel::Fatal);
    const auto second_policy = policy_builder.build();
    CHECK(second_policy.has_value());
    if (second_policy) {
        CHECK(second_policy->initial_level() == core::LogLevel::Fatal);
    }
    CHECK(frozen.initial_level() == core::LogLevel::Error);
    const LoggerPolicyConfig updated = frozen.with_worker_poll_interval_us(999U);
    CHECK(updated.worker_poll_interval_us() == 999U);
    CHECK(frozen.worker_poll_interval_us() == 3210U);

    std::string_view field{};
    SpamProtectionConfig::Builder bad_spam;
    bad_spam.set_bypass_min_level(static_cast<core::LogLevel>(99));
    const auto bad_spam_result = bad_spam.build(&field);
    CHECK(!bad_spam_result.has_value());
    CHECK(bad_spam_result.error() == core::ErrorCode::InvalidArgument);
    CHECK(field == "bypass_min_level");

    field = {};
    ThrottleConfig::Builder bad_throttle;
    bad_throttle.set_enabled(true).set_max_records_per_window(0U).set_window_ns(1000U);
    CHECK(!bad_throttle.build(&field).has_value());
    CHECK(field == "throttle");
    field = {};
    bad_throttle.set_max_records_per_window(5U).set_window_ns(0U);
    CHECK(!bad_throttle.build(&field).has_value());
    CHECK(field == "throttle");

    field = {};
    RotationConfig::Builder bad_rotation;
    bad_rotation.set_kind(static_cast<RotationSchedule>(99));
    CHECK(!bad_rotation.build(&field).has_value());
    CHECK(field == "rotation");
    field = {};
    bad_rotation.set_kind(RotationSchedule::Custom).set_custom_ns(0U);
    CHECK(!bad_rotation.build(&field).has_value());
    CHECK(field == "rotation");

    field = {};
    metrics::MetricCapacityConfig::Builder bad_capacity;
    bad_capacity.set_max_counters(metrics::ValidatedMetricProviderConfig::max_instruments_per_kind +
                                  1U);
    CHECK(!bad_capacity.build(&field).has_value());
    CHECK(field == "capacity");

    field = {};
    chrono::HardwareDomainConfig::Builder bad_domain;
    CHECK(!bad_domain.build(&field).has_value());
    CHECK(field == "domains");
}

void test_policy_json_contracts() {
    // @scenario quality/config-api-immutability#Policy JSON contracts stay unchanged
    using namespace nexigen;
    using namespace nexigen::logging;
    const auto built_frozen =
        LoggerPolicyConfig::Builder{}
            .set_initial_level(core::LogLevel::Error)
            .set_worker_poll_interval_us(3210U)
            .set_spam_protection(SpamProtectionConfig{}
                                     .with_enable_repeat_suppression(true)
                                     .with_repeat_suppression_window_ms(77U)
                                     .with_max_messages_per_sec_per_shard(9U)
                                     .with_bypass_min_level(core::LogLevel::Warning))
            .build();
    CHECK(built_frozen.has_value());
    if (!built_frozen) {
        return;
    }
    const LoggerPolicyConfig frozen = *built_frozen;

    // JSON writers/readers preserve each policy's documented keys and reject
    // non-object documents atomically.
    nlohmann::json policy_json;
    to_json(policy_json, frozen);
    CHECK(policy_json.at("initial_level") == "error");
    CHECK(policy_json.at("worker_poll_interval_us") == 3210);
    CHECK(policy_json.at("spam_protection").is_object());
    const auto policy_back = LoggerPolicyConfig::from_json(policy_json);
    CHECK(policy_back.has_value());
    if (policy_back) {
        CHECK(policy_back->to_string() == frozen.to_string());
    }
    CHECK(!LoggerPolicyConfig::from_json(nlohmann::json::array()).has_value());

    const RotationConfig rotation =
        RotationConfig{}.with_kind(RotationSchedule::Custom).with_custom_ns(42ULL);
    nlohmann::json rotation_json;
    to_json(rotation_json, rotation);
    CHECK(rotation_json.at("kind") == "custom");
    CHECK(rotation_json.at("custom_ns") == 42);
    const auto rotation_back = RotationConfig::from_json(rotation_json);
    CHECK(rotation_back.has_value());
    if (rotation_back) {
        CHECK(rotation_back->to_string() == rotation.to_string());
    }

    const auto built_file_policy = FileLogPolicy::Builder{}
                                       .set_rotation(rotation)
                                       .set_max_file_size_bytes(8192ULL)
                                       .set_max_files(3U)
                                       .set_max_total_bytes(16384ULL)
                                       .build();
    CHECK(built_file_policy.has_value());
    if (!built_file_policy) {
        return;
    }
    const FileLogPolicy file_policy = *built_file_policy;
    nlohmann::json file_policy_json;
    to_json(file_policy_json, file_policy);
    CHECK(file_policy_json.at("rotation").at("kind") == "custom");
    CHECK(file_policy_json.at("max_file_size_bytes") == 8192ULL);
    CHECK(file_policy_json.at("max_files") == 3U);
    const auto file_policy_back = FileLogPolicy::from_json(file_policy_json);
    CHECK(file_policy_back.has_value());
    if (file_policy_back) {
        CHECK(file_policy_back->to_string() == file_policy.to_string());
    }
    CHECK(!FileLogPolicy::from_json(nlohmann::json::array()).has_value());

    const SpamProtectionConfig spam = frozen.spam_protection();
    nlohmann::json spam_json;
    to_json(spam_json, spam);
    const auto spam_back = SpamProtectionConfig::from_json(spam_json);
    CHECK(spam_back.has_value());
    if (spam_back) {
        CHECK(spam_back->to_string() == spam.to_string());
    }

    const ThrottleConfig throttle =
        ThrottleConfig{}.with_enabled(true).with_max_records_per_window(4ULL).with_window_ns(
            100ULL);
    nlohmann::json throttle_json;
    to_json(throttle_json, throttle);
    const auto throttle_back = ThrottleConfig::from_json(throttle_json);
    CHECK(throttle_back.has_value());
    if (throttle_back) {
        CHECK(throttle_back->to_string() == throttle.to_string());
    }

    const metrics::MetricCapacityConfig capacity =
        metrics::MetricCapacityConfig{}.with_max_meters(2U).with_max_counters(4U);
    nlohmann::json capacity_json;
    to_json(capacity_json, capacity);
    CHECK(capacity_json.at("max_meters") == 2U);
    CHECK(capacity_json.at("max_counters") == 4U);
    const auto capacity_back = metrics::MetricCapacityConfig::from_json(capacity_json);
    CHECK(capacity_back.has_value());
    if (capacity_back) {
        CHECK(capacity_back->to_string() == capacity.to_string());
    }

    const auto domain = chrono::HardwareDomainConfig::Builder{}
                            .set_name("phc0")
                            .set_uuid("uuid")
                            .set_access("/dev/ptp0")
                            .set_mode(chrono::DeviceAccessMode::PhcCrossTimestamp)
                            .set_nominal_hz(1000000000ULL)
                            .build();
    CHECK(domain.has_value());
    if (domain) {
        nlohmann::json domain_json;
        to_json(domain_json, *domain);
        CHECK(domain_json.at("name") == "phc0");
        const auto domain_back = chrono::HardwareDomainConfig::from_json(domain_json);
        CHECK(domain_back.has_value());
        if (domain_back) {
            CHECK(domain_back->to_string() == domain->to_string());
        }
        CHECK(!chrono::HardwareDomainConfig::from_json(nlohmann::json::array()).has_value());
    }
}

void test_loader_builders_and_snapshots() {
    // @scenario quality/config-api-immutability#Loader builders support tests and overrides
    // @scenario quality/config-api-immutability#Loader snapshots serialize and format compatibly
    using namespace nexigen;
    std::string_view field{};
    logging::LoggerOptions options =
        logging::LoggerOptions{}
            .with_initial_log_level(core::LogLevel::Warning)
            .with_spsc_ring_buffer_capacity(64U)
            .with_message_capacity(32U)
            .with_max_producer_threads(4U)
            .with_worker_poll_interval_us(500U)
            .with_spam_protection(
                logging::SpamProtectionConfig{}.with_enable_repeat_suppression(true));
    logging::Sinks sinks = logging::Sinks{}.with_file(
        logging::FileSinkSettings{"/tmp/opencode/retirement-sink", 4096ULL});
    logging::Settings::Builder logging_builder;
    logging_builder.set_options(std::move(options))
        .set_sinks(std::move(sinks))
        .set_loaded(true)
        .set_ring_capacity_set(true)
        .set_max_threads_set(true)
        .set_message_capacity_set(true)
        .set_max_file_size_set(true)
        .set_diagnostics({{core::SettingsSource::Local, "field", "message"}});
    const auto logging_settings = logging_builder.build(&field);
    CHECK(logging_settings.has_value());
    if (!logging_settings) {
        return;
    }
    CHECK(logging_settings->loaded() && logging_settings->ring_capacity_set());
    CHECK(logging_settings->sinks().file().has_value());
    CHECK(logging_settings->diagnostics().size() == 1U);
    nlohmann::json logging_json;
    to_json(logging_json, *logging_settings);
    CHECK(logging_json.at("loaded") == true);
    CHECK(logging_json.at("diagnostics").size() == 1U);
    CHECK(logging_settings->to_string().find("loaded=true") != std::string::npos);

    const auto metric_options = metrics::Settings::Options::Builder{}
                                    .set_collect_interval(std::chrono::nanoseconds{1000})
                                    .set_background_cpus(runtime::CpuSet::from_core_mask(0x1ULL))
                                    .set_capacity(metrics::MetricCapacityConfig{})
                                    .set_publish_unchanged(false)
                                    .build();
    CHECK(metric_options.has_value());
    metrics::Settings::Builder metrics_builder;
    if (metric_options) {
        metrics_builder.set_options(*metric_options).set_loaded(true);
    }
    const auto metrics_settings = metrics_builder.build(&field);
    CHECK(metrics_settings.has_value());
    if (metrics_settings) {
        nlohmann::json metrics_json;
        to_json(metrics_json, *metrics_settings);
        CHECK(metrics_json.at("loaded") == true);
    }

    const auto trace_options = tracing::Settings::Options::Builder{}
                                   .set_background_cpus(runtime::CpuSet::from_core_mask(0x1ULL))
                                   .set_max_tracers(8U)
                                   .set_max_spans_per_window(10U)
                                   .set_window_ns(1000U)
                                   .set_worker_poll_interval_us(2000U)
                                   .build();
    CHECK(trace_options.has_value());
    const auto tracing_settings =
        tracing::Settings::Builder{}.set_options(*trace_options).build(&field);
    CHECK(tracing_settings.has_value());
    if (tracing_settings) {
        nlohmann::json tracing_json;
        to_json(tracing_json, *tracing_settings);
        CHECK(tracing_json.at("sinks").is_object());
    }

    const auto chrono_options = chrono::Settings::Options::Builder{}
                                    .set_collect_interval(std::chrono::nanoseconds{1000})
                                    .set_worker_thread(runtime::ThreadSpec{})
                                    .set_kind(chrono::ProviderKind::manual)
                                    .build();
    CHECK(chrono_options.has_value());
    const auto chrono_settings =
        chrono::Settings::Builder{}.set_options(*chrono_options).build(&field);
    CHECK(chrono_settings.has_value());

    const auto claim = app::SupervisionSettings::Claim::Builder{}
                           .set_channel("Nexigen/Test/Claim")
                           .set_event("Nexigen/Test/ClaimEvent")
                           .set_interval(std::chrono::milliseconds{250})
                           .build();
    CHECK(claim.has_value());
    app::SupervisionSettings::Builder supervision_builder;
    if (claim) {
        supervision_builder.set_claim(*claim).set_loaded(true);
    }
    const auto supervision = supervision_builder.build(&field);
    CHECK(supervision.has_value());
    app::Settings::Builder app_builder;
    app_builder.set_app_name("retire-app")
        .set_logging(*logging_settings)
        .set_metrics(*metrics_settings)
        .set_tracing(*tracing_settings)
        .set_chrono(*chrono_settings)
        .set_background_cpus(runtime::CpuSet::from_core_mask(0x1ULL))
        .set_app_id(core::AppId::from_literal("RETR"))
        .set_supervision(*supervision);
    const auto app_settings = app_builder.build(&field);
    CHECK(app_settings.has_value());
    if (app_settings) {
        const app::Settings shared_copy = *app_settings;
        CHECK(&shared_copy.tracing() == &app_settings->tracing());
        nlohmann::json app_json;
        to_json(app_json, *app_settings);
        CHECK(app_json.at("app_name") == "retire-app");
        CHECK(app_settings->to_string().find("retire-app") != std::string::npos);
    }
}

} // namespace

int main() {
    test_console_logger_config();
    test_file_logger_config();
    test_iceoryx2_logger_config();
    test_log_daemon_config();
    test_metrics_configs();
    test_tracing_configs();
    test_chrono_configs();
    test_app_configs();
    test_policy_builders_defaults_and_validation();
    test_policy_json_contracts();
    test_loader_builders_and_snapshots();
    std::printf("config api retirement tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
