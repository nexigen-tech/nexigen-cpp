// Split from app_test.cpp: nexigen::app settings loaders, sink wiring and full coverage.

#include "app_test_support.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <type_traits>

#include <nexigen/contracts/sm_group_status.hpp>
#include <nexigen/logging/null_logger.hpp>

// @scenario app/settings#Loader output has no from_json
static_assert(!has_from_json<app::Settings>::value);

#if defined(NEXIGEN_TEST_HAS_APP_COM)
#include <nexigen/app/detail/application_impl_definitions.hpp>
#endif

void test_settings_loaders() {
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    EnvGuard metrics_mask_env{"NEXIGEN_METRICS_CORE_MASK"};
    EnvGuard trace_mask_env{"NEXIGEN_TRACING_CORE_MASK"};
    EnvGuard tracers_env{"NEXIGEN_TRACING_MAX_TRACERS"};
    EnvGuard spans_env{"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW"};
    EnvGuard window_env{"NEXIGEN_TRACING_WINDOW_NS"};
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    const std::string base = unique_path("app_settings");
    const std::string metrics_path = base + "_metrics.json";
    const std::string tracing_path = base + "_tracing.json";

    write_text(metrics_path,
               R"({"core_mask":1,"max_counters":128,"collect_interval_ns":50000000})");
    metrics::Settings metrics{};
    NX_CHECK(metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    NX_CHECK(metrics.loaded());
    NX_CHECK(metrics.options().background_cpus().empty()); // legacy core_mask ignored
    NX_CHECK(metrics.options().capacity().max_counters() == 128U);
    NX_CHECK(metrics.options().collect_interval() == std::chrono::nanoseconds{50'000'000});

    // The legacy environment mask is ignored too.
    metrics_mask_env.set("4");
    NX_CHECK(metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    NX_CHECK(metrics.options().background_cpus().empty());
    metrics_mask_env.clear();

    // Malformed file: InvalidArgument, defaults, diagnostics.
    write_text(metrics_path, "{");
    NX_CHECK(
        !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    NX_CHECK(!metrics.diagnostics().empty());

    write_text(metrics_path, R"({"max_counters":"many"})");
    NX_CHECK(
        !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());

    // Sink-vocabulary text pins (dedup-sink-plumbing): the retired `sink`
    // diagnostics name the `sinks.file.*` replacement byte-identically.
    write_text(metrics_path, R"({"sink":{"path":1,"append":"x"}})");
    {
        metrics::Settings probe{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, probe).has_value());
        NX_CHECK(probe.diagnostics().size() == 2U);
        NX_CHECK(probe.diagnostics()[0].field == "sink.path");
        NX_CHECK(probe.diagnostics()[0].message == "retired alias for sinks.file.path");
        NX_CHECK(probe.diagnostics()[1].field == "sink.append");
        NX_CHECK(probe.diagnostics()[1].message == "retired alias for sinks.file.append");
    }
    write_text(metrics_path, R"({"sink":7})");
    {
        metrics::Settings probe{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, probe).has_value());
        NX_CHECK(probe.diagnostics().size() == 1U);
        NX_CHECK(probe.diagnostics()[0].field == "sink");
        NX_CHECK(probe.diagnostics()[0].message ==
                 "retired alias for sinks.file; expected a JSON object");
    }

    tracing::Settings tracing{};
    write_text(tracing_path, R"({"core_mask":2,"max_tracers":16,)"
                             R"("max_spans_per_window":100,"window_ns":1000})");
    NX_CHECK(tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
    NX_CHECK(tracing.loaded());
    NX_CHECK(tracing.options().background_cpus().empty()); // legacy core_mask ignored
    NX_CHECK(tracing.options().max_tracers() == 16U);
    NX_CHECK(tracing.options().max_spans_per_window() == 100ULL);
    NX_CHECK(tracing.options().window_ns() == 1000ULL);

    tracers_env.set("32");
    NX_CHECK(tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
    NX_CHECK(tracing.options().max_tracers() == 32U);
    tracers_env.clear();

    write_text(tracing_path, R"({"max_tracers":100})");
    NX_CHECK(
        !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
    NX_CHECK(tracing.options().max_tracers() == 16U); // default after the rejected file

    write_text(tracing_path, R"({"sink":{"path":[],"max_spans_per_window":"x"}})");
    {
        tracing::Settings probe{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, probe).has_value());
        NX_CHECK(probe.diagnostics().size() == 2U);
        NX_CHECK(probe.diagnostics()[0].field == "sink.path");
        NX_CHECK(probe.diagnostics()[0].message == "retired alias for sinks.file.path");
        NX_CHECK(probe.diagnostics()[1].field == "sink.max_spans_per_window");
        NX_CHECK(probe.diagnostics()[1].message ==
                 "retired alias for sinks.file.max_spans_per_window");
    }

    // Unreadable supplied path (a directory) -> SystemError.
    NX_CHECK(
        !tracing::load_tracing_settings(core::SettingsPath{"/tmp/opencode"}, tracing).has_value());
    NX_CHECK(tracing.diagnostics().back().source == core::SettingsSource::Local);

    // Aggregation: one unreadable metrics path is SystemError, defaults kept.
    write_text(tracing_path, R"({"core_mask":2,"max_tracers":16,)"
                             R"("max_spans_per_window":100,"window_ns":1000})");
    app::Settings app_settings{};
    app::AppSettingsPaths paths{};
    paths.metrics.file = "/tmp/opencode";
    paths.tracing.file = tracing_path;
    NX_CHECK(!app::load_app_settings(paths, app_settings).has_value());
    NX_CHECK(app_settings.tracing().options().max_tracers() == 16U);

    paths.metrics.file = metrics_path;
    write_text(metrics_path, R"({"core_mask":1,"max_counters":128})");
    NX_CHECK(app::load_app_settings(paths, app_settings).has_value());

    // Aggregate file-only mode propagates the flag to every subsystem loader.
    write_text(metrics_path, R"({"collect_interval_ns":50000000,"max_counters":128})");
    interval_env.set("111");
    tracers_env.set("32");
    {
        app::Settings isolated{};
        NX_CHECK(app::load_app_settings(paths, isolated, false).has_value());
        NX_CHECK(isolated.metrics().options().collect_interval() ==
                 std::chrono::nanoseconds{50'000'000});
        NX_CHECK(isolated.tracing().options().max_tracers() == 16U);
        NX_CHECK(isolated.metrics().diagnostics().empty());
        NX_CHECK(isolated.tracing().diagnostics().empty());
        app::Settings applied{};
        NX_CHECK(app::load_app_settings(paths, applied).has_value());
        NX_CHECK(applied.metrics().options().collect_interval() == std::chrono::nanoseconds{111});
        NX_CHECK(applied.tracing().options().max_tracers() == 32U);
    }
    interval_env.clear();
    tracers_env.clear();

    const std::string text = app_settings.metrics().to_string();
    NX_CHECK(text.find("worker_thread=") == std::string::npos);
    NX_CHECK(std::format("{}", app_settings.metrics()) == text);
    nlohmann::json json;
    metrics::to_json(json, app_settings.metrics());
    NX_CHECK(!json.contains("worker_thread") && !json.contains("core_mask"));
    NX_CHECK(app_settings.tracing().to_string().find("max_tracers") != std::string::npos);

    // Serialization with non-empty diagnostics (loop branches).
    {
        metrics::Settings metrics_serialized{};
        metrics_serialized = metrics_serialized.with_loaded(true);
        metrics_serialized = metrics_serialized.with_diagnostics(
            {{core::SettingsSource::Local, "core_mask", "bad"}});
        NX_CHECK(metrics_serialized.to_string().find("bad") != std::string::npos);
        nlohmann::json serialized_json;
        metrics::to_json(serialized_json, metrics_serialized);
        NX_CHECK(serialized_json["diagnostics"].size() == 1U);
        tracing::Settings tracing_serialized{};
        tracing_serialized = tracing_serialized.with_loaded(true);
        tracing_serialized = tracing_serialized.with_diagnostics(
            {{core::SettingsSource::Local, "max_tracers", "bad"}});
        NX_CHECK(tracing_serialized.to_string().find("bad") != std::string::npos);
        tracing::to_json(serialized_json, tracing_serialized);
        NX_CHECK(serialized_json["diagnostics"].size() == 1U);
    }

    // @scenario app/validated-settings#Best-effort loaders stay compatible
    // Aggregate InvalidArgument when subsystems load but contain diagnostics.
    {
        write_text(metrics_path, R"({"core_mask":"x"})");
        write_text(tracing_path, R"({"max_tracers":0})");
        app::AppSettingsPaths aggregate_paths{};
        aggregate_paths.metrics.file = metrics_path;
        aggregate_paths.tracing.file = tracing_path;
        app::Settings out{};
        const core::Status status = app::load_app_settings(aggregate_paths, out);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }

    static_cast<void>(std::remove(metrics_path.c_str()));
    static_cast<void>(std::remove(tracing_path.c_str()));
}

void test_settings_sink() {
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    EnvGuard metrics_mask_env{"NEXIGEN_METRICS_CORE_MASK"};
    EnvGuard trace_mask_env{"NEXIGEN_TRACING_CORE_MASK"};
    EnvGuard tracers_env{"NEXIGEN_TRACING_MAX_TRACERS"};
    EnvGuard spans_env{"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW"};
    EnvGuard window_env{"NEXIGEN_TRACING_WINDOW_NS"};
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    const std::string base = unique_path("app_settings_sink");
    const std::string metrics_path = base + "_metrics.json";
    const std::string tracing_path = base + "_tracing.json";

    write_text(metrics_path,
               R"({"sinks":{"file":{"path":"/tmp/app-metrics.jsonl","append":false}}})");
    write_text(tracing_path,
               R"({"sinks":{"file":{"path":"/tmp/app-traces.jsonl","rotation":"Hourly",)"
               R"("max_spans_per_window":10,"window_ns":100}}})");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.sinks().file().path == "/tmp/app-metrics.jsonl");
        NX_CHECK(!metrics.sinks().file().append);
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks().file().path == "/tmp/app-traces.jsonl");
        NX_CHECK(tracing.sinks().file().rotation == tracing::RotationPolicy::Hourly);
        NX_CHECK(tracing.sinks().file().max_spans_per_window == 10ULL);
        NX_CHECK(tracing.sinks().file().window_ns == 100ULL);

        // Provider environment overrides never touch the sink.
        interval_env.set("50000000");
        trace_mask_env.set("3");
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(metrics.sinks().file().path == "/tmp/app-metrics.jsonl");
        NX_CHECK(tracing.sinks().file().path == "/tmp/app-traces.jsonl");
        NX_CHECK(tracing.sinks().file().rotation == tracing::RotationPolicy::Hourly);
        interval_env.clear();
        trace_mask_env.clear();
    }

    // Serialization carries nested sink sections and the formatter matches.
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(metrics.to_string().find("JsonFileMetricSinkConfig") != std::string::npos);
        NX_CHECK(metrics.to_string().find("com=") != std::string::npos);
        NX_CHECK(tracing.to_string().find("JsonFileTraceSinkConfig") != std::string::npos);
        NX_CHECK(tracing.to_string().find("com=") != std::string::npos);
        NX_CHECK(std::format("{}", metrics) == metrics.to_string());
        NX_CHECK(std::format("{}", tracing) == tracing.to_string());

        nlohmann::json json;
        metrics::to_json(json, metrics);
        NX_CHECK(json["sinks"]["file"]["path"] == "/tmp/app-metrics.jsonl");
        NX_CHECK(json["sinks"]["file"]["append"] == false);
        NX_CHECK(json["sinks"].contains("com"));
        NX_CHECK(!json.contains("sink"));
        tracing::to_json(json, tracing);
        NX_CHECK(json["sinks"]["file"]["path"] == "/tmp/app-traces.jsonl");
        NX_CHECK(json["sinks"]["file"]["rotation"] == "Hourly");
        NX_CHECK(json["sinks"]["file"]["max_spans_per_window"] == 10U);
        NX_CHECK(json["sinks"]["file"]["window_ns"] == 100U);
        NX_CHECK(json["sinks"].contains("com"));
        NX_CHECK(!json.contains("sink"));

        app::Settings aggregate{};
        aggregate = aggregate.with_metrics(metrics);
        aggregate = aggregate.with_tracing(tracing);
        app::to_json(json, aggregate);
        NX_CHECK(json["metrics"]["sinks"]["file"]["path"] == "/tmp/app-metrics.jsonl");
        NX_CHECK(json["tracing"]["sinks"]["file"]["path"] == "/tmp/app-traces.jsonl");
        NX_CHECK(json["tracing"]["sinks"]["file"]["rotation"] == "Hourly");
    }

    // Absent sink blocks leave both sink configurations at their defaults.
    write_text(metrics_path, "{}");
    write_text(tracing_path, "{}");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(metrics.sinks().file().path.empty());
        NX_CHECK(metrics.sinks().file().append);
        NX_CHECK(metrics.sinks().com().service_name.empty());
        NX_CHECK(tracing.sinks().file().path.empty());
        NX_CHECK(tracing.sinks().file().rotation == tracing::RotationPolicy::None);
        NX_CHECK(tracing.sinks().file().max_spans_per_window == 0ULL);
        NX_CHECK(tracing.sinks().file().window_ns == 0ULL);
        NX_CHECK(tracing.sinks().com().service_name.empty());
    }

    // An empty path is accepted as "unconfigured", not a diagnostic.
    write_text(metrics_path, R"({"sinks":{"file":{"path":""}}})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.sinks().file().path.empty());
        NX_CHECK(metrics.diagnostics().empty());
    }

    // Invalid rotation is a diagnostic and keeps the default policy.
    write_text(tracing_path,
               R"({"sinks":{"file":{"path":"/tmp/a.jsonl","rotation":"Sometimes"}}})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks().file().path == "/tmp/a.jsonl");
        NX_CHECK(tracing.sinks().file().rotation == tracing::RotationPolicy::None);
        NX_CHECK(tracing.diagnostics().size() == 1U);
        NX_CHECK(tracing.diagnostics()[0].field == "sinks.file.rotation");
    }

    // A non-object sink reports "sinks.file" and keeps defaults.
    write_text(tracing_path, R"({"sinks":{"file":"not-an-object"}})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks().file().path.empty());
        NX_CHECK(tracing.sinks().file().rotation == tracing::RotationPolicy::None);
        NX_CHECK(tracing.diagnostics()[0].field == "sinks.file");
    }

    write_text(metrics_path, R"({"collect_interval_ns":42,"sinks":{"file":"not-an-object"}})");
    {
        metrics::Settings metrics{};
        const core::Status status =
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(metrics.options().collect_interval() == std::chrono::nanoseconds{42});
        NX_CHECK(metrics.diagnostics().size() == 1U);
        NX_CHECK(metrics.diagnostics()[0].field == "sinks.file");
    }

    // Wrong field types name the fields and keep defaults.
    write_text(tracing_path,
               R"({"sinks":{"file":{"max_spans_per_window":"x","window_ns":false}}})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.sinks().file().max_spans_per_window == 0ULL);
        NX_CHECK(tracing.sinks().file().window_ns == 0ULL);
        NX_CHECK(tracing.diagnostics().size() == 2U);
        NX_CHECK(tracing.diagnostics()[0].field == "sinks.file.max_spans_per_window");
        NX_CHECK(tracing.diagnostics()[1].field == "sinks.file.window_ns");
    }

    static_cast<void>(std::remove(metrics_path.c_str()));
    static_cast<void>(std::remove(tracing_path.c_str()));
}

void test_app_settings_full_coverage() {
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    EnvGuard metrics_mask_env{"NEXIGEN_METRICS_CORE_MASK"};
    EnvGuard trace_mask_env{"NEXIGEN_TRACING_CORE_MASK"};
    EnvGuard tracers_env{"NEXIGEN_TRACING_MAX_TRACERS"};
    EnvGuard spans_env{"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW"};
    EnvGuard window_env{"NEXIGEN_TRACING_WINDOW_NS"};
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    const std::string base = unique_path("app_settings_full");
    const std::string metrics_path = base + "_metrics.json";
    const std::string tracing_path = base + "_tracing.json";

    write_text(metrics_path, R"({"collect_interval_ns":123456,"core_mask":3,)"
                             R"("max_meters":1,"max_counters":2,"max_gauges":3,)"
                             R"("max_statistics":4,"max_explicit_histograms":5,)"
                             R"("max_exponential_histograms":6})");
    write_text(tracing_path, R"({"core_mask":7,"max_tracers":64,)"
                             R"("max_spans_per_window":77,"window_ns":88})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.options().collect_interval() == std::chrono::nanoseconds{123456});
        NX_CHECK(metrics.options().background_cpus().empty());
        NX_CHECK(metrics.options().capacity().max_meters() == 1U);
        NX_CHECK(metrics.options().capacity().max_counters() == 2U);
        NX_CHECK(metrics.options().capacity().max_gauges() == 3U);
        NX_CHECK(metrics.options().capacity().max_statistics() == 4U);
        NX_CHECK(metrics.options().capacity().max_explicit_histograms() == 5U);
        NX_CHECK(metrics.options().capacity().max_exponential_histograms() == 6U);
        tracing::Settings tracing{};
        NX_CHECK(
            tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.options().background_cpus().empty());
        NX_CHECK(tracing.options().max_tracers() == 64U);
        NX_CHECK(tracing.options().max_spans_per_window() == 77ULL);
        NX_CHECK(tracing.options().window_ns() == 88ULL);
    }

    // Every metrics key wrong type -> diagnostics, defaults.
    write_text(metrics_path, R"({"collect_interval_ns":"x","core_mask":"x","max_meters":"x",)"
                             R"("max_counters":"x","max_gauges":"x","max_statistics":"x",)"
                             R"("max_explicit_histograms":"x","max_exponential_histograms":"x"})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
        NX_CHECK(metrics.diagnostics().size() >= 7U);
        NX_CHECK(metrics.options().collect_interval() == std::chrono::nanoseconds{0});
    }

    // Tracing invalid values: type errors, max_tracers 0/65, overflow.
    write_text(tracing_path, R"({"core_mask":"x","max_tracers":65,)"
                             R"("max_spans_per_window":"x","window_ns":"x"})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        NX_CHECK(tracing.diagnostics().size() >= 3U);
        // The out-of-range max_tracers diagnostic names the unified 1..64 range.
        bool saw_range = false;
        for (const auto& diagnostic : tracing.diagnostics()) {
            if (diagnostic.field == "max_tracers") {
                saw_range = diagnostic.message.find("1..64") != std::string::npos;
            }
        }
        NX_CHECK(saw_range);
    }
    write_text(tracing_path, R"({"max_tracers":0})");
    {
        tracing::Settings tracing{};
        NX_CHECK(
            !tracing::load_tracing_settings(core::SettingsPath{tracing_path}, tracing).has_value());
        // Zero is out of range too, and reports the same unified message.
        bool saw_range = false;
        for (const auto& diagnostic : tracing.diagnostics()) {
            if (diagnostic.field == "max_tracers") {
                saw_range = diagnostic.message.find("1..64") != std::string::npos;
            }
        }
        NX_CHECK(saw_range);
    }
    write_text(metrics_path, R"({"collect_interval_ns":18446744073709551615})");
    {
        metrics::Settings metrics{};
        NX_CHECK(
            !metrics::load_metrics_settings(core::SettingsPath{metrics_path}, metrics).has_value());
    }

    // Unreadable paths on both subsystems.
    {
        metrics::Settings metrics{};
        const core::Status status =
            metrics::load_metrics_settings(core::SettingsPath{"/tmp/opencode"}, metrics);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::SystemError);
        tracing::Settings tracing{};
        const core::Status tracing_status =
            tracing::load_tracing_settings(core::SettingsPath{"/tmp/opencode"}, tracing);
        NX_CHECK(!tracing_status.has_value());
        NX_CHECK(tracing_status.error() == core::ErrorCode::SystemError);
    }

    // Environment: every variable, valid and invalid.
    interval_env.set("50000000");
    metrics_mask_env.set("9");
    trace_mask_env.set("10");
    tracers_env.set("32");
    spans_env.set("100");
    window_env.set("200");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(metrics::load_metrics_settings(core::SettingsPath{}, metrics).has_value());
        NX_CHECK(tracing::load_tracing_settings(core::SettingsPath{}, tracing).has_value());
        NX_CHECK(metrics.options().collect_interval() == std::chrono::nanoseconds{50'000'000});
        // Legacy core-mask variables are ignored.
        NX_CHECK(metrics.options().background_cpus().empty());
        NX_CHECK(tracing.options().background_cpus().empty());
        NX_CHECK(tracing.options().max_tracers() == 32U);
        NX_CHECK(tracing.options().max_spans_per_window() == 100ULL);
        NX_CHECK(tracing.options().window_ns() == 200ULL);
    }
    interval_env.set("x");
    metrics_mask_env.set("x");
    trace_mask_env.set("x");
    tracers_env.set("65");
    spans_env.set("x");
    window_env.set("x");
    {
        metrics::Settings metrics{};
        tracing::Settings tracing{};
        NX_CHECK(!metrics::load_metrics_settings(core::SettingsPath{}, metrics).has_value());
        NX_CHECK(!tracing::load_tracing_settings(core::SettingsPath{}, tracing).has_value());
        NX_CHECK(metrics.diagnostics().size() == 1U); // interval only
        NX_CHECK(tracing.diagnostics().size() == 3U); // tracers/spans/window only
    }
    interval_env.clear();
    metrics_mask_env.clear();
    trace_mask_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    // Serialization of all four aggregate types.
    app::Settings aggregate{};
    aggregate = aggregate.with_metrics(metrics::Settings{});
    aggregate = aggregate.with_tracing(tracing::Settings{});
    aggregate = aggregate.with_logging(logging::Settings{});
    const std::string metrics_text = aggregate.metrics().to_string();
    NX_CHECK(metrics_text.find("Settings") != std::string::npos);
    NX_CHECK(std::format("{}", aggregate.metrics()) == metrics_text);
    const std::string tracing_text = aggregate.tracing().to_string();
    NX_CHECK(tracing_text.find("Settings") != std::string::npos);
    NX_CHECK(std::format("{}", aggregate.tracing()) == tracing_text);
    const app::AppSettingsPaths path_texts{{"g-log"}, {"g-met"}, {"g-tra"}, {"g-chr"}, {"g-sup"}};
    NX_CHECK(path_texts.to_string().find("g-met") != std::string::npos);
    NX_CHECK(std::format("{}", path_texts).find("g-tra") != std::string::npos);
    NX_CHECK(aggregate.to_string().find("Settings") != std::string::npos);
    NX_CHECK(std::format("{}", aggregate).find("Settings") != std::string::npos);
    {
        auto cpus = aggregate.background_cpus();
        NX_CHECK(cpus.add(1).has_value());
        aggregate = aggregate.with_background_cpus(std::move(cpus));
    }
    NX_CHECK(aggregate.to_string().find("background_cpus") != std::string::npos);
    nlohmann::json json;
    app::to_json(json, aggregate);
    NX_CHECK(json.contains("logging") && json.contains("metrics") && json.contains("tracing"));
    NX_CHECK(json.contains("chrono") && json.contains("supervision"));
    NX_CHECK(json["background_cpus"][0] == 1U);
    app::to_json(json, path_texts);
    NX_CHECK(json["metrics"]["file"] == "g-met");
    NX_CHECK(json["supervision"]["file"] == "g-sup");
    {
        app::AppSettingsPaths round_trip{};
        const nlohmann::json paths_json = path_texts;
        app::from_json(paths_json, round_trip);
        NX_CHECK(round_trip.chrono.file == "g-chr");
        NX_CHECK(round_trip.supervision.file == "g-sup");
    }
    {
        // A non-object document is ignored: the reader leaves the destination
        // unchanged (ADR 0033 moved the body out of the header).
        app::AppSettingsPaths untouched{};
        untouched.metrics.file = "keep-me";
        app::from_json(nlohmann::json{nullptr}, untouched);
        NX_CHECK(untouched.metrics.file == "keep-me");
    }

    // Aggregate worst status: clean logging + unreadable metrics.
    app::AppSettingsPaths worst{};
    worst.metrics.file = "/tmp/opencode";
    app::Settings loaded{};
    const core::Status worst_status = app::load_app_settings(worst, loaded);
    NX_CHECK(!worst_status.has_value());
    NX_CHECK(worst_status.error() == core::ErrorCode::SystemError);

    static_cast<void>(std::remove(metrics_path.c_str()));
    static_cast<void>(std::remove(tracing_path.c_str()));

    // Application-level background pool loader.
    const std::string application_path = base + "_application.json";
    app::Settings application{};
    NX_CHECK(app::load_application_settings(core::SettingsPath{}, application).has_value());
    NX_CHECK(application.background_cpus().empty());
    write_text(application_path, R"({"background_cpus":[1,3]})");
    NX_CHECK(app::load_application_settings(core::SettingsPath{application_path}, application)
                 .has_value());
    NX_CHECK(application.background_cpus().count() == 2U);
    NX_CHECK(application.background_cpus().contains(1U));
    NX_CHECK(application.background_cpus().contains(3U));
    write_text(application_path, R"({"background_cpus":[1,1]})");
    NX_CHECK(!app::load_application_settings(core::SettingsPath{application_path}, application)
                  .has_value());
    write_text(application_path, "{");
    NX_CHECK(!app::load_application_settings(core::SettingsPath{application_path}, application)
                  .has_value());

    // A present directory is FileRead::Failed -> SystemError, not Absent.
    const core::Status failed_status =
        app::load_application_settings(core::SettingsPath{"/tmp/opencode"}, application);
    NX_CHECK(!failed_status.has_value());
    NX_CHECK(failed_status.error() == core::ErrorCode::SystemError);

    // A valid document without `background_cpus` resets the pool to the default.
    application = application.with_background_cpus(nexigen::runtime::CpuSet{});
    {
        auto cpus = application.background_cpus();
        NX_CHECK(cpus.add(5).has_value());
        application = application.with_background_cpus(std::move(cpus));
    }
    write_text(application_path, R"({"unrelated":true})");
    NX_CHECK(app::load_application_settings(core::SettingsPath{application_path}, application)
                 .has_value());
    NX_CHECK(application.background_cpus().empty());

    application = application.with_background_cpus(nexigen::runtime::CpuSet{});
    NX_CHECK(app::load_application_settings(
                 core::SettingsPath{"/tmp/opencode/nexigen-absent-application.json"}, application)
                 .has_value());
    static_cast<void>(std::remove(application_path.c_str()));
}

void test_settings_compatibility() {
    // @scenario app/validated-settings#Existing app/settings behavior and schemas stay unchanged
    static_assert(!std::is_aggregate_v<app::Settings>);
    static_assert(!std::is_default_constructible_v<app::ValidatedAppSettings>);
    // Immutable updates replace fields through module-owned helpers; tracing
    // travels through `with_tracing` and shares published storage.
    app::Settings positioned{};
    positioned = positioned.with_tracing(nexigen::tracing::Settings{});
    NX_CHECK(!positioned.tracing().loaded());
    // The published value is shared: a copy reads the same immutable object
    // (spec `app/settings`, scenario "A merged tracing value is published
    // before it is read").
    nexigen::tracing::Settings published{};
    published = published.with_loaded(true);
    published = published.with_options(published.options().with_max_tracers(7U));
    positioned = positioned.with_tracing(published);
    const app::Settings shared_copy = positioned;
    // @scenario app/settings#A merged tracing value is published before it is read
    NX_CHECK(&shared_copy.tracing() == &positioned.tracing());
    NX_CHECK(shared_copy.tracing().options().max_tracers() == 7U);
    // @scenario app/settings#App name is set on the aggregate
    NX_CHECK(app::Settings::create("svc").app_name() == "svc");
    NX_CHECK(app::Settings::create("svc").to_string().find("svc") != std::string::npos);
    const app::Settings unnamed{};
    // @scenario app/settings#Empty app name is allowed
    NX_CHECK(unnamed.app_name().empty());
    const app::Settings named = app::Settings::create("svc");
    const std::string named_text = named.to_string();
    // @scenario app/settings#App name renders and serializes
    NX_CHECK(named_text.find("svc") != std::string::npos);
    NX_CHECK(std::format("{}", named) == named_text);
    nlohmann::json named_json;
    app::to_json(named_json, named);
    NX_CHECK(named_json.at("app_name") == "svc");

    app::Settings identified{};
    // @scenario app/settings#Unset identifier is allowed
    NX_CHECK(identified.app_id().empty());
    identified = identified.with_app_id(nexigen::core::AppId::from_literal("CN_LOOP_1"));
    // @scenario app/settings#Identifier is set on the aggregate
    NX_CHECK(identified.to_string().find("CN_LOOP_1") != std::string::npos);
    const nlohmann::json document = identified;
    // @scenario app/settings#Identifier renders and serializes
    NX_CHECK(std::format("{}", identified) == identified.to_string());
    NX_CHECK(document.at("app_id") == "CN_LOOP_1");
}

void test_supervision_settings() {
    // Defaults: every override empty, claim off, not loaded, no diagnostic.
    app::SupervisionSettings settings{};
    NX_CHECK(settings.checkpoint_service().empty());
    NX_CHECK(settings.health_service().empty());
    NX_CHECK(settings.claim().channel().empty());
    NX_CHECK(settings.claim().event().empty());
    NX_CHECK(settings.claim().interval() == std::chrono::milliseconds{1000});
    NX_CHECK(!settings.loaded());
    NX_CHECK(settings.diagnostics().empty());

    settings = settings.with_checkpoint_service("Nexigen/PHM/SIM_RECV");
    settings = settings.with_health_service("Nexigen/PHM/SIM_RECV/health");
    settings = settings.with_claim(settings.claim().with_channel("Nexigen/PHM/Claim"));
    settings = settings.with_claim(settings.claim().with_event("Nexigen/PHM/ClaimEvent"));
    settings = settings.with_claim(settings.claim().with_interval(std::chrono::milliseconds{250}));
    settings = settings.with_function_group("Simulation");
    settings = settings.with_trigger_service("Nexigen/SM/TriggerIn");
    settings = settings.with_loaded(true);

    const std::string text = settings.to_string();
    for (const std::string_view token :
         {"SupervisionSettings", "checkpoint_service", "health_service", "claim", "function_group",
          "trigger_service", "loaded", "diagnostics"}) {
        // @scenario app/settings#Supervision settings render and serialize
        NX_CHECK(text.find(token) != std::string::npos);
    }
    NX_CHECK(std::format("{}", settings) == text);
    NX_CHECK(std::format("{}", settings.claim()) == settings.claim().to_string());

    nlohmann::json json;
    app::to_json(json, settings);
    NX_CHECK(json["checkpoint_service"] == "Nexigen/PHM/SIM_RECV");
    NX_CHECK(json["health_service"] == "Nexigen/PHM/SIM_RECV/health");
    NX_CHECK(json["claim"]["channel"] == "Nexigen/PHM/Claim");
    NX_CHECK(json["claim"]["event"] == "Nexigen/PHM/ClaimEvent");
    NX_CHECK(json["claim"]["interval_ms"] == 250);
    NX_CHECK(json["function_group"] == "Simulation");
    NX_CHECK(json["trigger_service"] == "Nexigen/SM/TriggerIn");
    NX_CHECK(json["loaded"] == true);

    const auto parsed_supervision = app::SupervisionSettings::from_json(json);
    NX_CHECK(parsed_supervision.has_value());
    if (parsed_supervision) {
        const app::SupervisionSettings& round_trip = *parsed_supervision;
        NX_CHECK(round_trip.checkpoint_service() == settings.checkpoint_service());
        NX_CHECK(round_trip.health_service() == settings.health_service());
        NX_CHECK(round_trip.claim().channel() == settings.claim().channel());
        NX_CHECK(round_trip.claim().event() == settings.claim().event());
        NX_CHECK(round_trip.claim().interval() == settings.claim().interval());
        NX_CHECK(round_trip.function_group() == settings.function_group());
        NX_CHECK(round_trip.trigger_service() == settings.trigger_service());
    }

    // Hostile JSON is rejected atomically under JSON_NOEXCEPTION=1.
    // @scenario app/settings#Hostile JSON leaves settings unchanged
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json{nullptr}).has_value());
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json{{"checkpoint_service", 1}})
                  .has_value());
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json{{"claim", "not-an-object"}})
                  .has_value());
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json{{"claim", {{"interval_ms", -4}}}})
                  .has_value());
    // All-or-nothing across known fields: one valid and one invalid field fails.
    NX_CHECK(
        !app::SupervisionSettings::from_json(
             nlohmann::json{{"checkpoint_service", "Nexigen/PHM/PARTIAL"}, {"health_service", 9}})
             .has_value());
    // Unknown fields are ignored while every present known field parses.
    const auto merged = app::SupervisionSettings::from_json(
        nlohmann::json{{"unknown", 7}, {"checkpoint_service", "Nexigen/PHM/MERGED"}});
    NX_CHECK(merged.has_value());
    if (merged) {
        NX_CHECK(merged->checkpoint_service() == "Nexigen/PHM/MERGED");
        NX_CHECK(merged->health_service().empty());
    }
    // Oversized unsigned interval is rejected without partial claim updates.
    NX_CHECK(
        !app::SupervisionSettings::from_json(
             nlohmann::json{
                 {"claim", {{"channel", "changed"}, {"interval_ms", 18446744073709551615ULL}}}})
             .has_value());
    // Direct Claim reader keeps the same strict atomic rules.
    const auto parsed_claim = app::SupervisionSettings::Claim::from_json(
        nlohmann::json{{"channel", "Nexigen/PHM/Claim"}, {"interval_ms", 250}});
    NX_CHECK(parsed_claim.has_value());
    if (parsed_claim) {
        NX_CHECK(parsed_claim->channel() == "Nexigen/PHM/Claim" &&
                 parsed_claim->interval() == std::chrono::milliseconds{250});
    }
    NX_CHECK(!app::SupervisionSettings::Claim::from_json(
                  nlohmann::json{{"channel", "changed"}, {"event", 3}})
                  .has_value());

    // Absent interval_ms takes the documented default; valid unsigned values
    // apply and mistyped or negative ones are rejected atomically.
    const auto claim_channel =
        app::SupervisionSettings::Claim::from_json(nlohmann::json{{"channel", "only-channel"}});
    NX_CHECK(claim_channel.has_value());
    if (claim_channel) {
        NX_CHECK(claim_channel->channel() == "only-channel");
        NX_CHECK(claim_channel->interval() == std::chrono::milliseconds{1000});
    }
    NX_CHECK(
        !app::SupervisionSettings::Claim::from_json(nlohmann::json{{"interval_ms", "not-a-number"}})
             .has_value());
    NX_CHECK(!app::SupervisionSettings::Claim::from_json(nlohmann::json{{"interval_ms", -5}})
                  .has_value());
    const auto parsed_interval = app::SupervisionSettings::Claim::from_json(
        nlohmann::json{{"interval_ms", nlohmann::json(321U)}});
    NX_CHECK(parsed_interval.has_value());
    if (parsed_interval) {
        NX_CHECK(parsed_interval->interval() == std::chrono::milliseconds{321});
        NX_CHECK(parsed_interval->channel().empty());
    }

    // Missing file: unloaded, empty, no diagnostic.
    const std::string base = unique_path("supervision_missing");
    app::SupervisionSettings missing{};
    missing = missing.with_checkpoint_service("stale");
    NX_CHECK(
        app::load_supervision_settings(core::SettingsPath{base + ".json"}, missing).has_value());
    // @scenario app/settings#Missing file leaves supervision unloaded
    NX_CHECK(!missing.loaded());
    NX_CHECK(missing.checkpoint_service().empty());
    NX_CHECK(missing.diagnostics().empty());

    // Present file: every override merged and loaded.
    const std::string path = base + ".json";
    write_text(path, R"({"checkpoint_service":"Nexigen/PHM/OVR",)"
                     R"("health_service":"Nexigen/PHM/OVR/health",)"
                     R"("claim":{"channel":"Nexigen/PHM/Claim","event":"Nexigen/PHM/ClaimEvent",)"
                     R"("interval_ms":321},)"
                     R"("function_group":"Simulation","trigger_service":"Nexigen/SM/TriggerIn"})");
    app::SupervisionSettings loaded{};
    NX_CHECK(app::load_supervision_settings(core::SettingsPath{path}, loaded).has_value());
    NX_CHECK(loaded.loaded());
    NX_CHECK(loaded.checkpoint_service() == "Nexigen/PHM/OVR");
    NX_CHECK(loaded.claim().interval() == std::chrono::milliseconds{321});
    NX_CHECK(loaded.function_group() == "Simulation");
    NX_CHECK(loaded.diagnostics().empty());

    // The aggregate loader delegates to the supervision loader.
    app::AppSettingsPaths aggregate_paths{};
    aggregate_paths.supervision.file = path;
    app::Settings aggregate{};
    NX_CHECK(app::load_app_settings(aggregate_paths, aggregate).has_value());
    NX_CHECK(aggregate.supervision().loaded());
    NX_CHECK(aggregate.supervision().checkpoint_service() == "Nexigen/PHM/OVR");

    // A rejected field keeps the previous value and reports InvalidArgument.
    write_text(path, R"({"checkpoint_service":3,"health_service":"Nexigen/PHM/OK/health"})");
    app::SupervisionSettings degraded{};
    const core::Status status = app::load_supervision_settings(core::SettingsPath{path}, degraded);
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(degraded.checkpoint_service().empty());
    NX_CHECK(degraded.health_service() == "Nexigen/PHM/OK/health");
    NX_CHECK(!degraded.diagnostics().empty());
    NX_CHECK(degraded.diagnostics()[0].field == "checkpoint_service");

    // A non-object claim reports the expected-object diagnostic.
    write_text(path, R"({"claim":"not-an-object"})");
    app::SupervisionSettings bad_claim{};
    const core::Status claim_status =
        app::load_supervision_settings(core::SettingsPath{path}, bad_claim);
    NX_CHECK(!claim_status.has_value());
    NX_CHECK(claim_status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(bad_claim.diagnostics().size() == 1U);
    NX_CHECK(bad_claim.diagnostics()[0].field == "claim");
    NX_CHECK(bad_claim.diagnostics()[0].message == "expected a JSON object");

    // A non-object document reports the document diagnostic.
    write_text(path, R"("not-an-object")");
    app::SupervisionSettings bad_document{};
    const core::Status document_status =
        app::load_supervision_settings(core::SettingsPath{path}, bad_document);
    NX_CHECK(!document_status.has_value());
    NX_CHECK(document_status.error() == core::ErrorCode::InvalidArgument);
    NX_CHECK(bad_document.diagnostics().size() == 1U);
    NX_CHECK(bad_document.diagnostics()[0].field.empty());
    NX_CHECK(bad_document.diagnostics()[0].message == "document is not a JSON object");

    // Multiple diagnostics render "; "-separated and serialize as an array.
    app::SupervisionSettings multi{};
    multi = multi.with_diagnostics({{core::SettingsSource::Local, "first", "one"},
                                    {core::SettingsSource::Local, "second", "two"}});
    const std::string multi_text = multi.to_string();
    NX_CHECK(multi_text.find("one); SettingsDiagnostic") != std::string::npos);
    NX_CHECK(multi_text.find("two") != std::string::npos);
    nlohmann::json multi_json;
    app::to_json(multi_json, multi);
    NX_CHECK(multi_json["diagnostics"].size() == 2U);
    NX_CHECK(multi_json["diagnostics"][0]["field"] == "first");
    NX_CHECK(multi_json["diagnostics"][1]["field"] == "second");

    static_cast<void>(std::remove(path.c_str()));

    // Builder-seed and static JSON rejection branches.
    app::SupervisionSettings::Claim::Builder claim_builder(settings.claim());
    claim_builder.set_channel("Nexigen/Test/Claim")
        .set_event("Nexigen/Test/ClaimEvent")
        .set_interval(std::chrono::milliseconds{10});
    std::string_view field{};
    const auto built_claim = claim_builder.build(&field);
    NX_CHECK(built_claim.has_value());
    field = {};
    NX_CHECK(
        !app::SupervisionSettings::Claim::from_json(nlohmann::json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(!app::SupervisionSettings::Claim::from_json(nlohmann::json{{"channel", 7}}, &field)
                  .has_value());
    NX_CHECK(field == "channel");
    field = {};
    NX_CHECK(!app::SupervisionSettings::Claim::from_json(nlohmann::json{{"event", 7}}, &field)
                  .has_value());
    NX_CHECK(field == "event");
    field = {};
    NX_CHECK(
        !app::SupervisionSettings::Claim::from_json(nlohmann::json{{"interval_ms", "x"}}, &field)
             .has_value());
    NX_CHECK(field == "interval_ms");
    field = {};
    NX_CHECK(
        !app::SupervisionSettings::Claim::from_json(nlohmann::json{{"interval_ms", -1}}, &field)
             .has_value());
    NX_CHECK(field == "interval_ms");
    field = {};
    NX_CHECK(!app::SupervisionSettings::Claim::from_json(
                  nlohmann::json{{"interval_ms", 18446744073709551615ULL}}, &field)
                  .has_value());
    NX_CHECK(field == "interval_ms");

    field = {};
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json{{"checkpoint_service", 7}}, &field)
                  .has_value());
    NX_CHECK(!field.empty());
    field = {};
    NX_CHECK(!app::SupervisionSettings::from_json(
                  nlohmann::json{{"checkpoint_service", "ok"}, {"health_service", 7}}, &field)
                  .has_value());
    field = {};
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json{{"checkpoint_service", "ok"},
                                                                 {"health_service", "ok"},
                                                                 {"function_group", 7}},
                                                  &field)
                  .has_value());
    field = {};
    NX_CHECK(!app::SupervisionSettings::from_json(nlohmann::json{{"checkpoint_service", "ok"},
                                                                 {"health_service", "ok"},
                                                                 {"function_group", "ok"},
                                                                 {"trigger_service", 7}},
                                                  &field)
                  .has_value());
    field = {};
    NX_CHECK(
        !app::SupervisionSettings::from_json(nlohmann::json{{"loaded", 7}}, &field).has_value());
    NX_CHECK(field == "loaded");
}

// clang-format off
// @scenario quality/config-api-immutability#App tracing storage and supervision updates stay controlled
// clang-format on
void test_validated_settings_types() {
    // @scenario app/validated-settings#Validated app/supervision types live in existing headers
    static_assert(!std::is_default_constructible_v<app::ValidatedSupervisionSettings>);
    static_assert(!std::is_default_constructible_v<app::ValidatedAppSettings>);

    app::SupervisionSettings raw_supervision{};
    raw_supervision = raw_supervision.with_checkpoint_service("Nexigen/run-42/PHM/APP");
    raw_supervision = raw_supervision.with_health_service("Nexigen/run-42/PHM/APP/health");
    raw_supervision = raw_supervision.with_claim(
        raw_supervision.claim().with_channel("Nexigen/run-42/PHM/Claim"));
    raw_supervision = raw_supervision.with_claim(
        raw_supervision.claim().with_event("Nexigen/run-42/PHM/ClaimEvent"));
    raw_supervision = raw_supervision.with_claim(
        raw_supervision.claim().with_interval(std::chrono::milliseconds{250}));
    raw_supervision = raw_supervision.with_function_group("Simulation");
    raw_supervision = raw_supervision.with_trigger_service("Nexigen/run-42/SM/TriggerIn");
    raw_supervision = raw_supervision.with_loaded(true);

    // @scenario app/validated-settings#Valid factories preserve clean settings
    const auto validated_supervision = app::make_validated_supervision_settings(raw_supervision);
    NX_CHECK(validated_supervision.has_value());
    if (validated_supervision.has_value()) {
        NX_CHECK(validated_supervision->checkpoint_service() ==
                 raw_supervision.checkpoint_service());
        NX_CHECK(validated_supervision->health_service() == raw_supervision.health_service());
        NX_CHECK(validated_supervision->claim().channel() == raw_supervision.claim().channel());
        NX_CHECK(validated_supervision->claim().event() == raw_supervision.claim().event());
        NX_CHECK(validated_supervision->claim().interval() == raw_supervision.claim().interval());
        NX_CHECK(validated_supervision->function_group() == raw_supervision.function_group());
        NX_CHECK(validated_supervision->trigger_service() == raw_supervision.trigger_service());
        NX_CHECK(validated_supervision->loaded() == raw_supervision.loaded());
        NX_CHECK(validated_supervision->to_string() == raw_supervision.to_string());
        NX_CHECK(app::to_string(*validated_supervision) == raw_supervision.to_string());
        NX_CHECK(std::format("{}", *validated_supervision) == raw_supervision.to_string());
        nlohmann::json raw_json;
        app::to_json(raw_json, raw_supervision);
        nlohmann::json validated_json;
        app::to_json(validated_json, *validated_supervision);
        NX_CHECK(raw_json == validated_json);

        // @scenario app/validated-settings#Validated values are immutable
        auto mutable_source = raw_supervision;
        const app::ValidatedSupervisionSettings copied{*validated_supervision};
        const app::ValidatedSupervisionSettings moved{*validated_supervision};
        mutable_source = mutable_source.with_checkpoint_service("changed");
        mutable_source = mutable_source.with_claim(
            mutable_source.claim().with_interval(std::chrono::milliseconds{999}));
        mutable_source = mutable_source.with_function_group("Changed");
        NX_CHECK(copied.checkpoint_service() == "Nexigen/run-42/PHM/APP");
        NX_CHECK(copied.claim().interval() == std::chrono::milliseconds{250});
        NX_CHECK(moved.function_group() == "Simulation");
    }

    // @scenario app/validated-settings#Invalid or diagnosed settings fail atomically
    {
        app::SupervisionSettings diagnosed = raw_supervision.with_diagnostics(
            {{core::SettingsSource::Local, "checkpoint_service", "bad"}});
        std::string_view field{};
        const auto rejected = app::make_validated_supervision_settings(diagnosed, &field);
        NX_CHECK(!rejected.has_value());
        NX_CHECK(rejected.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(field == "checkpoint_service");

        diagnosed = raw_supervision.with_diagnostics({{core::SettingsSource::Local, "", "bad"}});
        field = {};
        const auto rejected_unnamed = app::make_validated_supervision_settings(diagnosed, &field);
        NX_CHECK(!rejected_unnamed.has_value());
        NX_CHECK(field == "supervision");

        app::SupervisionSettings negative_claim = raw_supervision;
        negative_claim = negative_claim.with_claim(
            negative_claim.claim().with_interval(std::chrono::milliseconds{-1}));
        field = {};
        const auto rejected_claim =
            app::make_validated_supervision_settings(negative_claim, &field);
        NX_CHECK(!rejected_claim.has_value());
        NX_CHECK(rejected_claim.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(field == "claim.interval");

        app::SupervisionSettings long_group = raw_supervision;
        long_group = long_group.with_function_group(
            std::string(nexigen::contracts::kSmStatusNameBytes + 1U, 'G'));
        field = {};
        const auto rejected_group = app::make_validated_supervision_settings(long_group, &field);
        NX_CHECK(!rejected_group.has_value());
        NX_CHECK(rejected_group.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(field == "function_group");
    }

    app::Settings raw_app{};
    raw_app = raw_app.with_app_name("validated_app");
    if (auto id = core::AppId::create("VAPID"); id) {
        raw_app = raw_app.with_app_id(*id);
    }
    raw_app = raw_app.with_background_cpus(nexigen::runtime::CpuSet::from_core_mask(0x5ULL));
    raw_app = raw_app.with_logging(raw_app.logging().with_loaded(true).with_options(
        raw_app.logging().options().with_initial_log_level(core::LogLevel::Debug)));
    raw_app = raw_app.with_metrics(raw_app.metrics().with_loaded(true));
    raw_app = raw_app.with_chrono(raw_app.chrono().with_loaded(true));
    raw_app = raw_app.with_tracing(tracing::Settings{});
    raw_app = raw_app.with_supervision(raw_supervision);

    const auto validated_app = app::make_validated_app_settings(raw_app);
    NX_CHECK(validated_app.has_value());
    NX_CHECK(app::validate_app_settings(raw_app).has_value());
    if (validated_app.has_value()) {
        NX_CHECK(validated_app->app_name() == raw_app.app_name());
        NX_CHECK(validated_app->app_id() == raw_app.app_id());
        NX_CHECK(validated_app->background_cpus() == raw_app.background_cpus());
        NX_CHECK(validated_app->logging().options().initial_log_level() == core::LogLevel::Debug);
        NX_CHECK(validated_app->metrics().loaded());
        NX_CHECK(validated_app->chrono().loaded());
        NX_CHECK(validated_app->supervision().function_group() == "Simulation");
        NX_CHECK(&validated_app->tracing() == &raw_app.tracing());
        NX_CHECK(validated_app->to_string() == raw_app.to_string());
        NX_CHECK(app::to_string(*validated_app) == raw_app.to_string());
        NX_CHECK(std::format("{}", *validated_app) == raw_app.to_string());
        nlohmann::json raw_json;
        app::to_json(raw_json, raw_app);
        nlohmann::json validated_json;
        app::to_json(validated_json, *validated_app);
        NX_CHECK(raw_json == validated_json);

        const app::ValidatedAppSettings copied{*validated_app};
        NX_CHECK(&copied.tracing() == &validated_app->tracing());
        auto mutable_app = raw_app;
        mutable_app = mutable_app.with_app_name("mutated");
        mutable_app = mutable_app.with_logging(mutable_app.logging().with_options(
            mutable_app.logging().options().with_initial_log_level(core::LogLevel::Error)));
        mutable_app =
            mutable_app.with_supervision(mutable_app.supervision().with_function_group("Other"));
        mutable_app = mutable_app.with_tracing(tracing::Settings{});
        NX_CHECK(validated_app->app_name() == "validated_app");
        NX_CHECK(validated_app->logging().options().initial_log_level() == core::LogLevel::Debug);
        NX_CHECK(validated_app->supervision().function_group() == "Simulation");
        NX_CHECK(&validated_app->tracing() != &mutable_app.tracing());

        auto diagnosed_logging = raw_app.with_logging(raw_app.logging().with_diagnostics(
            {{core::SettingsSource::Local, "initial_log_level", "bad"}}));
        std::string_view field{};
        const auto rejected_logging = app::make_validated_app_settings(diagnosed_logging, &field);
        NX_CHECK(!rejected_logging.has_value());
        NX_CHECK(rejected_logging.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(field == "initial_log_level");
        NX_CHECK(!app::validate_app_settings(diagnosed_logging).has_value());

        auto diagnosed_metrics = raw_app.with_metrics(raw_app.metrics().with_diagnostics(
            {{core::SettingsSource::Local, "max_counters", "bad"}}));
        field = {};
        const auto rejected_metrics = app::make_validated_app_settings(diagnosed_metrics, &field);
        NX_CHECK(!rejected_metrics.has_value());
        NX_CHECK(field == "max_counters");

        auto diagnosed_tracing = raw_app.with_tracing(raw_app.tracing().with_diagnostics(
            {{core::SettingsSource::Local, "max_tracers", "bad"}}));
        field = {};
        const auto rejected_tracing = app::make_validated_app_settings(diagnosed_tracing, &field);
        NX_CHECK(!rejected_tracing.has_value());
        NX_CHECK(field == "max_tracers");

        auto diagnosed_chrono = raw_app.with_chrono(raw_app.chrono().with_diagnostics(
            {{core::SettingsSource::Local, "segment_name", "bad"}}));
        field = {};
        const auto rejected_chrono = app::make_validated_app_settings(diagnosed_chrono, &field);
        NX_CHECK(!rejected_chrono.has_value());
        NX_CHECK(field == "segment_name");

        auto diagnosed_supervision =
            raw_app.with_supervision(raw_app.supervision().with_diagnostics(
                {{core::SettingsSource::Local, "function_group", "bad"}}));
        field = {};
        const auto rejected_supervision =
            app::make_validated_app_settings(diagnosed_supervision, &field);
        NX_CHECK(!rejected_supervision.has_value());
        NX_CHECK(field == "function_group");
    }
}

// @scenario quality/config-api-immutability#Strict boundary still composes over immutable snapshots
void test_validated_settings_loaders() {
    const std::string base = unique_path("validated_settings_loaders");
    std::error_code error;
    std::filesystem::remove_all(base, error);
    std::filesystem::create_directories(base, error);

    // @scenario app/validated-settings#Strict supervision load fails closed
    {
        const std::string supervision_path = base + "/supervision.json";
        app::SupervisionSettings seed{};
        seed = seed.with_checkpoint_service("stale");
        seed = seed.with_loaded(true);
        const auto seed_validated = app::make_validated_supervision_settings(seed);
        NX_CHECK(seed_validated.has_value());
        if (!seed_validated.has_value()) {
            return;
        }
        app::ValidatedSupervisionSettings out = *seed_validated;
        const core::Status missing =
            app::load_validated_supervision_settings(core::SettingsPath{supervision_path}, out);
        NX_CHECK(missing.has_value());
        NX_CHECK(!out.loaded());
        NX_CHECK(out.checkpoint_service().empty());

        write_text(supervision_path, R"({"checkpoint_service":"Nexigen/run-1/PHM/APP",)"
                                     R"("function_group":"Simulation"})");
        NX_CHECK(app::load_validated_supervision_settings(core::SettingsPath{supervision_path}, out)
                     .has_value());
        NX_CHECK(out.checkpoint_service() == "Nexigen/run-1/PHM/APP");
        NX_CHECK(out.function_group() == "Simulation");

        // Malformed/diagnosed file returns InvalidArgument and leaves out unchanged.
        write_text(supervision_path, R"({"checkpoint_service":3})");
        const core::Status malformed =
            app::load_validated_supervision_settings(core::SettingsPath{supervision_path}, out);
        NX_CHECK(!malformed.has_value());
        NX_CHECK(malformed.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(out.checkpoint_service() == "Nexigen/run-1/PHM/APP");
        NX_CHECK(out.function_group() == "Simulation");

        // Unreadable file returns SystemError and leaves out unchanged.
        const core::Status unreadable =
            app::load_validated_supervision_settings(core::SettingsPath{"/tmp/opencode"}, out);
        NX_CHECK(!unreadable.has_value());
        NX_CHECK(unreadable.error() == core::ErrorCode::SystemError);
        NX_CHECK(out.checkpoint_service() == "Nexigen/run-1/PHM/APP");

        // Valid parse with an over-long Function Group fails the strict factory.
        write_text(supervision_path,
                   nlohmann::json{{"function_group", std::string(80, 'G')}}.dump());
        const core::Status invariant =
            app::load_validated_supervision_settings(core::SettingsPath{supervision_path}, out);
        NX_CHECK(!invariant.has_value());
        NX_CHECK(invariant.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(out.function_group() == "Simulation");
        std::filesystem::remove(supervision_path, error);
    }

    // @scenario app/validated-settings#Strict app load rejects any subsystem diagnostics
    {
        app::AppSettingsPaths paths{};
        paths.logging.file = base + "/logging.json";
        paths.metrics.file = base + "/metrics.json";
        paths.tracing.file = base + "/tracing.json";
        paths.chrono.file = base + "/chrono.json";
        paths.supervision.file = base + "/supervision.json";
        paths.application.file = base + "/application.json";

        auto missing = app::load_validated_app_settings(paths, false);
        NX_CHECK(missing.has_value());
        if (missing.has_value()) {
            NX_CHECK(missing->logging().diagnostics().empty());
            NX_CHECK(missing->supervision().function_group().empty());
        }

        write_text(paths.logging.file, R"({"initial_log_level":"debug"})");
        write_text(paths.metrics.file, R"({"max_counters":16})");
        write_text(paths.tracing.file, R"({"max_tracers":8})");
        write_text(paths.chrono.file, R"({})");
        write_text(paths.supervision.file, R"({"function_group":"Simulation"})");
        write_text(paths.application.file, R"({"background_cpus":[0]})");
        auto valid = app::load_validated_app_settings(paths, false);
        NX_CHECK(valid.has_value());
        if (valid.has_value()) {
            NX_CHECK(valid->logging().options().initial_log_level() == core::LogLevel::Debug);
            NX_CHECK(valid->metrics().options().capacity().max_counters() == 16U);
            NX_CHECK(valid->supervision().function_group() == "Simulation");
        }

        // Any subsystem diagnostic turns the strict loader into InvalidArgument.
        write_text(paths.metrics.file, R"({"max_counters":"many"})");
        auto bad_metrics = app::load_validated_app_settings(paths, false);
        NX_CHECK(!bad_metrics.has_value());
        if (!bad_metrics.has_value()) {
            NX_CHECK(bad_metrics.error() == core::ErrorCode::InvalidArgument);
        }
        write_text(paths.supervision.file, R"({"checkpoint_service":3})");
        write_text(paths.metrics.file, R"({"max_counters":16})");
        auto bad_supervision = app::load_validated_app_settings(paths, false);
        NX_CHECK(!bad_supervision.has_value());
        if (!bad_supervision.has_value()) {
            NX_CHECK(bad_supervision.error() == core::ErrorCode::InvalidArgument);
        }

        // Unreadable supplied path propagates SystemError.
        paths.logging.file = "/tmp/opencode";
        auto unreadable = app::load_validated_app_settings(paths, false);
        NX_CHECK(!unreadable.has_value());
        if (!unreadable.has_value()) {
            NX_CHECK(unreadable.error() == core::ErrorCode::SystemError);
        }
    }

    // @scenario app/validated-settings#Application startup validates before constructing policies
    {
        const std::string dir = base + "/startup";
        std::filesystem::create_directories(dir, error);
        write_text(dir + "/logging.json", R"({"initial_log_level":"debug"})");
        write_text(dir + "/metrics.json", "{}");
        write_text(dir + "/tracing.json", "{}");
        write_text(dir + "/chrono.json", std::string(R"({"segment_name":")") +
                                             std::string(DefaultTimeBaseFixture::name()) + R"("})");
        write_text(dir + "/supervision.json",
                   nlohmann::json{{"function_group", std::string(80, 'G')}}.dump());
        app::CommandLineOptions options{};
        options.settings_dir = dir;
        app::Settings loaded{};
        auto infra = make_test_infra<TestPolicy>();
        NX_CHECK(infra != nullptr);
        if (infra) {
            const core::Status status = infra->initialize(options, loaded);
            NX_CHECK(!status.has_value());
            if (!status.has_value()) {
                NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
            }
            NX_CHECK(loaded.supervision().function_group().size() == 80U);
            NX_CHECK(!infra->meter("startup", "1").has_value());
            NX_CHECK(infra->shutdown().has_value());
        }
    }

    std::filesystem::remove_all(base, error);
}

#if defined(NEXIGEN_TEST_HAS_APP_COM)
void test_startup_validation_com_boundary() {
    const std::string dir = unique_path("validated_startup_com");
    std::error_code error;
    std::filesystem::remove_all(dir, error);
    std::filesystem::create_directories(dir, error);
    write_text(dir + "/logging.json", R"({"initial_log_level":"debug"})");
    write_text(dir + "/metrics.json", "{}");
    write_text(dir + "/tracing.json", "{}");
    write_text(dir + "/chrono.json", "{}");
    write_text(dir + "/supervision.json",
               nlohmann::json{{"function_group", std::string(80, 'G')}}.dump());
    const char* invalid_argv[] = {"settings-test", "--settings", dir.c_str(), "--app-id", "APPID"};
    auto rejected = app::detail::load_or_default_settings(5, invalid_argv, "fallback");
    NX_CHECK(!rejected.has_value());
    if (!rejected.has_value()) {
        NX_CHECK(rejected.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(rejected.error().message.find("supervision channel configuration") !=
                 std::string::npos);
    }
    std::filesystem::remove_all(dir, error);

    const char* valid_argv[] = {"settings-test", "--app-id", "APPID"};
    auto loaded = app::detail::load_or_default_settings(3, valid_argv, "fallback");
    NX_CHECK(loaded.has_value());
    if (!loaded.has_value()) {
        return;
    }
    NX_CHECK(loaded->validated_settings != nullptr);
    if (loaded->validated_settings == nullptr) {
        return;
    }

    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.clear();
    auto node = nexigen::com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    app::detail::ApplicationSupervision supervision{};
    auto disabled = supervision.initialize(*node, loaded->validated_settings->supervision(), "",
                                           "APPID", "startup");
    NX_CHECK(disabled.has_value());
    app::SupervisionSettings raw{};
    auto raw_ok = supervision.initialize(*node, raw, "", "APPID", "startup");
    NX_CHECK(raw_ok.has_value());
    raw = raw.with_diagnostics({{core::SettingsSource::Local, "claim", "bad"}});
    auto raw_bad = supervision.initialize(*node, raw, "", "APPID", "startup");
    NX_CHECK(!raw_bad.has_value());
    if (!raw_bad.has_value()) {
        NX_CHECK(raw_bad.error() == core::ErrorCode::InvalidArgument);
    }
}
#endif

void test_app_settings_contract_closure();

void run_app_settings_suites() {
    run_suite("settings", test_settings_loaders);
    run_suite("settings_sink", test_settings_sink);
    run_suite("settings_full", test_app_settings_full_coverage);
    run_suite("settings_compat", test_settings_compatibility);
    run_suite("settings_contract", test_app_settings_contract_closure);
    run_suite("settings_supervision", test_supervision_settings);
    run_suite("settings_validated_types", test_validated_settings_types);
    run_suite("settings_validated_loaders", test_validated_settings_loaders);
#if defined(NEXIGEN_TEST_HAS_APP_COM)
    run_suite("settings_startup_com", test_startup_validation_com_boundary);
#endif
}
